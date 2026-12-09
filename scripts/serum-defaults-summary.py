#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Short form of the output of `scripts/serum-fx-default-scan.sh OUTDIR names UNIT`: one line per parameter with the grid values the instrument dropped.

Usage: scripts/serum-defaults-summary.py FILE
  FILE holds `== UNIT` headings and lines of `kParamX=V` words. A parameter dropped at one value prints `kParamX V`; at several values (the grid values beyond the range of the parameter
  clamp to its end, so a default at an end of the range is dropped for every value past it) it prints `kParamX lo..hi (a default at the end of the range, or a clamp)`.
  Exit 0.
"""
import sys
from collections import defaultdict


def main() -> int:
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0
    unit = ""
    vals = defaultdict(list)

    def flush():
        if unit:
            parts = []
            for p, v in vals.items():
                v = sorted(set(v), key=float)
                parts.append(f"{p} {v[0]}" if len(v) == 1 else f"{p} {v[0]}..{v[-1]}[{len(v)}]")
            print(f"{unit}: " + "; ".join(parts))
    for line in open(sys.argv[1]).read().splitlines():
        if line.startswith("== "):
            flush()
            unit, vals = line[3:], defaultdict(list)
            continue
        for w in line.split():
            if "=" in w:
                p, v = w.split("=", 1)
                vals[p].append(v)
    flush()
    return 0


if __name__ == "__main__":
    sys.exit(main())
