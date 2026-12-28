"""Generate a separate diagnostic Ninja plan for an existing validation build."""
import argparse
import json
from pathlib import Path


def create_plan(source: Path) -> Path:
    stage = json.loads((source / "v6-stage-manifest.json").read_text(encoding="utf-8"))
    if (stage["variant"] != "m1" or not stage.get("learning_linked") or
            "learning_usb_pairing" in stage or
            stage.get("learning_lan_tls", {}).get("origin") != "https://192.168.3.100:8744"):
        raise ValueError("Requires the isolated m1 device build with read-only pairing")
    build = source / "build"
    lines = (build / "build.ninja").read_text(encoding="utf-8").splitlines(keepends=True)
    for unit in ("learning_preview.cc", "accelerator_lvgl_view.cc"):
        indices = [i for i, line in enumerate(lines) if line.startswith("build ") and
                   f"/claw4-learning-v6/{unit}.obj:" in line]
        if len(indices) != 1:
            raise ValueError(f"Expected one compilation rule for {unit}")
        for i in range(indices[0] + 1, len(lines)):
            if not lines[i].startswith("  "):
                raise ValueError(f"No compiler defines for {unit}")
            if lines[i].startswith("  DEFINES = "):
                if "CLAW4_FAMILY_SMOKE" in lines[i] or "CLAW4_LEARNING_USB_PAIRING" in lines[i]:
                    raise ValueError("Unexpected base build flags")
                lines[i] = lines[i].replace("  DEFINES = ", "  DEFINES = -DCLAW4_FAMILY_SMOKE=1 ")
                break
        else:
            raise ValueError("Truncated Ninja file")
    result = build / "family-smoke.ninja"
    result.write_text("".join(lines), encoding="utf-8", newline="\n")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    print(create_plan(parser.parse_args().source.resolve()))
