"""End-to-End Isolated Integration Verification (Issue #1 Phase 4).

Spins up TWO isolated local servers on ephemeral loopback ports with temporary
storage (ZERO access to real family or student data):
  1. `learning-accelerator` Next.js production server (`MINXUE_DATA_DIR=<tmp>`,
     `CLAW4_TOKEN=isolated-e2e-secret`, `CLAW4_CHILD_ID=child_main`).
  2. `claw4-learning-habit-ai` FastAPI Family Backend (`CLAW4_DATABASE_URL=sqlite:///<tmp>`,
     `CLAW4_ACCELERATOR_BASE_URL=http://127.0.0.1:<accel_port>`,
     `CLAW4_ACCELERATOR_TOKEN=isolated-e2e-secret`,
     `CLAW4_ACCELERATOR_CHILD_ID=child-1`).

Registers & pairs a synthetic Claw4 device via `challenge/auth`, compiles the
C++17 `accelerator_host_cli.exe` (`AcceleratorClient` + `AcceleratorCodec` +
`AcceleratorText`), and drives EVERY acceptance scenario from Issue #1 through
the compiled C++ client -> Family Backend -> Learning Accelerator:
  * Auth rejection (missing/wrong token, unbound second child);
  * Grade 7/8/9, Term 1/2, Renjiao vs. Beishida Math chapter remapping (`cnm_001`
    Chapter 1 vs. Chapter 2), Huke Physics, Grade 7-1 & 7-2 English, whole-unit
    vs. single-topic filtering, unmapped edition (`华师大版`) empty state;
  * Out-of-scope rejection (`422`) after parent changes teaching progress;
  * Concurrent / duplicate submission protection (`409`) ensuring zero extra
    attempt count, FSRS review count, or coins;
  * 15 distinct flashcards + 20 distinct multiple-choice questions (with 1 mistake
    recorded in mistake book) -> 50 coins earned;
  * 3 offline check-in submissions (`chinese`, `english`, `math` with `hard` mode)
    -> `pending`, followed by simulated parent approval -> 80 coins & `checkedToday=true`;
  * Second test learner (`模拟乙`) workspace completely untouched (`revision == 0`).
"""
from __future__ import annotations

import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import hashlib
import hmac
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
# Do not route synthetic device credentials through the Windows system proxy.
LOCAL_HTTP = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def http_json(url: str, body: dict | None = None, headers: dict | None = None, expected_status: int = 200) -> dict:
    req_headers = {"Accept": "application/json", **(headers or {})}
    data = None
    method = "GET"
    if body is not None:
        method = "POST"
        req_headers["Content-Type"] = "application/json"
        data = json.dumps(body).encode("utf-8")
    req = urllib.request.Request(url, data=data, headers=req_headers, method=method)
    try:
        with LOCAL_HTTP.open(req, timeout=10) as resp:
            assert resp.status == expected_status, f"{url}: expected {expected_status}, got {resp.status}"
            return json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as err:
        assert err.code == expected_status, f"{url}: expected {expected_status}, got {err.code}"
        return json.loads(err.read().decode("utf-8"))


