"""Bounded synthetic family exercise in a dedicated NAS validation slot."""
import argparse
import base64
from contextlib import contextmanager
import fcntl
import hashlib
import hmac
import json
import os
from pathlib import Path
import secrets
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import time

import httpx


SLOT = Path(__file__).resolve().parent
BASE = SLOT.parent
ROOT = BASE.parent
NODE = BASE / "node-v24.22.3-linux-x64/bin/node"
LOOP = "127.0.0.1"
APP_PORT = 3107


def require(ok, label):
    if not ok:
        raise RuntimeError(label)


def check_free(host, port):
    with socket.socket() as sock:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind((host, port))


@contextmanager
def service(cmd, directory, env, host, port, health, ca=None):
    check_free(host, port)
    proc = subprocess.Popen(cmd, cwd=directory, env=env, stdin=subprocess.DEVNULL,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        scheme = "https" if ca else "http"
        with httpx.Client(base_url=f"{scheme}://{host}:{port}", timeout=8, trust_env=False,
                          verify=ssl.create_default_context(cafile=str(ca)) if ca else True) as c:
            for _ in range(100):
                require(proc.poll() is None, f"startup failed on {port}")
                try:
                    ready = c.get(health).is_success
                except httpx.ConnectError:
                    ready = False
                if ready:
                    require(proc.poll() is None, "unexpected listener")
                    yield c
                    return
                time.sleep(.2)
            raise TimeoutError(f"service {port} not ready")
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


def seed(app):
    def store(**fields):
        return app.post("/api/store", json=fields).raise_for_status().json()

    family = app.get("/api/store").raise_for_status().json()
    require(len(family["childrenOrder"]) == 1, "expected a new synthetic store")
    first = family["childrenOrder"][0]
    workspace = family["workspaces"][first]
    workspace["profile"].update(name="联调九", grade="grade9")
    store(action="save", childId=first, workspace=workspace)
    students = [first]
    for name, grade in [("联调七", 7), ("联调八", 8), ("联调同学", 7)]:
        result = store(action="create", profile={"name": name, "grade": f"grade{grade}"})
        students.append(result["childrenOrder"][-1])
    pin = str(1000 + secrets.randbelow(9000))
    store(action="settings", newPin=pin)

    def admin(action, **fields):
        return app.post("/api/claw4-admin", headers={"X-Claw4-Admin": "1"},
                        json={**fields, "pin": pin, "action": action}).raise_for_status().json()

    grant = admin("create", name="隔离测试机", students=students, defaultStudent=first)
    return students, grant, admin


def authenticate(device, pairing):
    identity = pairing["device_id"]
    ch = device.post("/api/v1/devices/challenge", json={"device_id": identity})
    data = ch.raise_for_status().json()
    message = "|".join([identity, data["challenge_id"], data["nonce"]])
    signature = hmac.digest(pairing["device_secret"].encode(), message.encode(), hashlib.sha256)
    result = device.post("/api/v1/devices/auth", json={
        "device_id": identity, "challenge_id": data["challenge_id"], "nonce": data["nonce"],
        "challenge_signature": base64.b64encode(signature).decode(),
    })
    device.headers["Authorization"] = "Bearer " + result.raise_for_status().json()["access_token"]


def exercise(device, prefix, app, students, admin, grant):
    def read(action, sid):
        result = device.get(prefix + action, params={"student": sid}).raise_for_status().json()
        require(result["student"] == sid and "demoGrade" not in result, "student mismatch")
        return result

    def write(action, snapshot, **fields):
        version = {k: snapshot[k] for k in ("student", "revision", "today")}
        params = {"student": version["student"]}
        body = {**version, **fields}
        result = device.post(prefix + action, params=params, json=body).raise_for_status().json()
        require(result["revision"] == version["revision"] + 1 and
                result["student"] == version["student"], "invalid receipt")
        require(device.post(prefix + action, params=params, json=body).status_code == 409,
                "accepted stale post")
        return result

    original = {}
    for sid, grade in zip(students, (9, 7, 8, 7)):
        original[sid] = read("today", sid)
        require(original[sid]["grade"] == f"grade{grade}" and original[sid]["familyRoster"],
                "profile mismatch")
        for path in ("cards", "questions"):
            item = read(path, sid)[path[:-1]]
            require(item["grade"] == f"grade{grade}", "lesson scope")
    first, seven, eight, peer = students
    card = read("cards", seven)
    saved = write("cards/review", card, id=card["card"]["id"], rating="good", nextSubject="")
    quiz = read("questions", eight)
    question = quiz["question"]
    require("correctOptionIndex" not in question, "answer disclosed")
    # Force one mistake in this disposable family only.
    key = app.get("/api/questions", params={"ids": question["id"]}).json()["items"][0]
    choice = (key["correctOptionIndex"] + 1) % len(question["options"])
    answer = write("answers", quiz, id=question["id"], choice=choice, nextSubject="")
    require(not answer["result"]["correct"], "expected mistake")
    review = device.get(prefix + "cards", params={"student": eight, "subject": "mistakes-0"})
    require(question["stem"] in review.raise_for_status().json()["card"]["front"], "missing review")
    pending = write("checkin", read("today", eight), id="math", mode="hard")
    require(pending["counts"]["offline"]["math"]["status"] == "pending" and
            pending["earned"] == answer["earned"], "unapproved reward")
    require(read("today", seven)["revision"] == saved["revision"], "lost progress")
    for sid in (first, peer):
        require(read("today", sid) == original[sid], "leaked progress")
    require(device.get(prefix + "today?demo=7").status_code == 403, "demo routing enabled")
    print("PASS four profiles, grades, review, answers, pending, replay x3, sibling isolation", flush=True)
    reduced = admin("update", **{**grant["devices"][0], "students": [eight], "defaultStudent": eight})
    require(device.get(prefix + "today", params={"student": seven}).status_code == 403, "stale scope")
    remaining = device.get(prefix + "students").raise_for_status().json()
    require([s["student"] for s in remaining["students"]] == [eight] and
            remaining["defaultStudent"] is None, "silent fallback")
    admin("revoke", **reduced["devices"][0])
    require(device.get(prefix + "students").status_code == 401, "revocation failed")
    print("PASS grant reduction, no automatic reassignment, revoke", flush=True)


def run(seconds):
    require(ROOT.name.startswith("claw4-learning-validation-") and SLOT.name.startswith("family-"),
            "must run from dedicated validation slot")
    host, port = ("192.168.3.100", 8744) if seconds else (LOOP, 8745)
    cert = BASE / ("tls/test.crt" if seconds else "tls/local.crt")
    key = ROOT / ("lan-tls/server.key" if seconds else "data/server.key")
    ca = ROOT / "lan-tls/ca.crt" if seconds else cert
    pairing = json.loads((ROOT / "data/m2-device-test-pairing.json").read_text())
    env = dict(PATH=f"{NODE.parent}:/usr/bin:/bin", NO_PROXY="localhost,127.0.0.1",
               NEXT_TELEMETRY_DISABLED="1", TZ="Asia/Shanghai", LANG="C.UTF-8")
    with tempfile.TemporaryDirectory(dir=SLOT, prefix="synthetic-") as scratch:
        with service([NODE, "node_modules/next/dist/bin/next", "start", "-H", LOOP, "-p", str(APP_PORT)],
                     SLOT / "accelerator", dict(env, MINXUE_DATA_DIR=scratch, CLAW4_WEEKEND_PAPER="1"),
                     LOOP, APP_PORT, "/api/store") as app:
            students, grant, admin = seed(app)
            gateway = dict(env, CLAW4_TZ="Asia/Shanghai", CLAW4_VALIDATION_ACCELERATOR="1",
                           CLAW4_DATABASE_URL=f"sqlite:///{ROOT}/data/family.db",
                           CLAW4_BACKEND_CREDENTIAL_FILE=str(ROOT / "data/credentials.json"),
                           CLAW4_ACCELERATOR_CHILD_ID=pairing["child_id"],
                           CLAW4_ACCELERATOR_STUDENTS=",".join(students),
                           CLAW4_ACCELERATOR_BASE_URL=f"http://{LOOP}:{APP_PORT}",
                           CLAW4_ACCELERATOR_TOKEN=grant["token"])
            with service([ROOT / "venv/bin/python", "-B", "-m", "uvicorn", "app.lan_validation:app",
                          "--host", host, "--port", str(port), "--no-access-log", "--ssl-keyfile", key,
                          "--ssl-certfile", cert], SLOT / "backend", gateway, host, port, "/health", ca) as device:
                prefix = f"/api/v1/children/{pairing['child_id']}/accelerator/"
                require(device.get(prefix + "today").status_code == 401 and
                        device.get("/api/store").status_code == 404, "gateway not restricted")
                authenticate(device, pairing)
                roster = device.get(prefix + "students").raise_for_status().json()
                require([s["student"] for s in roster["students"]] == students and
                        [s["name"] for s in roster["students"]] ==
                        ["联调九", "联调七", "联调八", "联调同学"] and
                        roster["defaultStudent"] == students[0], "scope mismatch")
                print("PASS TLS, challenge, restricted device gateway, roster=4", flush=True)
                if seconds:
                    print(f"Ready for synthetic device testing for {seconds}s", flush=True)
                    baseline = app.get("/api/store").raise_for_status().json()
                    time.sleep(seconds)
                    final = app.get("/api/store").raise_for_status().json()
                    changed = sum(baseline["workspaces"][sid]["revision"] !=
                                  final["workspaces"][sid]["revision"] for sid in students)
                    print(f"Device window closed, changed profiles={changed}", flush=True)
                else:
                    exercise(device, prefix, app, students, admin, grant)
    check_free(LOOP, APP_PORT)
    check_free(host, port)
    print("PASS stopped, temporary profiles removed")


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("--device-seconds", type=int, default=0)
    seconds = args.parse_args().device_seconds
    require(0 <= seconds <= 1800, "invalid duration")
    os.umask(0o077)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    signal.signal(signal.SIGHUP, lambda *_: sys.exit(129))
    with (BASE / "run/family-control.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        for port in (3104, 3105, 3106, 8743, 8744, APP_PORT, 8745):
            check_free("0.0.0.0", port)
        run(seconds)
