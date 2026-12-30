"""Host pytest suite for Family Backend -> Learning Accelerator v1 proxy adapter."""
from __future__ import annotations

import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import tempfile
import time

import httpx
import pytest
from fastapi.testclient import TestClient

from app import security
from app.main import app


def _register_pair_and_auth(
    client: TestClient,
    parent_token: str = "mock-parent-token-1",
    child_id: str = "child-1",
) -> str:
    reg = client.post(
        "/api/v1/devices/register",
        json={"installation_id": f"inst-{child_id}", "model": "metalio-claw-4", "fw_version": "6.0.0"},
    )
    assert reg.status_code == 201
    reg_data = reg.json()
    device_id = reg_data["device_id"]
    secret = reg_data["device_secret"]

    claim = client.post(
        "/api/v1/devices/claim",
        headers={"Authorization": f"Bearer {parent_token}"},
        json={"pairing_code": reg_data["pairing_code"], "child_id": child_id},
    )
    assert claim.status_code == 200

    ch = client.post("/api/v1/devices/challenge", json={"device_id": device_id}).json()
    sig = security.sign_challenge(secret, device_id, ch["challenge_id"], ch["nonce"])
    auth = client.post(
        "/api/v1/devices/auth",
        json={
            "device_id": device_id,
            "challenge_id": ch["challenge_id"],
            "nonce": ch["nonce"],
            "challenge_signature": sig,
        },
    )
    assert auth.status_code == 200
    return auth.json()["access_token"]


