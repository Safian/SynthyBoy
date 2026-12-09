#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Two dimensional transfer table of a warp type (output over input magnitude and amount) from the folded curves of scripts/serum-warp-transfer-probe.py --csv.

Usage: scripts/serum-warp-grid-table.py CSV... [--engine ref|nat] [--cols 128] [--scale 16384] [--odd] [--inc FILE] [--check]
  One table row per amount found in the CSV files (sorted; the amounts must be evenly spaced 0 .. 1), one column per input magnitude |x| = (j / cols)^2, j = 0 .. cols
  (finer near zero, where a strong warp changes fastest). The points of every amplitude of the CSV files are pooled per amount; --odd folds the negative inputs onto the
  positive ones (output negated), otherwise the table holds the positive side only and the negative side is reported as the largest asymmetry. The grid values come from
  the local mean of the pooled points between the midpoints to the neighbouring grid inputs, empty cells are interpolated. --inc writes the int16 values (output x scale)
  of all rows as a C++ initialiser list (one line per row); --check prints the rms difference of the pooled points against the bilinear table per amount. Exit 0.
"""
import argparse
import csv
from collections import defaultdict
from pathlib import Path

import numpy as np


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv", type=Path, nargs="+")
    ap.add_argument("--engine", default="ref")
    ap.add_argument("--cols", type=int, default=128)
    ap.add_argument("--scale", type=float, default=16384.0)
    ap.add_argument("--odd", action="store_true")
    ap.add_argument("--inc", type=Path)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    pts = defaultdict(list)
    for path in a.csv:
        with open(path) as f:
            for r in csv.DictReader(f):
                am = float(r["amount"])
                if r["engine"] == a.engine and am >= 0:
                    pts[am].append((float(r["input"]), float(r["output"])))
    amounts = sorted(pts)
    grid = (np.arange(a.cols + 1) / a.cols) ** 2
    mid = np.concatenate([[0.0], 0.5 * (grid[1:] + grid[:-1]), [1.5]])
    rows, worst_asym = [], 0.0
    for am in amounts:
        x = np.array([p[0] for p in pts[am]])
        y = np.array([p[1] for p in pts[am]])
        if not a.odd:
            pos = x > 0
            neg = x < 0
            # asymmetry: compare the mean of the negative side with the negated positive side at the same magnitude
            for lo, hi in ((0.1, 0.3), (0.3, 0.6), (0.6, 1.01)):
                mp = pos & (np.abs(x) >= lo) & (np.abs(x) < hi)
                mn = neg & (np.abs(x) >= lo) & (np.abs(x) < hi)
                if mp.sum() > 3 and mn.sum() > 3:
                    worst_asym = max(worst_asym, abs(y[mp].mean() + y[mn].mean()))
        else:
            y = y * np.where(x < 0, -1.0, 1.0)
        m = (x > 0) | a.odd
        xm, ym = np.abs(x[m]), y[m]
        vals = np.full(a.cols + 1, np.nan)
        for j in range(a.cols + 1):
            k = (xm >= mid[j]) & (xm < mid[j + 1])
            if k.sum() >= 1:
                vals[j] = ym[k].mean()
        ok = ~np.isnan(vals)
        vals = np.interp(grid, grid[ok], vals[ok])
        vals[0] = 0.0
        rows.append(vals)
    table = np.array(rows)
    print(f"{len(amounts)} rows x {a.cols + 1} columns, amounts {amounts[0]:g} .. {amounts[-1]:g}; largest odd asymmetry of the pooled means {worst_asym:.4f}")
    if a.check:
        for i, am in enumerate(amounts):
            x = np.array([p[0] for p in pts[am]])
            y = np.array([p[1] for p in pts[am]])
            pred = np.sign(x) * np.interp(np.abs(x), grid, table[i])
            print(f"amount {am:8.5f}  rms {float(np.sqrt(np.mean((y - pred) ** 2))):.4f}  peak {float(np.max(np.abs(table[i]))):.4f}")
    if a.inc:
        lines = []
        for r in table:
            lines.append(", ".join(str(int(round(v * a.scale))) for v in r))
        a.inc.write_text(",\n".join(lines) + "\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
