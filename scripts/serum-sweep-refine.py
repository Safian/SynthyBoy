#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Refinement points and boundary table of a stepwise sweep (scripts/serum-unit-sweep.sh output).

Usage: scripts/serum-sweep-refine.py SWEEP.txt [SWEEP2.txt ...] [--per N] [--column K] [--table]
  Reads lines `value source_onset ours_onset` (column K of the result, 1 = source, default 1), merges the files, sorts by value and finds every place where the result changes
  (a step of the staircase). Default: prints the comma separated list of N (default 3) geometrically spaced values strictly inside each such bracket, to feed the next
  scripts/serum-unit-sweep.sh. With --table: prints each step as `result lo hi` (the largest value with the lower result and the smallest with the higher one, so the boundary lies between them).
  Results that are not numbers are skipped. Exit 0.
"""
import argparse
import math


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--per", type=int, default=3)
    ap.add_argument("--min-ratio", type=float, default=0.0, help="skip brackets whose hi/lo ratio is below this (already refined)")
    ap.add_argument("--column", type=int, default=1)
    ap.add_argument("--table", action="store_true")
    a = ap.parse_args()
    rows = {}
    for f in a.files:
        for line in open(f):
            w = line.split()
            if len(w) <= a.column:
                continue
            try:
                rows[float(w[0])] = float(w[a.column])
            except ValueError:
                pass
    xs = sorted(rows)
    pts, table = [], []
    for lo, hi in zip(xs, xs[1:]):
        if abs(rows[hi] - rows[lo]) > 0.0005 and hi > 0 and lo > 0 and hi / lo >= a.min_ratio:
            table.append(f"{rows[hi]:.4f} {lo:.6g} {hi:.6g}")
            pts += [f"{lo * (hi / lo) ** ((k + 1) / (a.per + 1)):.5g}" for k in range(a.per)]
    print("\n".join(table) if a.table else ",".join(pts))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
