#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Memoryless transfer curve y = f(x) from the harmonics of a rising sine (the CSV of scripts/serum-sine-harmonics.py).

Usage: scripts/serum-transfer-fit.py CSV [--knots 41] [--xmax 0] [--odd] [--min-amp 0.003] [--smooth 1e-4] [--out FILE] [--print N] [--eval X,X,...]
  The input is x = A cos(theta); the output harmonics are c_k = (2 / pi) int_0^pi f(A cos theta) cos(k theta) d theta. f is a piecewise linear function on --knots equal steps of x
  in [-xmax, xmax] (xmax: the largest A of the file; --odd: f(-x) = -f(x), knots on [0, xmax]); the least squares solution over every window and every harmonic of the CSV, with a
  second difference penalty --smooth. Prints the residual (rms over |c_k| of the data) and f at N evenly spaced knots, or writes `x,f` rows with --out; --eval prints f at the given x
  (interpolated). The fit also reports the small signal gain f'(0) and the plateau f(xmax). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np


def load(path, min_amp):
    d = np.genfromtxt(path, delimiter=",", names=True)
    t, A, k, re = d["t"], d["A"], d["k"].astype(int), d["re"]
    keep = A >= min_amp
    return A[keep], k[keep], re[keep]


def design(A, k, knots, odd, ntheta=256):
    """Matrix M with c_k(A) = M w, w = f at the knots (hat functions)."""
    theta = (np.arange(ntheta) + 0.5) * np.pi / ntheta
    m = np.zeros((len(A), len(knots)))
    for i, (a, kk) in enumerate(zip(A, k)):
        x = a * np.cos(theta)
        wgt = np.cos(kk * theta) * (2.0 / ntheta)
        if odd:
            sgn = np.sign(x)
            xa = np.abs(x)
        else:
            sgn = np.ones_like(x)
            xa = x
        idx = np.clip(np.searchsorted(knots, xa) - 1, 0, len(knots) - 2)
        f = (xa - knots[idx]) / (knots[idx + 1] - knots[idx])
        np.add.at(m[i], idx, sgn * wgt * (1 - f))
        np.add.at(m[i], idx + 1, sgn * wgt * f)
    return m


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--knots", type=int, default=41)
    ap.add_argument("--xmax", type=float, default=0.0)
    ap.add_argument("--odd", action="store_true")
    ap.add_argument("--min-amp", type=float, default=0.003)
    ap.add_argument("--smooth", type=float, default=1e-4)
    ap.add_argument("--out", default="")
    ap.add_argument("--print", dest="npr", type=int, default=11)
    ap.add_argument("--eval", default="")
    ap.add_argument("--waves", default="", help="x,x,...: per level A >= x the output at x rebuilt from that level's own harmonics (y = sum c_k cos(k acos(x / A))): the levels agree when the stage is memoryless")
    ap.add_argument("--kmax", type=int, default=99, help="fit with the harmonics up to this one only (the others are predicted: --report shows them)")
    ap.add_argument("--report", type=int, default=0, help="print data / model of the harmonics 1, 3, 5 at N evenly spaced windows")
    a = ap.parse_args()
    try:
        A, k, re = load(a.csv, a.min_amp)
    except Exception as e:  # noqa: BLE001
        print(f"cannot read {a.csv}: {e}", file=sys.stderr)
        return 1
    xmax = a.xmax if a.xmax > 0 else float(A.max())
    if a.waves:
        for x in (float(v) for v in a.waves.split(",")):
            vals = []
            for ia in np.unique(A):
                if ia > x:
                    sel = A == ia
                    th = np.arccos(x / ia)
                    vals.append(f"{ia:.3f}:{float(np.sum(re[sel] * np.cos(k[sel] * th))):+.4f}")
            print(f"x={x:g}  " + " ".join(vals))
        return 0
    knots = np.linspace(0.0 if a.odd else -xmax, xmax, a.knots)
    m = design(A, k, knots, a.odd)
    n = len(knots)
    d2 = np.zeros((n - 2, n))
    for i in range(n - 2):
        d2[i, i:i + 3] = (1, -2, 1)
    use = k <= a.kmax
    w, *_ = np.linalg.lstsq(np.vstack([m[use], np.sqrt(a.smooth) * d2 * len(A) ** 0.5]), np.concatenate([re[use], np.zeros(n - 2)]), rcond=None)
    res = re - m @ w
    rel = float(np.sqrt(np.mean(res ** 2)) / np.sqrt(np.mean(re ** 2)))
    slope = (w[1] - w[0]) / (knots[1] - knots[0]) if a.odd else float((w[n // 2 + 1] - w[n // 2 - 1]) / (knots[n // 2 + 1] - knots[n // 2 - 1]))
    print(f"{a.csv.split('/')[-1]}: windows={len(set(A))} residual rms/data rms={rel:.4f} slope at 0={slope:.4f} f(xmax={xmax:.3f})={w[-1]:+.4f}")
    if a.report:
        fit = m @ w
        for ia in np.unique(A)[:: max(1, len(np.unique(A)) // a.report)]:
            print(f"A={ia:.3f} " + " ".join(f"k{kk}: {re[(A == ia) & (k == kk)][0]:+.4f}/{fit[(A == ia) & (k == kk)][0]:+.4f}" for kk in (1, 2, 3, 5, 7)))
    if a.out:
        with open(a.out, "w") as fh:
            fh.write("x,f\n" + "\n".join(f"{x:.6f},{v:.6f}" for x, v in zip(knots, w)) + "\n")
    if a.eval:
        xs = [float(v) for v in a.eval.split(",")]
        print(" ".join(f"f({x:g})={float(np.interp(abs(x), knots, w) * (np.sign(x) if a.odd else 1)) if a.odd else float(np.interp(x, knots, w)):+.4f}" for x in xs))
    elif a.npr:
        sel = np.linspace(0, n - 1, a.npr).astype(int)
        print(" ".join(f"{knots[i]:.3f}:{w[i]:+.4f}" for i in sel))
    return 0


if __name__ == "__main__":
    sys.exit(main())
