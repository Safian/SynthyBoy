#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Assembles consecutive shared-stream values from first-note lane captures of contexts that differ by routed LFOs.

Usage: scripts/serum-stream-assemble.py --unison U --note N --step S FILE_K0.json FILE_K1.json ...
  FILE_Kk is a `--json` output of scripts/serum-lane-draws.py (unison U, --routed-lfos k, --separate-lanes). Each routed LFO shifts the stream cursor of the note
  by S values (S = 2 at note 0, S = 2 + N at note N), so the lane of rank r of context k is the stream value at position S * k + r. Prints one line per position:
  `position value (hits)` with the mean of all lanes that fall on it (the spread of the values is shown as +-). Exit 0.
"""
import argparse
import json
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import importlib.util

_spec = importlib.util.spec_from_file_location("serum_draw_shift", Path(__file__).resolve().parent / "serum-draw-shift.py")
_shift = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_shift)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--unison", type=int, required=True)
    ap.add_argument("--note", type=int, default=0)
    ap.add_argument("--step", type=int, default=2)
    a = ap.parse_args()
    pos = defaultdict(list)
    for k, f in enumerate(a.files):
        row = json.load(open(f))[a.note]
        for r, vs in _shift.ranks(row, a.unison).items():
            if r == 0:
                continue  # rank 0 is the voice-level draw, not a stream lane
            pos[a.step * k + r].extend(vs)
    for p in sorted(pos):
        vs = pos[p]
        print(f"{p} {sum(vs) // len(vs)} ({len(vs)}) +-{max(vs) - min(vs)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
