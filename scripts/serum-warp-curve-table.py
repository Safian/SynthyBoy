#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Merge the folded curves of scripts/serum-warp-transfer-probe.py (--csv) into one static transfer table over the warp input u = x (1 + slope amount).

Usage: scripts/serum-warp-curve-table.py CSV... [--engine ref|nat] [--slope 19] [--umin -8] [--umax 8] [--step 0.1] [--min-amp 0] [--out FILE]
  Every row (engine, amp, amount, input x, output) of the CSV with amount >= 0 gives one point (u = x (1 + slope amount), output). The points are averaged in
  bins of --step; the spread within a bin shows whether one static curve explains every amplitude and amount (a spread near zero means yes). Prints
  `u  mean  spread  count`. --out writes the table as `u,mean` lines. Exit 0.
"""
import argparse
import csv
from pathlib import Path

import numpy as np


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv", type=Path, nargs="+")
    ap.add_argument("--engine", default="ref")
    ap.add_argument("--slope", type=float, default=19.0)
    ap.add_argument("--umin", type=float, default=-8.0)
    ap.add_argument("--umax", type=float, default=8.0)
    ap.add_argument("--step", type=float, default=0.1)
    ap.add_argument("--min-amp", type=float, default=0.0)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--grid-step", type=float, default=0.0, help="resample the binned table onto a uniform grid of this step over +-grid-max")
    ap.add_argument("--grid-max", type=float, default=2.6)
    ap.add_argument("--inc", type=Path, help="write the grid values as a C++ float initialiser list (needs --grid-step)")
    a = ap.parse_args()
    us, ys = [], []
    for path in a.csv:
        with open(path) as f:
            for r in csv.DictReader(f):
                if r["engine"] != a.engine or float(r["amount"]) < 0 or float(r["amp"]) < a.min_amp:
                    continue
                us.append(float(r["input"]) * (1.0 + a.slope * float(r["amount"])))
                ys.append(float(r["output"]))
    u, y = np.array(us), np.array(ys)
    edges = np.arange(a.umin, a.umax + a.step, a.step)
    lines = []
    for lo in edges[:-1]:
        m = (u >= lo) & (u < lo + a.step)
        if m.sum() >= 2:
            lines.append((u[m].mean(), y[m].mean(), y[m].std(), int(m.sum())))
    for l in lines:
        print(f"{l[0]:8.3f} {l[1]:9.4f} {l[2]:8.4f} {l[3]:5d}")
    if a.grid_step > 0:
        grid = np.arange(-a.grid_max, a.grid_max + 0.5 * a.grid_step, a.grid_step)
        gu = np.array([l[0] for l in lines])
        gy = np.array([l[1] for l in lines])
        vals = np.interp(grid, gu, gy)
        vals[np.argmin(np.abs(grid))] = 0.0
        print(f"grid {len(grid)} points from {grid[0]:.3f} to {grid[-1]:.3f}")
        if a.inc:
            body = ", ".join(f"{v:.5f}f" for v in vals)
            a.inc.write_text(body + "\n")
    if a.out:
        a.out.write_text("".join(f"{l[0]:.5f},{l[1]:.6f}\n" for l in lines))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