def wait_ready(url: str, proc: subprocess.Popen, timeout_s: float = 25.0) -> None:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(f"Server exited early with code {proc.returncode}: {url}")
        try:
            with LOCAL_HTTP.open(url, timeout=1.5) as resp:
                if 200 <= resp.status < 400:
                    return
        except Exception:
            pass
        time.sleep(0.2)
    raise TimeoutError(f"Server did not become ready within {timeout_s}s: {url}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--accelerator-repo", type=Path, required=True)
    parser.add_argument("--cxx", type=Path, required=True)
    parser.add_argument("--backend-python", type=Path, default=ROOT / "backend/.venv/Scripts/python.exe")
    parser.add_argument("--node", type=Path, default=Path(shutil.which("node") or "node"))
    parser.add_argument("--recovery-font", type=Path,
                        help="Run the LVGL recovery suite instead, using the built fixture and this cbin")
    args = parser.parse_args()

    accel_repo = args.accelerator_repo.resolve()
    assert (accel_repo / ".next").is_dir(), "Run `npm run build` in learning-accelerator first"

    out_dir = ROOT / "out/isolated-e2e"
    out_dir.mkdir(parents=True, exist_ok=True)
    cli_exe = out_dir / "accelerator_host_cli.exe"

    # 1. Compile C++17 `accelerator_host_cli.exe` with `-Wall -Wextra -Werror`
    env_build = os.environ.copy()
    env_build["PATH"] = str(args.cxx.parent) + os.pathsep + env_build["PATH"]
    subprocess.run(
        [
            str(args.cxx),
            "-std=c++17",
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{ROOT / 'firmware/main'}",
            str(ROOT / "firmware/main/accelerator/accelerator_text.cpp"),
            str(ROOT / "firmware/main/accelerator/accelerator_codec.cpp"),
            str(ROOT / "firmware/main/accelerator/accelerator_client.cpp"),
            str(ROOT / "firmware/main/accelerator/accelerator_session.cpp"),
            str(ROOT / "tools/v6/accelerator_host_cli.cc"),
            "-lws2_32",
            "-o",
            str(cli_exe),
        ],
        check=True,
        env=env_build,
    )

    tmp_root = Path(tempfile.mkdtemp(prefix="claw4-accel-e2e-"))
    accel_proc: subprocess.Popen | None = None
    backend_proc: subprocess.Popen | None = None

    try:
        accel_port = free_port()
        backend_port = free_port()
        accel_url = f"http://127.0.0.1:{accel_port}"
        backend_url = f"http://127.0.0.1:{backend_port}"

        # 2. Launch isolated Learning Accelerator server on temp directory
        next_bin = accel_repo / "node_modules/next/dist/bin/next"
        accel_env = {
            **os.environ,
            "CLAW4_TOKEN": "isolated-test-token-v1",
            "CLAW4_CHILD_ID": "child_main",
            "MINXUE_DATA_DIR": str(tmp_root / "minxue-data"),
        }
        accel_proc = subprocess.Popen(
            [str(args.node), str(next_bin), "start", "-H", "127.0.0.1", "-p", str(accel_port)],
            cwd=str(accel_repo),
            env=accel_env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        wait_ready(accel_url, accel_proc)

        # 3. Launch isolated Claw4 Family Backend pointing to the isolated Learning Accelerator
        db_file = (tmp_root / "family.sqlite3").as_posix()
        backend_env = {
            **os.environ,
            "CLAW4_DATABASE_URL": f"sqlite:///{db_file}",
            "CLAW4_TZ": "Asia/Shanghai",
            "CLAW4_ACCELERATOR_BASE_URL": accel_url,
            "CLAW4_ACCELERATOR_TOKEN": "isolated-test-token-v1",
            "CLAW4_ACCELERATOR_CHILD_ID": "child-1",
        }
        backend_env.pop("CLAW4_BACKEND_CREDENTIAL_FILE", None)
        backend_env.pop("CLAW4_ACCELERATOR_CA_FILE", None)
        backend_env["NO_PROXY"] = "127.0.0.1,localhost"
        if args.recovery_font:
            audit = tmp_root / "post-status.txt"
            backend_env["CLAW4_VALIDATION_ACCELERATOR"] = "1"
            backend_env["CLAW4_TEST_AUDIT"] = str(audit)
            backend_env["PYTHONPATH"] = str(ROOT / "tools/v6")
        backend_proc = subprocess.Popen(
            [
                str(args.backend_python),
                "-B",
                "-X",
                "utf8",
                "-m",
                "uvicorn",
                "accelerator_fault_app:app" if args.recovery_font else "app.main:app",
                "--host",
                "127.0.0.1",
                "--port",
                str(backend_port),
            ],
            cwd=str(ROOT / "backend"),
            env=backend_env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        wait_ready(f"{backend_url}/health", backend_proc)

        # 4. Seed two isolated synthetic test profiles in Learning Accelerator (`模拟甲`, `模拟乙`)
        def store_api(payload: dict | None = None) -> dict:
            return http_json(f"{accel_url}/api/store", payload)

        fam = store_api()
        first_id = "child_main"
        w_first = fam["workspaces"][first_id]
        w_first["profile"]["name"] = "模拟甲"
        store_api({"action": "save", "childId": first_id, "workspace": w_first})
        created = store_api({"action": "create", "profile": {"name": "模拟乙"}})
        second_id = [cid for cid in created["childrenOrder"] if cid != first_id][0]
        original_profile = json.loads(json.dumps(store_api()["workspaces"][first_id]["profile"]))

        # 5. Pair synthetic Claw4 device to `child-1` on Family Backend via challenge/auth
        reg = http_json(
            f"{backend_url}/api/v1/devices/register",
            {"installation_id": "e2e-claw4-dev1", "model": "metalio-claw-4", "fw_version": "6.0.0-m1.1"},
            expected_status=201,
        )
        http_json(
            f"{backend_url}/api/v1/devices/claim",
            {"pairing_code": reg["pairing_code"], "child_id": "child-1"},
            headers={"Authorization": "Bearer mock-parent-token-1"},
        )
        ch = http_json(f"{backend_url}/api/v1/devices/challenge", {"device_id": reg["device_id"]})
        sig = base64.b64encode(
            hmac.new(
                reg["device_secret"].encode("utf-8"),
                f"{reg['device_id']}|{ch['challenge_id']}|{ch['nonce']}".encode("utf-8"),
                hashlib.sha256,
            ).digest()
        ).decode("ascii")
        auth = http_json(
            f"{backend_url}/api/v1/devices/auth",
            {
                "device_id": reg["device_id"],
                "challenge_id": ch["challenge_id"],
                "nonce": ch["nonce"],
                "challenge_signature": sig,
            },
        )
        device_jwt = auth["access_token"]
        route_prefix = "/api/v1/children/child-1/accelerator"

        def cpp_device(*cmd_args: str, token: str = device_jwt, prefix: str = route_prefix) -> dict:
            out = subprocess.check_output(
                [str(cli_exe), backend_url, prefix, token, *cmd_args],
                text=True,
                encoding="utf-8",
            )
            return json.loads(out.strip())

        if args.recovery_font:
            fixture = ROOT / "out/accelerator-lvgl/accelerator_lvgl_fixture.exe"
            # English content is mapped for grade 7. Avoid the default profile
            # and automatic term changing the test on a semester boundary.
            seed = store_api()["workspaces"][first_id]
            seed["profile"].update(grade="grade7", clawTerm="1")
            seed["profile"]["selectedEditions"]["english"] = "人教版"
            store_api({"action": "save", "childId": first_id, "workspace": seed})
            before = store_api()["workspaces"][first_id]["revision"]
            subprocess.run([str(fixture), str(args.recovery_font.resolve()), str(tmp_root), backend_url],
                           env={**env_build, "CLAW4_FIXTURE_JWT": device_jwt}, check=True, timeout=60)
            workspaces = store_api()["workspaces"]
            workspace = workspaces[first_id]
            assert audit.read_text().splitlines() == ["200"] * 6
            assert workspace["revision"] == before + 6 and len(workspace["attempts"]) == 6
            assert workspaces[second_id]["revision"] == 0
            today = cpp_device("today")
            assert today["questions"] == today["earned"] == today["availableCoins"] == 6
            print("PASS 6 POSTs, 6 attempts, revision +6, 6 coins, sibling revision=0")
            return

        # --- Verification A: Auth & Cross-Child Isolation ---
        assert cpp_device("today", token="NONE")["status"] == 401
        assert cpp_device("today", token="bad-token")["status"] == 401
        assert cpp_device("today", prefix="/api/v1/children/child-2/accelerator")["status"] == 403

        init_today = cpp_device("today")
        assert init_today["ok"] and init_today["student"] == first_id

        # --- Verification B: Teaching Scope, Edition Remapping, Term, English, Unmapped, Out-of-Scope ---
        curriculum = http_json(f"{accel_url}/api/claw4-curriculum")

        def configure_scope(grade: str, claw_term: str, subject: str, edition: str, selection: str) -> None:
            w = store_api()["workspaces"][first_id]
            key = f"{grade[-1]}-{claw_term}|{subject}|{edition}"
            w["profile"] = {
                **original_profile,
                "grade": grade,
                "clawTerm": claw_term,
                "selectedEditions": {**original_profile["selectedEditions"], subject: edition},
                "clawChapters": {key: selection},
            }
            store_api({"action": "save", "childId": first_id, "workspace": w})

        def verify_scope_pair(grade: str, term: str, subject: str, edition: str, row: dict, whole_unit: bool = False) -> tuple[dict, dict]:
            configure_scope(grade, term, subject, edition, f"unit:{row['unit']}" if whole_unit else f"topic:{row['topic']}")
            c = cpp_device("card", subject)
            q = cpp_device("question", subject)
            assert c["ok"] and c["hasCard"], f"Missing card for {grade}-{term} {subject} {edition}"
            assert q["ok"] and q["hasQuestion"], f"Missing question for {grade}-{term} {subject} {edition}"
            expected_term = f"{grade[-1]}-{term}"
            for item in (c, q):
                assert item["term"] == expected_term
                assert item["edition"] == edition
                assert item["unit"] == row["unit"]
                if not whole_unit:
                    assert item["topic"] == row["topic"]
            return c, q

        # Positive & Negative Numbers: Renjiao 7-1 Chapter 1 vs Beishida 7-1 Chapter 2
        rj_row = next(r for r in curriculum["7-1|math|人教版"] if r["topic"] == "cnm_001")
        bsd_row = next(r for r in curriculum["7-1|math|北师大版"] if r["topic"] == "cnm_001")
        assert rj_row["unit"] != bsd_row["unit"]
        prev_card, prev_q = verify_scope_pair("grade7", "1", "math", "人教版", rj_row)
        verify_scope_pair("grade7", "1", "math", "北师大版", bsd_row, whole_unit=True)
        _, exact_bsd_q = verify_scope_pair("grade7", "1", "math", "北师大版", bsd_row, whole_unit=False)
        assert "第一章" not in exact_bsd_q["stem"]

        # Lower semester (7-2 Math)
        lower_row = next(r for r in curriculum["7-2|math|人教版"] if r["cards"] and r["questions"])
        verify_scope_pair("grade7", "2", "math", "人教版", lower_row)

        # Old out-of-scope card/question from 7-1 MUST be rejected with 422 even with latest revision!
        cur_today = cpp_device("today")
        assert cpp_device("answer", cur_today["student"], str(cur_today["revision"]), cur_today["today"], prev_q["id"], "0")["status"] == 422
        assert cpp_device("review", cur_today["student"], str(cur_today["revision"]), cur_today["today"], prev_card["id"], "easy")["status"] == 422

        # Unmapped edition (`华师大版`) -> empty card & empty question (no cross-edition fallback!)
        configure_scope("grade7", "1", "math", "华师大版", "")
        assert cpp_device("card", "math")["hasCard"] is False
        assert cpp_device("question", "math")["hasQuestion"] is False

        # Huke Physics (8-2) & English (7-1 units & 7-2 themes)
        for key in ("8-2|physics|沪科版（福建主流）", "7-1|english|人教版", "7-2|english|人教版"):
            term_part, subj, ed = key.split("|")
            row = next(r for r in curriculum[key] if r["cards"] and r["questions"])
            verify_scope_pair(f"grade{term_part[0]}", term_part[2], subj, ed, row)

        # Reset profile and verify Grade 7, Grade 8, Grade 9 full-book switching
        w_reset = store_api()["workspaces"][first_id]
        w_reset["profile"] = json.loads(json.dumps(original_profile))
        store_api({"action": "save", "childId": first_id, "workspace": w_reset})

        prior_grade_items: list[tuple[str, str]] = []
        for g in ("grade7", "grade8", "grade9"):
            w_g = store_api()["workspaces"][first_id]
            w_g["profile"]["grade"] = g
            store_api({"action": "save", "childId": first_id, "workspace": w_g})
            c_g = cpp_device("card")
            q_g = cpp_device("question")
            assert c_g["grade"] == g and q_g["grade"] == g
            for old_q, old_c in prior_grade_items:
                assert cpp_device("answer", q_g["student"], str(q_g["revision"]), q_g["today"], old_q, "0")["status"] == 422
                assert cpp_device("review", c_g["student"], str(c_g["revision"]), c_g["today"], old_c, "good")["status"] == 422
            prior_grade_items.append((q_g["id"], c_g["id"]))

        print("PASS [C++ -> FamilyBackend -> Accelerator] Grade 7/8/9, Term 1/2, Renjiao/Beishida, Huke Physics, English, Unmapped & Out-of-Scope")

        # --- Verification C: Concurrent Race, 15 Cards + 20 Questions -> 50 Coins, 3 Offline Check-ins -> 80 Coins ---
        first_card = cpp_device("card")
        # Wrong student / wrong date -> 409
        assert cpp_device("review", second_id, str(first_card["revision"]), first_card["today"], first_card["id"], "good")["status"] == 409
        assert cpp_device("review", first_card["student"], str(first_card["revision"]), "2000-01-01", first_card["id"], "good")["status"] == 409

        # Concurrent double-submission of the exact same card review: one 200, one 409!
        with ThreadPoolExecutor(max_workers=2) as pool:
            f1 = pool.submit(
                cpp_device,
                "review",
                first_card["student"],
                str(first_card["revision"]),
                first_card["today"],
                first_card["id"],
                "good",
            )
            f2 = pool.submit(
                cpp_device,
                "review",
                first_card["student"],
                str(first_card["revision"]),
                first_card["today"],
                first_card["id"],
                "good",
            )
            statuses = sorted([f1.result()["status"], f2.result()["status"]])
        assert statuses == [200, 409], f"Expected [200, 409] on concurrent write, got {statuses}"

        # Complete remaining 14 flashcards (total 15 distinct flashcards)
        for _ in range(1, 15):
            c_next = cpp_device("card")
            assert c_next["ok"] and c_next["hasCard"]
            r_rev = cpp_device("review", c_next["student"], str(c_next["revision"]), c_next["today"], c_next["id"], "easy")
            assert r_rev["ok"] and r_rev["status"] == 200

        # Complete 20 distinct multiple-choice questions (intentionally make question #0 wrong to test mistake book)
        for idx in range(20):
            q_next = cpp_device("question")
            assert q_next["ok"] and q_next["hasQuestion"]
            known_q = http_json(f"{accel_url}/api/questions?ids={urllib.parse.quote(q_next['id'])}")["items"][0]
            choice = (known_q["correctOptionIndex"] + (1 if idx == 0 else 0)) % q_next["optionCount"]
            ans_res = cpp_device("answer", q_next["student"], str(q_next["revision"]), q_next["today"], q_next["id"], str(choice))
            assert ans_res["ok"] and ans_res["status"] == 200
            assert ans_res["correct"] is (idx != 0)
            if idx == 0:
                # Re-submitting with stale revision must be rejected with 409 and NOT double-count!
                dup_ans = cpp_device("answer", q_next["student"], str(q_next["revision"]), q_next["today"], q_next["id"], str(choice))
                assert dup_ans["status"] == 409

        after_study = cpp_device("today")
        assert after_study["cards"] == 15
        assert after_study["questions"] == 20
        assert after_study["earned"] == 50
        assert after_study["availableCoins"] == 50
        assert after_study["checkedToday"] is False

        # Submit all 3 offline check-in tasks (`chinese`, `english`, `math` with `hard` mode)
        cur = after_study
        for task_id, mode_arg in (("chinese", []), ("english", []), ("math", ["hard"])):
            chk = cpp_device("checkin", cur["student"], str(cur["revision"]), cur["today"], task_id, *mode_arg)
            assert chk["ok"] and chk["status"] == 200
            assert chk["offlineStatus"] == 1  # OfflineStatus::Pending == 1
            cur = cpp_device("today")
        assert cur["earned"] == 50

        # Verify workspace isolation & exact counts before parent approval
        fam_after = store_api()
        assert fam_after["workspaces"][second_id]["revision"] == 0, "Other child's profile must remain untouched!"
        w_done = fam_after["workspaces"][first_id]
        assert len(w_done["attempts"]) == 20
        assert len(w_done["mistakes"]) == 1
        assert w_done["fsrsCards"][first_card["id"]]["reps"] == 1, "Concurrent tap must not increment FSRS reps twice!"

        # Simulate parent portal confirming the 3 pending offline tasks one by one -> 80 coins & checkedToday=true
        offline_map = w_done["checkin"]["daily"][cur["today"]]["offline"]
        items = list(offline_map.values())
        assert len(items) == 3
        for item in items:
            item["status"] = "confirmed"
            w_done["checkin"]["totalEarnedCoins"] += 10
            if all(i["status"] == "confirmed" for i in items):
                w_done["checkin"]["checkedDates"].append(cur["today"])
            store_api({"action": "save", "childId": first_id, "workspace": w_done, "parentEdit": True})
            w_done["revision"] += 1

        final_today = cpp_device("today")
        assert final_today["checkedToday"] is True
        assert final_today["availableCoins"] == 80
        assert final_today["completedCoreCount"] == 5

        summary = {
            "status": "PASS",
            "venue": "ISOLATED_TEST_PROFILE_E2E_CPP_TO_FAMILY_BACKEND_TO_LEARNING_ACCELERATOR",
            "cards_completed": final_today["cards"],
            "questions_completed": final_today["questions"],
            "mistakes_recorded": len(w_done["mistakes"]),
            "coins_after_study": 50,
            "coins_after_parent_approval": final_today["availableCoins"],
            "checked_today": final_today["checkedToday"],
            "second_child_revision": fam_after["workspaces"][second_id]["revision"],
        }
        (out_dir / "e2e_report.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
        print("PASS [Isolated E2E] 15 cards + 20 questions = 50 coins -> 3 offline confirmed = 80 coins, checkedToday=true, sibling revision=0")
        print(json.dumps(summary, indent=2))
    finally:
        for p in (backend_proc, accel_proc):
            if p is not None and p.poll() is None:
                p.terminate()
                try:
                    p.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    p.kill()
        shutil.rmtree(tmp_root, ignore_errors=True)


if __name__ == "__main__":
    main()
