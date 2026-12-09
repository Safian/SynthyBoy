#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Pairs of a continuous modulation value and the whole step a reference quantiser made of it.

Usage: scripts/serum-quantiser-table.py --depth D (--stream N.txt REF.txt)... [--bins 0.05]
  N.txt holds one integer n (0 .. 1023) per line, REF.txt the measured steps of the same sequence (column 1, scripts/serum-sh-steps.py --out).
  The continuous value is x = D * (n / 1024 - 0.5); the table lists, per bin of x, the measured steps (min, max and count), so the thresholds of a quantiser show.
  Exit 0.
"""
import argparse
import collections
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--depth", type=float, required=True)
    ap.add_argument("--stream", nargs=2, action="append", metavar=("N", "REF"), required=True)
    ap.add_argument("--bins", type=float, default=0.05)
    a = ap.parse_args()
    bins = collections.defaultdict(list)
    for n_path, ref_path in a.stream:
        ns = [int(v) for v in Path(n_path).read_text().split()]
        refs = [float(l.split()[0]) for l in Path(ref_path).read_text().splitlines() if l.strip()]
        for n, r in zip(ns, refs):
            x = a.depth * (n / 1024.0 - 0.5)
            bins[int(x // a.bins)].append(round(r))
    for k in sorted(bins):
        v = bins[k]
        print(f"x {k * a.bins:+.2f} .. {(k + 1) * a.bins:+.2f}  steps {min(v):+d} .. {max(v):+d}  n={len(v)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
