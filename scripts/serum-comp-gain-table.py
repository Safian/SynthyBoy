#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Gain table of the static probe lines of scripts/serum-comp-static.sh.

Usage: scripts/serum-comp-gain-table.py STATIC.txt [STATIC.txt ...]
  One block per file: the input level (dB RMS, left channel) of every step, the gain of the source (output minus input) and the gain of ours when the line holds it, then the slope of the source gain
  against the input level between neighbouring steps (dB per dB, positive when the gain rises as the input falls). Exit 0 / 1.
"""
import re
import sys

LINE = re.compile(r"^(L\d+)\s.*?\|\s*\1-in L (-?[\d.]+).*?\|\1 L (-?[\d.]+)(?:.*?\|\1 L (-?[\d.]+))?")


def main() -> int:
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) >= 2 else 1
    for path in sys.argv[1:]:
        rows = []
        for line in open(path):
            m = LINE.match(line)
            if m:
                lin, src = float(m.group(2)), float(m.group(3))
                ours = float(m.group(4)) if m.group(4) else None
                rows.append((m.group(1), lin, src - lin, None if ours is None else ours - lin))
        print(path)
        prev = None
        for name, lin, gs, go in rows:
            slope = "" if prev is None else f"{(gs - prev[1]) / (prev[0] - lin):+.3f}"
            print(f"  {name:4s} in {lin:7.2f}  source {gs:+7.2f}  ours {'' if go is None else f'{go:+7.2f}'}  slope {slope}")
            prev = (lin, gs)
    return 0


if __name__ == "__main__":
    sys.exit(main())
