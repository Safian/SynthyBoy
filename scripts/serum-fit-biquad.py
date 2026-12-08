#!/usr/bin/env python3
# SynthyBoy - fit one second order filter (highpass, lowpass or low shelf) to a measured magnitude table "hz:dB hz:dB ..." (the `bands` output of serum-ir-extract.py).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-fit-biquad.py --kind highpass|lowpass --points "50:-20.1 63:-15 ..." [--sr 48000] [--gain-db G] [--free-gain]

Fits the corner frequency and Q (and, with --free-gain, a passband gain) of a standard RBJ biquad to the measured dB points by least squares on the dB error
and prints the parameters with the rms and the worst error. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares
from scipy.signal import freqz


def rbj(kind, f0, q, sr):
    w0 = 2.0 * np.pi * f0 / sr
    alpha = np.sin(w0) / (2.0 * q)
    cw = np.cos(w0)
    if kind == "highpass":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
    else:
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
    a = [1 + alpha, -2 * cw, 1 - alpha]
    return np.array(b) / a[0], np.array(a) / a[0]


def response_db(kind, f0, q, sr, hz):
    b, a = rbj(kind, f0, q, sr)
    _, h = freqz(b, a, worN=2.0 * np.pi * np.asarray(hz) / sr)
    return 20.0 * np.log10(np.maximum(np.abs(h), 1e-9))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--kind", choices=["highpass", "lowpass"], required=True)
    ap.add_argument("--points", required=True, help='"hz:dB hz:dB ..."')
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--gain-db", type=float, default=0.0, help="fixed passband gain in dB")
    ap.add_argument("--free-gain", action="store_true", help="fit the passband gain as well")
    args = ap.parse_args()
    pts = [p.split(":") for p in args.points.split()]
    hz = np.array([float(p[0]) for p in pts])
    db = np.array([float(p[1]) for p in pts])

    def resid(x):
        gain = x[2] if args.free_gain else args.gain_db
        return response_db(args.kind, x[0], x[1], args.sr, hz) + gain - db

    best = None
    for f0 in (60.0, 120.0, 200.0, 400.0, 1000.0, 4000.0):
        for q in (0.4, 0.7, 1.0, 2.0):
            x0 = [f0, q, 0.0] if args.free_gain else [f0, q]
            lo = [5.0, 0.1] + ([-6.0] if args.free_gain else [])
            hi = [0.45 * args.sr, 10.0] + ([6.0] if args.free_gain else [])
            r = least_squares(resid, x0, bounds=(lo, hi))
            if best is None or r.cost < best.cost:
                best = r
    err = resid(best.x)
    gain = best.x[2] if args.free_gain else args.gain_db
    print(f"{args.kind} f0={best.x[0]:.2f} Hz Q={best.x[1]:.4f} gain={gain:+.3f} dB  rms={np.sqrt(np.mean(err ** 2)):.3f} dB  worst={np.max(np.abs(err)):.3f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
