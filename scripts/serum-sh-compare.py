#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compare measured sample and hold LFO streams of several LFO positions: shared values at a shift, and the integer rows.

Usage: scripts/serum-sh-compare.py STEPS.txt... [--scale 1024] [--tol 1] [--max-shift 600] [--rows N] [--column 0]
  Every file is the output of scripts/serum-sh-steps.py --out (first column: reference value). The stream of a file is n = round (scale * value + 512).
  For every ordered pair of files and every shift s in -max-shift .. max-shift the number of equal values (within --tol) of a[i] and b[i + s] is counted; a pair is
  reported when the best count is above chance (more than 5 and four times the expectation of 2 tol + 1 over 1024 of the overlap). With --rows N the first N integer
  values of every file are printed, one line per file. Exit 0.
"""
import argparse
import sys
from pathlib import Path

import numpy as np


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+", type=Path)
    ap.add_argument("--scale", type=float, default=1024.0)
    ap.add_argument("--tol", type=int, default=1)
    ap.add_argument("--max-shift", type=int, default=600)
    ap.add_argument("--rows", type=int, default=0)
    ap.add_argument("--column", type=int, default=0)
    a = ap.parse_args()
    streams = {}
    for f in a.files:
        v = np.array([float(l.split()[a.column]) for l in f.read_text().splitlines() if l.strip()])
        streams[f.stem] = np.rint(a.scale * v + 512.0).astype(int)
    for name, s in streams.items():
        if a.rows:
            print(f"{name}: " + " ".join(str(x) for x in s[: a.rows]))
    names = list(streams)
    hits = 0
    for i, na in enumerate(names):
        for nb in names[i + 1:]:
            x, y = streams[na], streams[nb]
            best = (0, 0, 0)
            for sh in range(-a.max_shift, a.max_shift + 1):
                lo, hi = max(0, -sh), min(len(x), len(y) - sh)
                if hi - lo < 20:
                    continue
                m = int(np.sum(np.abs(x[lo:hi] - y[lo + sh:hi + sh]) <= a.tol))
                if m > best[0]:
                    best = (m, sh, hi - lo)
            expect = best[2] * (2 * a.tol + 1) / 1024.0
            flag = best[0] > 5 and best[0] > 4 * expect
            hits += flag
            print(f"{na} vs {nb}: best {best[0]} equal of {best[2]} at shift {best[1]:+d} (chance {expect:.1f}){'  <-- shared' if flag else ''}")
    print(f"{hits} pair(s) above chance")
    return 0


if __name__ == "__main__":
    sys.exit(main())
