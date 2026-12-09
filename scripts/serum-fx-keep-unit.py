#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Keep one FX unit of rack 0 of a preset (every other unit of every rack is disabled and every slot on an FX parameter bypassed) and set its parameters.

Usage: scripts/serum-fx-keep-unit.py SRC.SerumPreset OUT.SerumPreset --unit FXDelay [--set kParamWet=100 ...]
  The unit is the first unit of rack 0 whose module key is --unit; --set KEY=JSON changes a plain parameter of that unit (written into plainParams). Prints OUT. Exit 0 / 1.
"""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import ensure_plain, load_preset, save_preset  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("src", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--unit", required=True)
    ap.add_argument("--set", action="append", default=[])
    a = ap.parse_args()
    prefix, fmt, data = load_preset(a.src)
    unit = next((u for u in data["FXRack0"]["FX"] if a.unit in u), None)
    if unit is None:
        print(f"no {a.unit} in rack 0 of {a.src}", file=sys.stderr)
        return 1
    for k in range(3):
        for u in data[f"FXRack{k}"].get("FX", []):
            for key, val in u.items():
                if key.startswith("FX") and isinstance(val, dict) and u is not unit:
                    ensure_plain(val)["kParamEnable"] = 0.0
    for k in range(64):
        ms = data.get(f"ModSlot{k}")
        if isinstance(ms, dict) and ms.get("destModuleTypeString", "").startswith("FX"):
            ensure_plain(ms)["kParamBypass"] = 1.0
    pp = ensure_plain(unit[a.unit])
    for item in a.set:
        key, _, val = item.partition("=")
        pp[key] = json.loads(val)
    save_preset(a.out, prefix, fmt, data)
    print(a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
