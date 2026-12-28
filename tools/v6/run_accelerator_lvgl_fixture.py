"""Build and run the 720x720 Host LVGL 9.5 fixture for Learning Accelerator v1,
convert raw RGB888 captures to PNGs (stdlib zlib/struct, zero third-party deps),
and verify touch flows, memory footprint, and render latency."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import zlib

ROOT = Path(__file__).resolve().parents[2]


def write_png_rgb888(raw_rgb: bytes, width: int, height: int, png_path: Path) -> None:
    assert len(raw_rgb) == width * height * 3
    stride = width * 3
    scanlines = bytearray()
    for y in range(height):
        scanlines.append(0)  # Filter type 0 (None)
        row = raw_rgb[y * stride : (y + 1) * stride]
        scanlines.extend(row)

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(scanlines), level=9)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")
    png_path.write_bytes(png)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lvgl", type=Path, required=True)
    parser.add_argument("--fonts", type=Path, required=True)
    parser.add_argument("--cxx", type=Path, required=True)
    parser.add_argument("--cc", type=Path, required=True)
    parser.add_argument("--family-smoke", action="store_true", help="Run the read-only synthetic roster scenario")
    parser.add_argument("--out", type=Path, default=ROOT / "out/accelerator-lvgl")
    args = parser.parse_args()

    out_dir = args.out.resolve()
    obj_dir = out_dir / "obj"
    shot_dir = out_dir / "screenshots"
    obj_dir.mkdir(parents=True, exist_ok=True)
    shot_dir.mkdir(parents=True, exist_ok=True)

    lv_conf = out_dir / "lv_conf.h"
    lv_conf.write_text(
        "#ifndef LV_CONF_H\n"
        "#define LV_CONF_H\n"
        "#define LV_COLOR_DEPTH 24\n"
        "#define LV_MEM_SIZE (256U * 1024U)\n"
        "#define LV_USE_LOG 0\n"
        "#define LV_FONT_MONTSERRAT_14 1\n"
        "#define LV_FONT_FMT_TXT_LARGE 1\n"
        "#define LV_USE_FONT_COMPRESSED 1\n"
        "#define LV_USE_FLEX 1\n"
        "#define LV_USE_GRID 1\n"
        "#define LV_USE_OBSERVER 0\n"
        "#define LV_USE_THORVG_INTERNAL 0\n"
        "#define LV_USE_LOTTIE 0\n"
        "#endif\n",
        encoding="utf-8",
    )

    env = os.environ.copy()
    env["PATH"] = str(args.cxx.parent) + os.pathsep + env["PATH"]

    c_sources = list((args.lvgl / "src").rglob("*.c")) + list((args.fonts / "src").glob("*.c"))
    # Exclude optional heavy third-party ASM/SIMD/GPU backends in LVGL src
    filtered_c = []
    skip_parts = {"thorvg", "libs", "drivers", "osal", "helium", "neon", "blend_arm2d", "vg_lite", "dma2d", "nema_gfx", "pxp", "renesas", "sdl", "opengles"}
    for src in c_sources:
        rel_parts = set(src.relative_to(args.lvgl).parts) if src.is_relative_to(args.lvgl) else set()
        if rel_parts & skip_parts:
            continue
        filtered_c.append(src)
    # Keep LVGL osal core + os_none + bin_decoder
    for extra in (
        args.lvgl / "src/osal/lv_os.c",
        args.lvgl / "src/osal/lv_os_none.c",
        args.lvgl / "src/libs/bin_decoder/lv_bin_decoder.c",
    ):
        if extra.is_file():
            filtered_c.append(extra)

    common_inc = [
        f"-I{out_dir}",
        f"-I{args.lvgl}",
        f"-I{args.lvgl / 'src'}",
        f"-I{args.fonts / 'include'}",
        "-DLV_CONF_INCLUDE_SIMPLE=1",
        "-DLV_LVGL_H_INCLUDE_SIMPLE=1",
    ]

    objects: list[Path] = []
    for c_file in filtered_c:
        rel_key = str(c_file.relative_to(args.lvgl if c_file.is_relative_to(args.lvgl) else args.fonts))
        safe_name = rel_key.replace("\\", "_").replace("/", "_") + ".o"
        obj = obj_dir / safe_name
        if not obj.exists() or obj.stat().st_mtime < c_file.stat().st_mtime:
            subprocess.run(
                [str(args.cc), "-O2", *common_inc, "-c", str(c_file), "-o", str(obj)],
                check=True,
                env=env,
            )
        objects.append(obj)

    ar = args.cc.parent / "ar.exe"
    lv_lib = out_dir / "liblvgl_host.a"
    if lv_lib.exists():
        lv_lib.unlink()
    chunk_size = 80
    for idx in range(0, len(objects), chunk_size):
        subprocess.run(
            [str(ar), "rcs", str(lv_lib), *[str(o) for o in objects[idx : idx + chunk_size]]],
            check=True,
            env=env,
        )

    cxx_sources = [
        ROOT / "firmware/main/accelerator/accelerator_client.cpp",
        ROOT / "firmware/main/accelerator/accelerator_text.cpp",
        ROOT / "firmware/main/accelerator/accelerator_codec.cpp",
        ROOT / "firmware/main/accelerator/accelerator_session.cpp",
        ROOT / "integration/v6/board/claw4-learning-v6/accelerator_lvgl_view.cc",
        ROOT / "tools/v6/accelerator_lvgl_fixture.cc",
    ]
    exe = out_dir / "accelerator_lvgl_fixture.exe"
    subprocess.run(
        [
            str(args.cxx),
            "-std=c++17",
            *(["-DCLAW4_FAMILY_SMOKE=1"] if args.family_smoke else []),
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            *common_inc,
            f"-I{ROOT / 'firmware/main'}",
            f"-I{ROOT / 'firmware/tests'}",
            f"-I{ROOT / 'integration/v6/board/claw4-learning-v6'}",
            *[str(s) for s in cxx_sources],
            str(lv_lib),
            "-lws2_32",
            "-o",
            str(exe),
        ],
        check=True,
        env=env,
    )

    font_bin = args.fonts / "cbin/font_noto_sans_common_20_4.bin"
    subprocess.run([str(exe), str(font_bin), str(shot_dir)], check=True, env=env)

    png_files = []
    for rgb_file in sorted(shot_dir.glob("*.rgb")):
        png_path = rgb_file.with_suffix(".png")
        write_png_rgb888(rgb_file.read_bytes(), 720, 720, png_path)
        rgb_file.unlink()
        png_files.append(png_path.name)

    metrics = json.loads((shot_dir / "lvgl_metrics.json").read_text(encoding="utf-8"))
    metrics["screenshots"] = png_files
    assert metrics["missing_glyphs"] == 0
    assert metrics["lvgl_heap_max_used_bytes"] < 128 * 1024
    assert metrics["ui_render_max_ms"] < 50.0
    (shot_dir / "lvgl_metrics.json").write_text(json.dumps(metrics, indent=2), encoding="utf-8")
    print(json.dumps(metrics, indent=2))


if __name__ == "__main__":
    main()
