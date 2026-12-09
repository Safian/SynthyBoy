#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Which parameters of the enabled FX unit of a probe preset the instrument keeps in its own saved state, and which it drops because they equal its default.

Usage: scripts/serum-state-defaults.py SENT.SerumPreset STATE.afterset
  SENT is the preset given to the reference runner (`--probe --preset SENT --dump-state PREFIX` writes PREFIX.afterset), the unit under test is its slot with kParamEnable 1.0.
  The instrument writes a parameter only when it differs from its default (a file that states the default is saved without it): `default` = the value given equals the
  source default exactly, `kept` = it does not (a rounded decimal of the default is `kept`, too: check such a value by the audio of the unit).
  Prints one line per given parameter: `kParamX GIVEN default|kept`. Exit 0, 1 when the unit is not found.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import load_preset  # noqa: E402


def enabled_unit(data):
    for rk in ("FXRack0", "FXRack1", "FXRack2"):
        rack = data.get(rk)
        for i, slot in enumerate(rack.get("FX", []) if isinstance(rack, dict) else []):
            for name, v in slot.items():
                if name.startswith("FX") and isinstance(v, dict) and isinstance(v.get("plainParams"), dict) and v["plainParams"].get("kParamEnable") == 1.0:
                    return rk, i, name, v["plainParams"]
    return None


def main() -> int:
    if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) == 2 else 1
    sent = load_preset(Path(sys.argv[1]))[2]
    found = enabled_unit(sent)
    if not found:
        print("no enabled unit in the sent preset", file=sys.stderr)
        return 1
    rk, idx, name, given = found
    with tempfile.TemporaryDirectory() as td:
        saved = Path(td) / "saved.SerumPreset"
        subprocess.run([sys.executable, str(Path(__file__).resolve().parent / "serum-state-to-preset.py"), sys.argv[2], str(saved)], check=True, capture_output=True)
        state = load_preset(saved)[2]
    slot = state[rk]["FX"][idx]
    stored = slot[name].get("plainParams", {}) if isinstance(slot.get(name), dict) else {}
    if not isinstance(stored, dict):
        stored = {}
    for p in sorted(given):
        if p == "kParamEnable":
            continue
        g = given[p]
        if p not in stored:
            print(f"{p} {g} default")
        else:
            print(f"{p} {g} kept")
    return 0


if __name__ == "__main__":
    sys.exit(main())
