#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List the oscillators of source presets whose Pitch Mode is not Semitones, with every pitch related plain parameter they hold.

Usage: scripts/serum-osc-pitchmodes.py ROOT [--mode Ratio|Harmonics|Step] [--key kParamHzOffset] [--limit N]
  ROOT is a folder of .SerumPreset files (searched recursively) or one file. One line per matching oscillator: `preset | OscN | mode | pitch keys`.
  --key keeps only oscillators that hold that plain parameter. A summary line counts presets scanned and oscillators listed. Exit 0.
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import load_preset  # noqa: E402

PITCH_KEYS = ("kParamPitchRatio", "kParamPitchSource", "kParamHzOffset", "kParamPitchRatioModMode", "kParamPitch", "kParamOctave", "kParamFine", "kParamCoarsePit")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("root", type=Path)
    ap.add_argument("--mode", default="")
    ap.add_argument("--key", default="")
    ap.add_argument("--limit", type=int, default=0)
    a = ap.parse_args()
    files = [a.root] if a.root.is_file() else sorted(a.root.rglob("*.SerumPreset"))
    scanned = listed = 0
    for path in files:
        try:
            _, _, d = load_preset(path)
        except Exception:
            continue
        scanned += 1
        for i in range(3):
            pp = (d.get(f"Oscillator{i}") or {}).get("plainParams")
            if not isinstance(pp, dict):
                continue
            mode = pp.get("kParamPitchMode", "Semitones")
            if mode == "Semitones" or (a.mode and mode != a.mode) or (a.key and a.key not in pp):
                continue
            listed += 1
            print(f"{path.name} | Osc{i} | {mode} | " + " ".join(f"{k[6:]}={pp[k]}" for k in PITCH_KEYS if k in pp))
            if a.limit and listed >= a.limit:
                print(f"scanned {scanned} presets, listed {listed}")
                return 0
    print(f"scanned {scanned} presets, listed {listed}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
