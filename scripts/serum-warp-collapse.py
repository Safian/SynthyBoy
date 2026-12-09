#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Does the static transfer of a warp collapse onto one curve of a scaled input? Reads the csv of scripts/serum-warp-transfer-probe.py.

Usage: scripts/serum-warp-collapse.py TRANSFER.csv --gain "1+3*a**3" [--amp 1] [--engine ref] [--grid 0.25] [--table-step 0.02 --table-out FILE]
  Every row of the amplitude --amp with an amount a >= 0 gives the point (u, y) with u = |input| gain(a) and y = |output| (odd symmetry; the points within 0.04 of the input 0 and
  of the ramp reset at +-1 are dropped). Per amount the points are sorted by u and interpolated; at every --grid step of u the line prints the value of each amount that covers it and
  the spread (max - min) across the amounts: a small spread everywhere means one curve F(u). With --table-out the mean curve over the amounts (at --table-step steps of u, up to the largest
  u of the data) is written as round(F * 32767) integers (F = u where no point covers u, the small-signal gain being 1), 8 per line (the body of an include file). Exit 0 / 1.
"""
import argparse
import csv
import math
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv", type=Path)
    ap.add_argument("--gain", required=True, help="python expression of the amount a, the input gain")
    ap.add_argument("--amp", type=float, default=1.0)
    ap.add_argument("--engine", default="ref")
    ap.add_argument("--grid", type=float, default=0.25)
    ap.add_argument("--table-step", type=float, default=0.02)
    ap.add_argument("--table-out", type=Path)
    a = ap.parse_args()
    per = defaultdict(list)
    for r in csv.DictReader(a.csv.open()):
        x = abs(float(r["input"]))
        if r["engine"] != a.engine or abs(float(r["amp"]) - a.amp) > 1e-9 or float(r["amount"]) < 0 or x < 0.04 or x > 0.96:
            continue
        amount = float(r["amount"])
        per[amount].append((x * eval(a.gain, {"a": amount, "math": math}), abs(float(r["output"]))))  # noqa: S307
    if not per:
        print("no rows", file=sys.stderr)
        return 1
    curves = {}
    for amount, pts in per.items():
        pts.sort()
        curves[amount] = (np.array([p[0] for p in pts]), np.array([p[1] for p in pts]))
    top = max(c[0][-1] for c in curves.values())
    amounts = sorted(curves)
    print("u      " + " ".join(f"a={am:<5g}" for am in amounts) + "  spread")
    for u in np.arange(a.grid, top, a.grid):
        vals = [float(np.interp(u, *curves[am])) if curves[am][0][0] <= u <= curves[am][0][-1] else None for am in amounts]
        have = [v for v in vals if v is not None]
        if len(have) >= 2:
            print(f"{u:5.2f}  " + " ".join(f"{v:7.4f}" if v is not None else "      -" for v in vals) + f"  {max(have) - min(have):.4f}")
    if a.table_out:
        cells = []
        for u in np.arange(0.0, top + 1e-9, a.table_step):
            have = [float(np.interp(u, *curves[am])) for am in amounts if curves[am][0][0] - a.table_step <= u <= curves[am][0][-1] + a.table_step]
            cells.append(round((sum(have) / len(have) if have else u) * 32767))
        a.table_out.write_text("".join(", ".join(str(c) for c in cells[k:k + 8]) + ",\n" for k in range(0, len(cells), 8)))
        print(f"table: {len(cells)} cells, step {a.table_step}, top u {top:.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
