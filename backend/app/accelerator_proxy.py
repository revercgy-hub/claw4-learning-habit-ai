"""Claw4 Family Backend -> Learning Accelerator v1 device adapter.

Reuses existing Claw4 device challenge/auth JWTs (and device->child ownership)
while keeping Learning Accelerator's device credential server-side.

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
import re
from dataclasses import dataclass, replace
from typing import Callable, Optional
from urllib.parse import urlencode, urlparse

import httpx

ALLOWED_GET_ACTIONS = frozenset({"today", "cards", "questions", "students"})
ALLOWED_POST_ACTIONS = frozenset({"cards/review", "answers", "checkin"})
MAX_POST_BYTES = 2048


@dataclass(frozen=True)
class AcceleratorProxyConfig:
    base_url: str
    token: str
    bound_family_child_id: str
    verify_tls: bool | str = True
    timeout_seconds: float = 5.0
    students: tuple[str, ...] = ()


def load_proxy_config_from_env() -> Optional[AcceleratorProxyConfig]:
    base_url = (os.environ.get("CLAW4_ACCELERATOR_BASE_URL") or "").strip()
    token = (os.environ.get("CLAW4_ACCELERATOR_TOKEN") or "").strip()
    bound_child = (os.environ.get("CLAW4_ACCELERATOR_CHILD_ID") or "").strip()
    ca_file = (os.environ.get("CLAW4_ACCELERATOR_CA_FILE") or "").strip()
    if not base_url or not token or not bound_child:
        return None
    validate_upstream_base_url(base_url)
    verify: bool | str = ca_file if ca_file else True
    scope = os.environ.get("CLAW4_ACCELERATOR_STUDENTS")
    students = tuple(s.strip() for s in scope.split(",")) if scope is not None else ()
    if any(not re.fullmatch(r"[A-Za-z0-9_-]{1,128}", s) for s in students):
        raise ValueError("Invalid student mapping")
    return AcceleratorProxyConfig(
        base_url=base_url.rstrip("/"),
        token=token,
        bound_family_child_id=bound_child,
        verify_tls=verify,
        students=students,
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
    student: Optional[str] = None,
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
    # The device must first own the configured family child. A second,
    # explicit allowlist maps that binding to authorized Accelerator students.
    scope = active_cfg.students
    if (student is not None and student not in scope) or (action == "students" and not scope):
        return 403, {"error": "未授权的学习档案"}
    selected = student if student is not None else (scope[0] if scope else None)
    params = {}
    if not is_post and subject and action != "students":
        params["subject"] = subject
    if selected and action != "students":
        params["student"] = selected
    if params:
        url += "?" + urlencode(params)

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
        if selected and parsed_body.get("student") != selected:
            return 409, {"error": "学生已切换，请刷新进度"}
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
    except (httpx.HTTPError, OSError):
        return 502, {"error": "学习加速器连接中断，请刷新确认结果"}

    if 300 <= resp.status_code < 400:
        return 502, {"error": "拒绝不安全的重定向响应"}

    try:
        payload = resp.json()
    except ValueError:
        return 502, {"error": "学习加速器响应格式异常"}

    if not isinstance(payload, dict):
        return 502, {"error": "学习加速器响应结构异常"}

    if resp.status_code == 200 and action == "students":
        roster = payload.get("students")
        if not isinstance(roster, list):
            return 502, {"error": "学生名单格式异常"}
        visible = [{k: item.get(k) for k in ("student", "name", "grade")}
                   for item in roster if isinstance(item, dict) and item.get("student") in scope]
        if not visible:
            return 403, {"error": "无可用的授权学生"}
        default = scope[0] if any(item["student"] == scope[0] for item in visible) else None
        payload = {"students": visible, "defaultStudent": default}
    elif resp.status_code == 200 and selected and payload.get("student") != selected:
        return 502, {"error": "学习档案不匹配"}
    return resp.status_code, payload


def validation_profile(cfg: AcceleratorProxyConfig, demo: str | None):
    """Only the isolated validation gateway may route to synthetic siblings."""
    if not (os.getenv("CLAW4_VALIDATION_ACCELERATOR") == "1" and
            os.getenv("CLAW4_SYNTHETIC_ROSTER") == "1" and
            cfg.base_url == "http://127.0.0.1:3104"):
        if demo is not None:
            raise ValueError("synthetic roster disabled")
        return cfg, 0
    if cfg.students:
        raise ValueError("cannot mix family and synthetic rosters")
    key = "9" if demo is None else demo
    ports = {"7": 3105, "8": 3106, "9": 3104}
    if key not in ports:
        raise ValueError("unknown synthetic profile")
    return replace(cfg, base_url=f"http://127.0.0.1:{ports[key]}"), int(key)


MAX_PHOTO_BYTES = 1024 * 1024


def forward_photo(cfg, image, student, revision, date, mode, transport=None):
    if student not in cfg.students:
        return 403
    if len(image) > MAX_PHOTO_BYTES:
        return 413
    if (mode not in ("single", "page") or not re.fullmatch(r"[0-9]{1,15}", revision)
            or not re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}", date)
            or len(image) < 32 or image[:3].hex() != "ffd8ff" or image[-2:].hex() != "ffd9"):
        return 400
    try:
        validate_upstream_base_url(cfg.base_url)
        with httpx.Client(verify=cfg.verify_tls, timeout=15, trust_env=False,
                          follow_redirects=False, transport=transport) as client:
            res = client.post(cfg.base_url.rstrip("/") + "/api/device/photo", content=image, headers={
                "Authorization": "Bearer " + cfg.token, "Content-Type": "image/jpeg",
                "X-Student": student, "X-Revision": revision, "X-Study-Day": date, "X-Photo-Mode": mode})
            if res.status_code == 201 and res.json() == {"queued": True}:
                return 201
            return res.status_code if res.status_code in (400, 401, 403, 409, 413, 429) else 502
    except (httpx.HTTPError, OSError, ValueError):
        return 502
