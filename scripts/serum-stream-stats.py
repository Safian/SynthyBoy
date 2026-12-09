#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Statistics of a measured stream of uniform values (one per line, first column): range, serial correlation, repeats, difference to another capture.

Usage: scripts/serum-stream-stats.py VALUES.txt [--other VALUES2.txt] [--tol 3e-4] [--column 0]
  Prints the count, minimum, maximum, mean, the correlation at lags 1 .. 8, the longest run of values that repeats later in the stream (within --tol), and, with --other,
  the number of the common leading values that differ by more than --tol. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("values", type=Path)
    ap.add_argument("--other", type=Path)
    ap.add_argument("--tol", type=float, default=3e-4)
    ap.add_argument("--column", type=int, default=0)
    ap.add_argument("--offset", type=float, default=0.5, help="added to every value to get a number in [0, 1) for the grid test")
    a = ap.parse_args()
    v = np.loadtxt(a.values)[:, a.column] if np.loadtxt(a.values).ndim > 1 else np.loadtxt(a.values)
    print(f"n {len(v)} min {v.min():.5f} max {v.max():.5f} mean {v.mean():.5f}")
    print("correlation lag 1..8:", " ".join(f"{np.corrcoef(v[:-k], v[k:])[0, 1]:+.3f}" for k in range(1, 9)))
    f = v + a.offset
    print("distance to a grid of 1 / q (mean of the fraction of a step, random 0.25): " + " ".join(f"q{q} {np.abs(f * q - np.round(f * q)).mean():.3f}" for q in (128, 256, 512, 1024, 2048, 4096, 8192, 16384)))
    best = (0, 0, 0)
    for lag in range(1, len(v)):
        same = np.abs(v[:-lag] - v[lag:]) <= a.tol
        run = 0
        for i, s in enumerate(same):
            run = run + 1 if s else 0
            if run > best[0]:
                best = (run, i - run + 1, lag)
    print(f"longest repeat: {best[0]} values at index {best[1]} repeated {best[2]} later")
    if a.other:
        o = np.loadtxt(a.other)
        o = o[:, a.column] if o.ndim > 1 else o
        n = min(len(v), len(o))
        bad = np.nonzero(np.abs(v[:n] - o[:n]) > a.tol)[0]
        print(f"other: {n} common values, {len(bad)} differ by more than {a.tol} (first at {bad[:5].tolist()})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
