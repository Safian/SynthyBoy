#!/usr/bin/env python3
# SynthyBoy - from the tail table of a Size x Delay grid, the loop law kappa(ratio) that the imported Hall needs so that its measured fall time equals the source's.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-hall-kappa-fit.py TABLE.txt [--ts-coef 0.206] [--ts-exp 5] [--loop-coef 0.08568] [--kappa-offset 2] [--damp 1.0]

TABLE.txt is the output of scripts/serum-tail-table.py (columns name src10 src20 src30 ... our30, names `s<Size>_d<Delay>`), written with the Hall that is
built into the current tree. For every row with both 30 dB times, the imported law is evaluated again (t30 formula, ratio = t30 / tLoop, kappa = offset + 1 / (ratio - 2),
gain g = exp(-kappa tLoop / t30)) and the kappa that this gain really gives in the network is computed: kappa_net = -ln(g) * our30 / tLoop at ratio_net = our30 / tLoop.
Printed: the rows, and a fit kappa = a + b / (ratio - c) over the (ratio_net, kappa_net) points, then the gain the source's own fall time needs: kappa(src30 / tLoop).
Exit 0 / 1."""
import argparse
import math
import re
import sys

import numpy as np
from scipy.optimize import least_squares

TD_KNOTS = [(0, 0.05), (15, 0.56), (30, 1.03), (45, 1.67), (60, 2.5), (75, 3.8), (90, 5.4), (100, 6.4)]


def td_of(delay):
    xs = [k[0] for k in TD_KNOTS]
    ys = [math.log(k[1]) for k in TD_KNOTS]
    return math.exp(float(np.interp(delay, xs, ys)))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("table")
    ap.add_argument("--ts-coef", type=float, default=0.206)
    ap.add_argument("--ts-exp", type=float, default=5.0)
    ap.add_argument("--loop-coef", type=float, default=0.08568)
    ap.add_argument("--kappa-offset", type=float, default=2.0)
    args = ap.parse_args()
    rows = []
    for line in open(args.table):
        parts = line.split()
        m = re.match(r"s(\d+)_d(\d+)$", parts[0]) if parts else None
        if not m or len(parts) < 12:
            continue
        try:
            src30, our30 = float(parts[3]), float(parts[8])
        except ValueError:
            continue
        size, delay = int(m.group(1)) / 100.0, int(m.group(2))
        mul = 2.0 ** (args.ts_exp * size)
        ts = args.ts_coef * mul
        td = td_of(delay)
        t30 = math.sqrt(ts * ts + td * td)
        t_loop = args.loop_coef * mul
        ratio = max(t30 / t_loop, 2.25)
        kappa = args.kappa_offset + 1.0 / (ratio - 2.0)
        g = math.exp(-kappa * t_loop / t30)
        rows.append((parts[0], src30, our30, t30, t_loop, g, our30 / t_loop, -math.log(g) * our30 / t_loop))
    print("name      src30 our30 formula  ratio_net kappa_net")
    for r in rows:
        print(f"{r[0]:9s} {r[1]:5.2f} {r[2]:5.2f} {r[3]:6.2f}  {r[6]:8.2f} {r[7]:8.3f}")
    x = np.array([r[6] for r in rows])
    y = np.array([r[7] for r in rows])

    def resid(p):
        return (p[0] + p[1] / np.maximum(x - p[2], 0.05)) - y

    best = least_squares(resid, [2.0, 1.0, 2.0], bounds=([0.0, 0.0, 0.0], [10.0, 20.0, 5.0]))
    print(f"fit kappa = {best.x[0]:.4f} + {best.x[1]:.4f} / (ratio - {best.x[2]:.4f}); rms {np.sqrt(np.mean(best.fun ** 2)):.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
