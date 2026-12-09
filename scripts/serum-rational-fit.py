#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a real rational transfer function B(z^-1) / A(z^-1) to a measured complex gain table (`f Hz  gain dB  phase deg`) and print its poles.

Usage: scripts/serum-rational-fit.py TABLE.txt --rate HZ --nb N --na M [--fmax HZ] [--iters N] [--poles]
  z is the unit delay of the sample rate --rate (a table measured at 48 kHz that belongs to a system running at 96 kHz: --rate 96000). Sanathanan-Koerner iterations
  of the weighted linearised least squares over the rows up to --fmax; prints the relative rms residual of the fit and, with --poles, the poles as radius and
  frequency in Hz. Exit 0.
"""
import argparse

import numpy as np


def read(path):
    d = {}
    for l in open(path):
        p = l.split()
        if len(p) >= 3:
            d.setdefault(round(float(p[0]), 1), []).append(10 ** (float(p[1]) / 20) * np.exp(1j * np.radians(float(p[2]))))
    f = np.array(sorted(d))
    return f, np.array([np.mean(d[x]) for x in f])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("table")
    ap.add_argument("--rate", type=float, required=True)
    ap.add_argument("--nb", type=int, required=True)
    ap.add_argument("--na", type=int, required=True)
    ap.add_argument("--fmax", type=float, default=21500.0)
    ap.add_argument("--iters", type=int, default=30)
    ap.add_argument("--poles", action="store_true")
    ap.add_argument("--coeffs", action="store_true")
    a = ap.parse_args()
    f, h = read(a.table)
    sel = f <= a.fmax
    f, h = f[sel], h[sel]
    zi = np.exp(-1j * 2 * np.pi * f / a.rate)
    Vb = np.stack([zi ** k for k in range(a.nb + 1)], axis=1)
    Va = np.stack([zi ** k for k in range(1, a.na + 1)], axis=1)
    w = np.ones(len(f)) / np.maximum(np.abs(h), 1e-3)
    den = np.ones(len(f), dtype=complex)
    for _ in range(a.iters):
        # B - H (A - 1) = H, weighted by w / |A_prev|
        wt = w / np.abs(den)
        M = np.concatenate([Vb, -h[:, None] * Va], axis=1) * wt[:, None]
        rhs = h * wt
        Mr = np.concatenate([M.real, M.imag])
        rr = np.concatenate([rhs.real, rhs.imag])
        sol, *_ = np.linalg.lstsq(Mr, rr, rcond=None)
        b = sol[: a.nb + 1]
        aa = np.concatenate([[1.0], sol[a.nb + 1:]])
        den = 1 + Va @ aa[1:]
    fit = (Vb @ b) / den
    res = np.sqrt(np.mean(np.abs((fit - h) * w) ** 2))
    print(f"nb {a.nb} na {a.na}  relative rms residual {res:.4f}  ({np.sqrt(np.mean((20 * np.log10(np.abs(fit) / np.abs(h))) ** 2)):.2f} dB)")
    if a.coeffs:
        print("  b " + " ".join(f"{x:+.5f}" for x in b))
        print("  a " + " ".join(f"{x:+.5f}" for x in aa))
    if a.poles:
        for p in np.roots(aa):
            print(f"  pole radius {abs(p):.4f}  angle {np.degrees(np.angle(p)):+8.2f} deg  = {np.angle(p) / (2 * np.pi) * a.rate:9.1f} Hz")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
