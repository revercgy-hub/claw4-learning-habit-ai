"""Claw4 Family Backend -> Learning Accelerator v1 device adapter.

Reuses existing Claw4 device challenge/auth JWTs (and device->child ownership)
while keeping Learning Accelerator's fixed `CLAW4_TOKEN` server-side.

Security & privacy invariants:
  * Disabled by default when `CLAW4_ACCELERATOR_BASE_URL`,
    `CLAW4_ACCELERATOR_TOKEN`, or `CLAW4_ACCELERATOR_CHILD_ID` is unset.
  * Forbids `/api/claw4-simulator`, `/api/store`, or simulator headers.
  * Requires `https://` for non-loopback hosts (loopback `http://127.0.0.1` /
    `http://localhost` is allowed only for isolated local integration tests).
  * Never logs tokens, real learner names, or study payloads.
"""
from __future__ import annotations

import json
import os
from dataclasses import dataclass, replace
from typing import Callable, Optional
from urllib.parse import urlencode, urlparse

import httpx

ALLOWED_GET_ACTIONS = frozenset({"today", "cards", "questions"})
ALLOWED_POST_ACTIONS = frozenset({"cards/review", "answers", "checkin"})
MAX_POST_BYTES = 2048


@dataclass(frozen=True)
class AcceleratorProxyConfig:
    base_url: str
    token: str
    bound_family_child_id: str
    verify_tls: bool | str = True
    timeout_seconds: float = 5.0


def load_proxy_config_from_env() -> Optional[AcceleratorProxyConfig]:
    base_url = (os.environ.get("CLAW4_ACCELERATOR_BASE_URL") or "").strip()
    token = (os.environ.get("CLAW4_ACCELERATOR_TOKEN") or "").strip()
    bound_child = (os.environ.get("CLAW4_ACCELERATOR_CHILD_ID") or "").strip()
    ca_file = (os.environ.get("CLAW4_ACCELERATOR_CA_FILE") or "").strip()
    if not base_url or not token or not bound_child:
        return None
    validate_upstream_base_url(base_url)
    verify: bool | str = ca_file if ca_file else True
    return AcceleratorProxyConfig(
        base_url=base_url.rstrip("/"),
        token=token,
        bound_family_child_id=bound_child,
        verify_tls=verify,
    )


def validate_upstream_base_url(base_url: str) -> None:
    if "claw4-simulator" in base_url or "/api/store" in base_url:
        raise ValueError("Forbidden simulator or full-store URL in accelerator config")
    parsed = urlparse(base_url)
    if parsed.username or parsed.password or parsed.query or parsed.fragment:
        raise ValueError("Accelerator base URL must be a clean origin without credentials or query")
    host = (parsed.hostname or "").lower()
    if not host:
        raise ValueError("Accelerator base URL missing hostname")
    if parsed.scheme == "https":
        return
    if parsed.scheme == "http" and host in {"127.0.0.1", "localhost", "::1"}:
        return
    raise ValueError("Cross-device Learning Accelerator URL must use https://")


def forward_accelerator_request(
    config: Optional[AcceleratorProxyConfig],
    *,
    method: str,
    action: str,
    subject: Optional[str] = None,
    raw_body: bytes = b"",
    transport: Optional[httpx.BaseTransport] = None,
    config_loader: Callable[[], Optional[AcceleratorProxyConfig]] = load_proxy_config_from_env,
) -> tuple[int, dict]:
    active_cfg = config if config is not None else config_loader()
    if active_cfg is None:
        return 401, {"error": "设备未配置学习加速器绑定"}

    try:
        validate_upstream_base_url(active_cfg.base_url)
    except ValueError:
        return 503, {"error": "学习加速器地址配置不安全"}

    is_post = method.upper() == "POST"
    allowed = ALLOWED_POST_ACTIONS if is_post else ALLOWED_GET_ACTIONS
    if action not in allowed:
        return 404, {"error": "接口或方法不支持"}

    url = f"{active_cfg.base_url.rstrip('/')}/api/device/{action}"
    if not is_post and subject:
        url = f"{url}?{urlencode({'subject': subject})}"

    headers = {
        "Authorization": f"Bearer {active_cfg.token}",
        "Accept": "application/json",
    }
    content: Optional[bytes] = None
    if is_post:
        if len(raw_body) > MAX_POST_BYTES:
            return 413, {"error": "提交内容过长"}
        try:
            parsed_body = json.loads(raw_body.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            return 400, {"error": "无效 JSON"}
        if not isinstance(parsed_body, dict):
            return 400, {"error": "无效操作"}
        headers["Content-Type"] = "application/json"
        content = raw_body

    try:
        with httpx.Client(
            verify=active_cfg.verify_tls,
            timeout=active_cfg.timeout_seconds,
            follow_redirects=False,
            transport=transport,
        ) as client:
            resp = client.request(
                "POST" if is_post else "GET",
                url,
                headers=headers,
                content=content,
            )
    except httpx.HTTPError:
        return 502, {"error": "学习加速器连接中断，请刷新确认结果"}

    if 300 <= resp.status_code < 400:
        return 502, {"error": "拒绝不安全的重定向响应"}

    try:
        payload = resp.json()
    except ValueError:
        return 502, {"error": "学习加速器响应格式异常"}

    if not isinstance(payload, dict):
        return 502, {"error": "学习加速器响应结构异常"}

    return resp.status_code, payload


def validation_profile(cfg: AcceleratorProxyConfig, demo: str | None):
    """Only the isolated validation gateway may route to synthetic siblings."""
    if not (os.getenv("CLAW4_VALIDATION_ACCELERATOR") == "1" and
            os.getenv("CLAW4_SYNTHETIC_ROSTER") == "1" and
            cfg.base_url == "http://127.0.0.1:3104"):
        if demo is not None:
            raise ValueError("synthetic roster disabled")
        return cfg, 0
    key = "9" if demo is None else demo
    ports = {"7": 3105, "8": 3106, "9": 3104}
    if key not in ports:
        raise ValueError("unknown synthetic profile")
    return replace(cfg, base_url=f"http://127.0.0.1:{ports[key]}"), int(key)
