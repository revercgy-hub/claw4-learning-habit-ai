"""Host pytest suite for Family Backend -> Learning Accelerator v1 proxy adapter."""
from __future__ import annotations

import json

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
