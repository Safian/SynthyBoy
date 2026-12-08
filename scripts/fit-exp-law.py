#!/usr/bin/env python3
# SynthyBoy - fit y = A * exp(B * x) + C to a table of points and print the parameters with the error of each point (optionally after rounding y).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/fit-exp-law.py --points "x:y x:y ..." [--fixed-c C] [--round]

Least squares on the relative error of y (the points span several decades). With --round the error table is printed for round(model) as well, for a quantity that is an
integer in the source (a delay in samples). Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--points", required=True)
    ap.add_argument("--fixed-c", type=float, default=None, help="hold C at this value (default: fitted)")
    ap.add_argument("--round", action="store_true")
    args = ap.parse_args()
    pts = [p.split(":") for p in args.points.split()]
    x = np.array([float(p[0]) for p in pts])
    y = np.array([float(p[1]) for p in pts])

    def model(p):
        c = args.fixed_c if args.fixed_c is not None else p[2]
        return p[0] * np.exp(p[1] * x) + c

    def resid(p):
        return (model(p) - y) / np.maximum(np.abs(y), 1.0)

    p0 = [y[0] * np.exp(8.0 * x[0]), -8.0] + ([0.0] if args.fixed_c is None else [])
    r = least_squares(resid, p0, x_scale=[abs(p0[0]), 1.0] + ([1.0] if args.fixed_c is None else []))
    c = args.fixed_c if args.fixed_c is not None else r.x[2]
    print(f"A={r.x[0]:.6f} B={r.x[1]:.6f} C={c:.6f}")
    m = model(r.x)
    for xi, yi, mi in zip(x, y, m):
        extra = f"  rounded {np.round(mi):.0f} err {np.round(mi) - yi:+.0f}" if args.round else ""
        print(f"x={xi:.4f} y={yi:.3f} model={mi:.3f} err={mi - yi:+.3f}{extra}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