def test_unconfigured_accelerator_rejects_access(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.delenv("CLAW4_ACCELERATOR_BASE_URL", raising=False)
    monkeypatch.delenv("CLAW4_ACCELERATOR_TOKEN", raising=False)
    monkeypatch.delenv("CLAW4_ACCELERATOR_CHILD_ID", raising=False)

    with TestClient(app) as client:
        dev_token = _register_pair_and_auth(client)
        res = client.get(
            "/api/v1/children/child-1/accelerator/today",
            headers={"Authorization": f"Bearer {dev_token}"},
        )
        assert res.status_code == 401
        assert "error" in res.json()


def test_proxy_enforces_device_binding_and_forwards_v1_endpoints(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setenv("CLAW4_ACCELERATOR_BASE_URL", "https://accelerator.home.arpa:9443")
    monkeypatch.setenv("CLAW4_ACCELERATOR_TOKEN", "secret-claw4-upstream-token")
    monkeypatch.setenv("CLAW4_ACCELERATOR_CHILD_ID", "child-1")

    seen_requests: list[httpx.Request] = []

    def handler(request: httpx.Request) -> httpx.Response:
        seen_requests.append(request)
        assert request.headers.get("authorization") == "Bearer secret-claw4-upstream-token"
        assert "x-claw4-simulator" not in request.headers
        assert "/api/claw4-simulator" not in str(request.url)

        if request.method == "GET" and request.url.path == "/api/device/today":
            return httpx.Response(
                200,
                json={
                    "student": "demo_7",
                    "name": "测试学生",
                    "grade": "grade7",
                    "semesterKey": "7-1",
                    "today": "2026-12-26",
                    "revision": 12,
                    "counts": {"questions": 0, "cards": 0, "offline": {}},
                    "goals": {"questions": 20, "cards": 15},
                    "offline": [],
                    "availableCoins": 0,
                    "earned": 0,
                    "checkedToday": False,
                    "streak": 0,
                    "taskCount": 5,
                    "completedCoreCount": 0,
                },
            )
        if request.method == "GET" and request.url.path == "/api/device/cards":
            assert request.url.params.get("subject") == "math"
            return httpx.Response(200, json={"subjects": [{"id": "math", "name": "数学"}]})
        if request.method == "POST" and request.url.path == "/api/device/answers":
            body = json.loads(request.content.decode("utf-8"))
            if body.get("revision") != 12:
                return httpx.Response(409, json={"error": "档案或日期已更新，请刷新进度"})
            return httpx.Response(
                200,
                json={
                    "student": "demo_7",
                    "revision": 13,
                    "today": "2026-12-26",
                    "result": {"correct": True, "answer": 1, "explanation": "-2 小于 0。"},
                },
            )
        return httpx.Response(404, json={"error": "接口或方法不支持"})

    app.state.accelerator_transport = httpx.MockTransport(handler)
    try:
        with TestClient(app) as client:
            token_child1 = _register_pair_and_auth(client, "mock-parent-token-1", "child-1")
            token_child2 = _register_pair_and_auth(client, "mock-parent-token-2", "child-2")

            # Unauthenticated -> 401
            assert client.get("/api/v1/children/child-1/accelerator/today").status_code == 401

            # Wrong child on token_child1 -> 403
            assert (
                client.get(
                    "/api/v1/children/child-2/accelerator/today",
                    headers={"Authorization": f"Bearer {token_child1}"},
                ).status_code
                == 403
            )
            # Second family device trying to access child-1 or child-2 (unbound to accelerator) -> 403
            assert (
                client.get(
                    "/api/v1/children/child-2/accelerator/today",
                    headers={"Authorization": f"Bearer {token_child2}"},
                ).status_code
                == 403
            )

            # Valid GET today & GET cards?subject=math
            r_today = client.get(
                "/api/v1/children/child-1/accelerator/today",
                headers={"Authorization": f"Bearer {token_child1}"},
            )
            assert r_today.status_code == 200
            assert r_today.json()["student"] == "demo_7"

            r_cards = client.get(
                "/api/v1/children/child-1/accelerator/cards?subject=math",
                headers={"Authorization": f"Bearer {token_child1}"},
            )
            assert r_cards.status_code == 200
            assert r_cards.json()["subjects"][0]["id"] == "math"

            # Stale revision -> 409 conflict forwarded verbatim
            r_conflict = client.post(
                "/api/v1/children/child-1/accelerator/answers",
                headers={"Authorization": f"Bearer {token_child1}"},
                json={"student": "demo_7", "revision": 11, "today": "2026-12-26", "id": "q1", "choice": 1},
            )
            assert r_conflict.status_code == 409

            # Valid answer -> 200 with result
            r_ans = client.post(
                "/api/v1/children/child-1/accelerator/answers",
                headers={"Authorization": f"Bearer {token_child1}"},
                json={"student": "demo_7", "revision": 12, "today": "2026-12-26", "id": "q1", "choice": 1},
            )
            assert r_ans.status_code == 200
            assert r_ans.json()["result"]["correct"] is True

            # Unsupported action -> 404 without hitting upstream
            before_count = len(seen_requests)
            r_bad_path = client.get(
                "/api/v1/children/child-1/accelerator/store",
                headers={"Authorization": f"Bearer {token_child1}"},
            )
            assert r_bad_path.status_code == 404
            assert len(seen_requests) == before_count
    finally:
        app.state.accelerator_transport = None


def test_non_https_remote_upstream_is_refused(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("CLAW4_ACCELERATOR_BASE_URL", "http://192.168.3.100:3000")
    monkeypatch.setenv("CLAW4_ACCELERATOR_TOKEN", "secret-token")
    monkeypatch.setenv("CLAW4_ACCELERATOR_CHILD_ID", "child-1")

    with TestClient(app) as client:
        dev_token = _register_pair_and_auth(client)
        res = client.get(
            "/api/v1/children/child-1/accelerator/today",
            headers={"Authorization": f"Bearer {dev_token}"},
        )
        assert res.status_code == 503
        assert "不安全" in res.json()["error"]


def test_slow_post_does_not_block_health(monkeypatch):
    from concurrent.futures import ThreadPoolExecutor
    from threading import Event

    monkeypatch.setenv("CLAW4_ACCELERATOR_BASE_URL", "http://127.0.0.1:9443")
    monkeypatch.setenv("CLAW4_ACCELERATOR_TOKEN", "isolated")
    monkeypatch.setenv("CLAW4_ACCELERATOR_CHILD_ID", "child-1")
    entered, release = Event(), Event()

    def slow(request):
        entered.set()
        assert release.wait(6)
        raise httpx.ReadTimeout("lost receipt")

    monkeypatch.setattr(app.state, "accelerator_transport", httpx.MockTransport(slow), raising=False)
    with TestClient(app) as client, ThreadPoolExecutor(2) as pool:
        token = _register_pair_and_auth(client)
        post = pool.submit(client.post, "/api/v1/children/child-1/accelerator/answers",
                           headers={"Authorization": f"Bearer {token}"}, json={})
        try:
            assert entered.wait(3)
            assert pool.submit(client.get, "/health").result(timeout=2).status_code == 200
            assert not post.done()
        finally:
            release.set()
        assert post.result(timeout=3).status_code == 502


def test_synthetic_roster_only_explicit_validation_loopback(monkeypatch):
    import pytest
    from app.accelerator_proxy import AcceleratorProxyConfig, validation_profile
    cfg = AcceleratorProxyConfig("http://127.0.0.1:3104", "test", "bound")
    monkeypatch.delenv("CLAW4_SYNTHETIC_ROSTER", raising=False)
    assert validation_profile(cfg, None) == (cfg, 0)
    with pytest.raises(ValueError):
        validation_profile(cfg, "7")
    monkeypatch.setenv("CLAW4_SYNTHETIC_ROSTER", "1")
    monkeypatch.setenv("CLAW4_VALIDATION_ACCELERATOR", "1")
    for key, port in (("7", 3105), ("8", 3106), ("9", 3104)):
        route, grade = validation_profile(cfg, key)
        assert route.base_url == f"http://127.0.0.1:{port}" and grade == int(key)
        assert route.bound_family_child_id == cfg.bound_family_child_id
    for key in ("", "other", "07", "7/../../"):
        with pytest.raises(ValueError):
            validation_profile(cfg, key)
    with pytest.raises(ValueError):
        validation_profile(AcceleratorProxyConfig("https://example.org", "test", "bound"), "7")


def test_explicit_family_student_mapping(monkeypatch):
    monkeypatch.setenv("CLAW4_ACCELERATOR_BASE_URL", "https://accelerator.home.arpa")
    monkeypatch.setenv("CLAW4_ACCELERATOR_TOKEN", "test-only")
    monkeypatch.setenv("CLAW4_ACCELERATOR_CHILD_ID", "child-1")
    seen = []

    def handler(req):
        seen.append(req)
        if req.url.path.endswith("/students"):
            return httpx.Response(200, json={"students": [
                {"student": key, "name": "test", "grade": "grade7", "extra": "private"}
                for key in ["alpha", "beta", "other"]]})
        return httpx.Response(200, json={"student": req.url.params["student"]})

    monkeypatch.setattr(app.state, "accelerator_transport", httpx.MockTransport(handler), raising=False)
    with TestClient(app) as client:
        token = _register_pair_and_auth(client)
        prefix = "/api/v1/children/child-1/accelerator/"
        h = {"Authorization": "Bearer " + token}
        assert client.get(prefix+"students", headers=h).status_code == 403
        monkeypatch.setenv("CLAW4_ACCELERATOR_STUDENTS", "alpha,beta")
        assert client.get(prefix+"today?student=other", headers=h).status_code == 403
        assert client.post(prefix+"answers?student=beta", headers=h, json={"student":"alpha"}).status_code == 409
        assert not seen
        roster = client.get(prefix+"students", headers=h).json()
        assert roster["defaultStudent"] == "alpha"
        assert [s["student"] for s in roster["students"]] == ["alpha", "beta"]
        assert "extra" not in roster["students"][0]
        assert client.get(prefix+"today", headers=h).json()["student"] == "alpha"
        assert client.get(prefix+"cards?subject=math&student=beta", headers=h).json()["student"] == "beta"
        assert seen[-1].url.params["subject"] == "math"
        assert client.post(prefix+"answers?student=beta", headers=h, json={"student":"beta"}).status_code == 200
        assert seen[-1].url.params["student"] == "beta"


@pytest.fixture
def isolated_family_server():
    # Opt-in. A built checkout is required, never a URL or an existing data path.
    checkout = os.getenv("CLAW4_TEST_ACCELERATOR_REPO")
    if not checkout:
        pytest.skip("set CLAW4_TEST_ACCELERATOR_REPO to a built test checkout")
    root = Path(checkout).resolve()
    assert (root / ".next/BUILD_ID").is_file()
    with tempfile.TemporaryDirectory(prefix="claw4-auth-") as data:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        env = {k: v for k, v in os.environ.items() if not k.startswith(("CLAW4_", "MINXUE_"))}
        env.update(MINXUE_DATA_DIR=data, CLAW4_TOKEN="", CLAW4_CHILD_ID="",
                   CLAW4_REQUIRE_STORE="0", NEXT_TELEMETRY_DISABLED="1")
        process = subprocess.Popen(
            ["node", "node_modules/next/dist/bin/next", "start", "-H", "127.0.0.1", "-p", str(port)],
            cwd=root, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        try:
            with httpx.Client(base_url=f"http://127.0.0.1:{port}", trust_env=False) as server:
                for _ in range(100):
                    assert process.poll() is None
                    try:
                        if server.get("/").is_success:
                            break
                    except httpx.ConnectError:
                        pass
                    time.sleep(0.15)
                else:
                    pytest.fail("temporary accelerator did not start")
                assert process.poll() is None
                yield server
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=8)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def test_managed_family_roundtrip(monkeypatch, isolated_family_server):
    from app.lan_validation import app as gateway

    server = isolated_family_server
    pin = str(1000 + secrets.randbelow(9000))

    def admin(action, **fields):
        response = server.post("/api/claw4-admin", headers={"X-Claw4-Admin": "1"},
                               json={"pin": pin, "action": action, **fields})
        return response.raise_for_status().json()

    def create(name):
        response = server.post("/api/store", json={"action": "create", "profile": {"name": name}})
        return response.raise_for_status().json()["childrenOrder"][-1]

    first = server.get("/api/store").raise_for_status().json()["childrenOrder"][0]
    second, third = create("Test B"), create("Test C")
    server.post("/api/store", json={"action": "settings", "newPin": pin}).raise_for_status()
    issued = admin("create", name="Test device", students=[first, second, third], defaultStudent=first)
    monkeypatch.setenv("NO_PROXY", "127.0.0.1,localhost")
    monkeypatch.setenv("CLAW4_VALIDATION_ACCELERATOR", "1")
    monkeypatch.delenv("CLAW4_SYNTHETIC_ROSTER", raising=False)
    monkeypatch.delenv("CLAW4_ACCELERATOR_CA_FILE", raising=False)
    monkeypatch.setenv("CLAW4_ACCELERATOR_BASE_URL", str(server.base_url))
    monkeypatch.setenv("CLAW4_ACCELERATOR_CHILD_ID", "child-1")
    monkeypatch.setenv("CLAW4_ACCELERATOR_STUDENTS", f"{second},{first}")
    monkeypatch.setenv("CLAW4_ACCELERATOR_TOKEN", issued["token"])
    prefix = "/api/v1/children/child-1/accelerator/"
    with TestClient(app) as local:
        auth = _register_pair_and_auth(local)
    with TestClient(gateway) as device:
        assert device.get(prefix + "students").status_code == 401
        device.headers["Authorization"] = "Bearer " + auth
        assert device.get("/api/store").status_code == 404
        roster = device.get(prefix + "students").raise_for_status().json()
        assert roster["defaultStudent"] == second
        assert {s["student"] for s in roster["students"]} == {first, second}
        assert device.get(prefix + "today").json()["student"] == second
        assert device.get(prefix + "today?student=" + third).status_code == 403
        assert device.get(prefix + "today?demo=7").status_code == 403
        a = device.get(prefix + "today?student=" + first).raise_for_status().json()
        initial_second = device.get(prefix + "today?student=" + second).raise_for_status().json()
        b = device.get(prefix + "cards?student=" + second).raise_for_status().json()
        body = {key: b[key] for key in ("student", "revision", "today")}
        body.update(id=b["card"]["id"], rating="good", nextSubject="")
        path = prefix + "cards/review?student=" + second
        assert device.post(path, json={**body, "student": first}).status_code == 409
        saved = device.post(path, json=body).raise_for_status().json()
        assert saved["student"] == second and saved["revision"] == b["revision"] + 1
        assert device.post(path, json=body).status_code == 409
        assert device.get(prefix + "today?student=" + first).json() == a
        recovered = device.get(prefix + "today?student=" + second).raise_for_status().json()
        assert recovered["revision"] == saved["revision"]
        assert recovered["earned"] == saved["earned"]

        def submit(action, snapshot, item, **fields):
            payload = {key: snapshot[key] for key in ("student", "revision", "today")}
            payload.update(id=item, **fields)
            url = prefix + action + "?student=" + second
            receipt = device.post(url, json=payload).raise_for_status().json()
            assert receipt["student"] == second
            assert receipt["revision"] == snapshot["revision"] + 1
            assert device.post(url, json=payload).status_code == 409
            return receipt

        quiz = device.get(prefix + "questions?student=" + second).raise_for_status().json()
        from calendar import monthrange
        from datetime import date
        today_date = date.fromisoformat(quiz["today"])
        assert len(quiz["monthDays"]) == monthrange(today_date.year, today_date.month)[1]
        assert set(quiz["monthDays"]) <= {"0", "1"}
        question = quiz["question"]
        assert "correctOptionIndex" not in question
        # Only the isolated fixture uses the answer key to force a mistake.
        key = server.get("/api/questions", params={"ids": question["id"]}).json()["items"][0]
        choice = (key["correctOptionIndex"] + 1) % len(question["options"])
        answered = submit("answers", quiz, question["id"], choice=choice, nextSubject="")
        assert answered["result"]["correct"] is False
        mistakes = prefix + "cards?subject=mistakes-0&student="
        review = device.get(mistakes + second).raise_for_status().json()
        assert question["stem"] in review["card"]["front"]
        assert key["options"][key["correctOptionIndex"]] in review["card"]["back"]
        assert review["revision"] == answered["revision"]
        assert "card" not in device.get(mistakes + first).raise_for_status().json()
        today = device.get(prefix + "today?student=" + second).raise_for_status().json()
        pending = submit("checkin", today, "math", mode="hard")
        assert pending["counts"]["offline"]["math"]["status"] == "pending"
        assert pending["earned"] == today["earned"]
        assert device.get(prefix + "today?student=" + first).json() == a
        current = device.get(prefix + "today?student=" + second).json()
        assert current.pop("familyRoster") is True
        assert current == pending

        firmware_probe = os.getenv("CLAW4_TEST_ACCELERATOR_EXE")
        if firmware_probe:
            # Input order follows VerifyFamilyWire. Only synthetic study payloads
            # cross this boundary, never the device or admin credentials.
            frames = [a, roster, initial_second, roster, b, saved, recovered, roster,
                      quiz, answered, review, pending]
            encoded = "".join(json.dumps(frame, ensure_ascii=False) + "\n" for frame in frames)
            subprocess.run([firmware_probe, "--family-wire", str(choice)], input=encoded.encode("utf-8"),
                           timeout=20, check=True)

        reduced = admin("update", **{**issued["devices"][0], "students": [first], "defaultStudent": first})
        assert device.get(prefix + "today?student=" + second).status_code == 403
        assert device.post(path, json=body).status_code == 403
        remaining = device.get(prefix + "students").raise_for_status().json()
        assert [s["student"] for s in remaining["students"]] == [first]
        assert remaining["defaultStudent"] is None
        assert device.get(prefix + "today").status_code == 403
        assert device.get(prefix + "today?student=" + first).json() == a
        rotated = admin("rotate", **reduced["devices"][0])
        assert device.get(prefix + "students").status_code == 401
        monkeypatch.setenv("CLAW4_ACCELERATOR_TOKEN", rotated["token"])
        assert device.get(prefix + "today?student=" + first).status_code == 200
        admin("revoke", **rotated["devices"][0])
        assert device.get(prefix + "today?student=" + first).status_code == 401


def test_camera_scope_and_receipt(monkeypatch):
    for k, v in dict(BASE_URL="https://accelerator.home.arpa", TOKEN="scope-test",
                     CHILD_ID="child-1", STUDENTS="a,b").items():
        monkeypatch.setenv("CLAW4_ACCELERATOR_" + k, v)
    sent = []
    def upstream(req):
        sent.append(req)
        assert req.url.path == "/api/device/photo"
        assert req.headers["authorization"] == "Bearer scope-test"
        assert req.headers["x-student"] == "b" and req.content == image
        assert "x-claw4-simulator" not in req.headers
        return httpx.Response(201, json={"queued": len(sent) == 1})
    monkeypatch.setattr(app.state, "accelerator_transport", httpx.MockTransport(upstream), raising=False)
    with TestClient(app) as client:
        token = _register_pair_and_auth(client)
        url = "/api/v1/children/child-1/accelerator/photo"
        image = bytes.fromhex("ffd8ff") + bytes(40) + bytes.fromhex("ffd9")
        headers = {"authorization":"Bearer "+token,"content-type":"image/jpeg","x-photo-mode":"page",
                   "x-study-day":"2026-12-29","x-revision":"5","x-student":"b","x-claw4-simulator":"1"}
        def send(data=image, **overrides):
            return client.post(url,content=data,headers={**headers,**overrides}).status_code
        assert send(authorization="") == 401
        assert send(**{"x-student":"c"}) == 403
        assert send(**{"x-photo-mode":"invalid"}) == 400
        assert send(data=bytes(1048577)) == 413
        assert send(data=b"bad") == 400
        assert not sent
        assert send() == 201
        assert send() == 502
