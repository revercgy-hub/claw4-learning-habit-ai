"""Test-only Uvicorn app. Inject faults *after* the local v1 commit."""
import os
from pathlib import Path
import time

import httpx

from app.main import app as family
from app.lan_validation import app as validation


class LostReceipts(httpx.BaseTransport):
    def __init__(self):
        self.writes = 0
        self.fail_read = False
        self.audit = Path(os.environ["CLAW4_TEST_AUDIT"])

    def handle_request(self, request):
        assert request.url.host == "127.0.0.1"
        assert request.url.path.startswith("/api/device/")
        if request.method == "GET" and self.fail_read:
            self.fail_read = False
            raise httpx.ConnectError("offline during refresh")
        with httpx.HTTPTransport() as wire:
            response = wire.handle_request(request)
            response.read()
        if request.method != "POST":
            return response
        assert request.url.path == "/api/device/answers"
        self.writes += 1
        index = self.writes
        with self.audit.open("a", encoding="ascii") as log:
            print(response.status_code, file=log)
        assert response.status_code == 200
        if index == 1:
            self.fail_read = True
            raise httpx.ReadError("connection lost after commit")
        if index == 2:
            return httpx.Response(504, json={"error": "gateway timeout"})
        if index == 3:
            payload = response.json()
            del payload["result"]
            return httpx.Response(200, json=payload)
        if index == 4:
            return httpx.Response(200, content=b"{")
        if index == 5:
            time.sleep(2.0)  # Exceeds the host client's one-second socket timeout.
        return response


family.state.accelerator_transport = LostReceipts()


async def app(scope, receive, send):
    # Only the local harness registers/claims the synthetic device. Exercise
    # the real validation allowlist for auth and all subsequent device calls.
    setup = scope.get("path") in {"/api/v1/devices/register", "/api/v1/devices/claim"}
    await (family if setup else validation)(scope, receive, send)
