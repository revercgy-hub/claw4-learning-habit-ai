"""Read-only M2-LA-09 build evidence. No serial access or flash operations."""
import argparse
import hashlib
import json
from pathlib import Path

from build_device import (BOARD_OVERLAY, BOARD_RELATIVE, PACKAGE, ROOT,
                          ensure_m1_wifi_nvs_guard, verify_component_lock,
                          verify_m1_endpoint_sources)
from flash_plan import partitions
from stage_device import LEARNING_PREVIEW_CORE, TIMER_PREVIEW_CORE


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(source, ca, origin, live_table, require_photo=False):
    source = source.resolve()
    build = source / "build"
    manifest = source / "v6-stage-manifest.json"
    stage = json.loads(manifest.read_text(encoding="utf-8"))
    lock = json.loads((ROOT / "integration/v6/baseline.lock.json").read_text(encoding="utf-8"))
    require(stage["variant"] == "m1" and stage["timer_preview"] and stage["learning_linked"]
            and "learning_usb_pairing" not in stage, "Wrong preview or pairing enabled")
    require(stage["upstream_sha"] == lock["sources"]["xiaozhi"]["sha"], "Wrong upstream")
    verify_component_lock(source, ROOT / lock["device_component_lock"], local_override=True)
    verify_m1_endpoint_sources(source)
    wifi = ensure_m1_wifi_nvs_guard(source)
    config = (source / "sdkconfig").read_text(encoding="utf-8").splitlines()
    for flag in ('CONFIG_IDF_TARGET="esp32p4"', 'CONFIG_CLAW4_TIMER_PREVIEW=y',
                 'CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y', 'CONFIG_PARTITION_TABLE_OFFSET=0x9000',
                 'CONFIG_BOARD_TYPE_CLAW4_LEARNING_V6=y', '# CONFIG_SECURE_BOOT is not set',
                 '# CONFIG_SECURE_FLASH_ENC_ENABLED is not set'):
        require(flag in config, f"Configuration mismatch: {flag}")
    board = source / BOARD_RELATIVE
    core = source / "main/claw4_learning_core"
    timer = source / "main/claw4_timer_core"
    for path in BOARD_OVERLAY.rglob("*"):
        if path.is_file():
            recorded = stage["overlay_sha256"][path.relative_to(ROOT).as_posix()]
            require(recorded == digest(path) == digest(board / path.relative_to(BOARD_OVERLAY)),
                    f"Stale board file: {path.name}")
    for section, destination in (("learning_core_sha256", core), ("timer_core_sha256", timer)):
        for name, recorded in stage[section].items():
            original = (ROOT / "integration" if name.startswith("metalio_claw4/")
                        else ROOT / "firmware/main") / name
            require(digest(original) == recorded == digest(destination / name), f"Stale core: {name}")
    tls = stage["learning_lan_tls"]
    public = ca.read_bytes().replace(b"\r\n", b"\n").rstrip(b"\n") + b"\n"
    require(tls["origin"] == origin and hashlib.sha256(public).hexdigest() == tls["certificate_sha256"]
            and digest(core / "learning_lan_ca.inc") == tls["include_sha256"], "TLS inputs differ")
    commands = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    compiled = {Path(x["file"]).resolve(): x["command"] for x in commands}
    required = [board / name for name in ("accelerator_lvgl_view.cc", "learning_today.cc",
                                         "learning_preview.cc", "timer_preview.cc")]
    required.extend(core / name for name in LEARNING_PREVIEW_CORE)
    required.extend(timer / name for name in TIMER_PREVIEW_CORE if name.endswith(".cpp"))
    required.append(source / "components" / PACKAGE / "wifi_manager.cc")
    for path in required:
        require(path in compiled, f"Missing compilation unit: {path.name}")
    worker = compiled[board / "learning_today.cc"]
    require(all(flag in worker for flag in ("CLAW4_LEARNING_LAN_CA=1", "CLAW4_LEARNING_PREVIEW=1")),
            "Missing learning definitions")
    table = partitions(live_table.read_bytes())
    require(table == partitions((build / "partition_table/partition-table.bin").read_bytes()),
            "Partition layout differs from the saved live table")
    slots = [row for row in table if row[0] == "ota_0"]
    require(len(slots) == 1 and slots[0][1:] == (0, 16, 0x200000, 9 * 1024**2, 0), "Unexpected OTA slot")
    app = build / "xiaozhi.bin"
    data = app.read_bytes()
    elf = digest(build / "xiaozhi.elf")
    require(data[:1] == b"\xe9" and data[176:208].hex() == elf, "App and ELF differ")
    require(public in data and origin.encode() in data and b"ACCEL_DONE" in data, "Missing worker/TLS")
    if "family_pairing" in stage:
        include = core / "learning_family.inc"
        require("existing_pairing" not in stage and
                digest(include) == stage["family_pairing"]["include_sha256"] and
                include.read_bytes().split(b'"')[1] in data and
                all(tag in data for tag in (b"family_cfg", b"family_study", b"LEARNING_PAIRING_READY"))
                and b"claw4_v6study" not in data, "Family storage or provisioning mismatch")
    else:
        require(not (core / "learning_family.inc").exists(), "Unexpected family pairing")
    if "existing_pairing" in stage:
        include = core / "learning_existing_pairing.inc"
        require(digest(include) == stage["existing_pairing"]["include_sha256"]
                and include.read_bytes().split(b'"')[1] in data
                and b"LEARNING_BOUND" in data and b"v6_pairing" in data
                and b"LEARNING_PAIRING_READY" not in data and "CLAW4_LEARNING_USB_PAIRING" not in worker,
                "Read-only pairing support missing or USB provisioning enabled")
    require(b"LVGL_STACK_MIN=" in data, "Missing LVGL stack diagnostics")
    if require_photo:
        for flag in ("CONFIG_CAMERA_OV2710=y", "CONFIG_ESP_VIDEO_ENABLE_ISP=y",
                     "# CONFIG_ESP_VIDEO_ENABLE_ISP_PIPELINE_CONTROLLER is not set",
                     "CONFIG_CAMERA_OV2710_MIPI_DEFAULT_FMT_RAW10_1920X1080_25FPS=y"):
            require(flag in config, f"Missing photo sensor setting: {flag}")
        # Small string initializers need not survive as contiguous literals in flash.
        symbols = (build / "xiaozhi.elf").read_bytes()
        require(b"create_ipa_array" not in symbols, "Incompatible IPA controller linked")
        for header in (b"X-Photo-Mode", b"X-Revision", b"X-Student", b"X-Study-Day", b"image/jpeg"):
            require(header in symbols, f"Missing photo request field: {header!r}")
        for marker in (b"/accelerator/photo", b"preview_format", "拍照录题".encode(),
                       "确认上传".encode(), "正在打开相机".encode()):
            require(marker in data, f"Missing photo marker: {marker!r}")
    free = slots[0][4] - len(data)
    require(free >= 0, "App exceeds ota_0")
    evidence = dict(target="esp32p4", app_bytes=len(data), app_sha256=digest(app), elf_sha256=elf,
                ota_0_free_bytes=free, manifest_sha256=digest(manifest), wifi_files=len(wifi),
                live_table_sha256=digest(live_table), checked_units=len(required))
    if require_photo:
        evidence.update(camera="OV2710 1080p", photo_markers=True, ipa_controller=False, hardware_verified=False)
    return evidence


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("source", "ca", "live-table"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--origin", required=True)
    parser.add_argument("--require-photo", action="store_true")
    print(json.dumps(verify(**vars(parser.parse_args())), indent=2))
