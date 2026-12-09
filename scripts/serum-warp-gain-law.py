#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Input gain of a warp type per amount: the factor g(amount) that makes every amount's curve fall on the static curve of the reference amounts.

Usage: scripts/serum-warp-gain-law.py CSV [--engine ref|nat] [--base-amounts 0,1] [--base-gain 1,20] [--min-amp 0.01]
  CSV is the output of scripts/serum-warp-transfer-probe.py --csv. The static curve F is the table of the points of the base amounts
  (u = x * base gain, output) sorted by u. For every other amount the gain g is searched (golden section on 0.2 .. 60) that minimises the rms
  difference between its outputs and F (x g) over the points with |x g| below the plateau; prints `amount  g  rms`. Exit 0.
"""
import argparse
import csv
from pathlib import Path

import numpy as np


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv", type=Path)
    ap.add_argument("--engine", default="ref")
    ap.add_argument("--base-amounts", default="0,1")
    ap.add_argument("--base-gain", default="1,20")
    ap.add_argument("--min-amp", type=float, default=0.01)
    a = ap.parse_args()
    bases = [float(v) for v in a.base_amounts.split(",")]
    gains = [float(v) for v in a.base_gain.split(",")]
    rows = []
    with open(a.csv) as f:
        for r in csv.DictReader(f):
            if r["engine"] == a.engine and float(r["amount"]) >= 0 and float(r["amp"]) >= a.min_amp:
                rows.append((float(r["amp"]), float(r["amount"]), float(r["input"]), float(r["output"])))
    arr = np.array(rows)
    pu, py = [], []
    for b, g in zip(bases, gains):
        m = arr[:, 1] == b
        pu.extend(arr[m, 2] * g)
        py.extend(arr[m, 3])
    order = np.argsort(pu)
    pu, py = np.array(pu)[order], np.array(py)[order]

    def table(u):
        return np.interp(u, pu, py)

    for am in sorted(set(arr[:, 1])):
        m = arr[:, 1] == am
        x, y = arr[m, 2], arr[m, 3]
        lo, hi = 0.2, 60.0

        def cost(g):
            u = x * g
            k = np.abs(u) < pu.max() * 0.98
            return float(np.sqrt(np.mean((y[k] - table(u[k])) ** 2))) if k.sum() > 20 else 1e9

        phi = (np.sqrt(5) - 1) / 2
        c1, c2 = hi - phi * (hi - lo), lo + phi * (hi - lo)
        for _ in range(60):
            if cost(c1) < cost(c2):
                hi, c2 = c2, c1
                c1 = hi - phi * (hi - lo)
            else:
                lo, c1 = c1, c2
                c2 = lo + phi * (hi - lo)
        g = 0.5 * (lo + hi)
        print(f"{am:8.3f} {g:9.4f} {cost(g):9.5f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
