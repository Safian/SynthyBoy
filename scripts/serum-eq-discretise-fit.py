#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit an imported equaliser gain table with an analog resonator sampled by a named method at the section rate.

Usage: scripts/serum-eq-discretise-fit.py TABLE --type HP|LP|BP --method zoh|foh|bilinear|impulse [--sr 96000] [--gain-db 19.0849] [--tau 0.231] [--loss 0.86]
                                          [--fix-q Q] [--fix-fc HZ] [--bp-peak q|1]
  TABLE has the lines `f Hz  gain dB  phase deg` (serum-harmonic-gain.py output). The model is H = 1 + (A - 1) D S with D = exp (-j w tau) (1 - loss (w / pi)^2) and S the
  analog resonator HP s^2 / (s^2 + s w0 / Q + w0^2), LP w0^2 / (...) or BP (s w0 / Q, or s w0 with --bp-peak 1, over the same denominator) at (fc, Q), converted with
  scipy.signal.cont2discrete (zoh, foh, bilinear without prewarping, impulse) at --sr. Free: fc and Q (unless fixed). Prints fc, Q, rms and worst gain error in dB and
  the phase rms in degrees. Exit 0.
"""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares
from scipy.signal import cont2discrete, freqz


def read_table(path):
    rows = [l.split() for l in open(path) if len(l.split()) >= 3]
    return (np.array([float(r[0]) for r in rows]), np.array([float(r[1]) for r in rows]), np.array([float(r[2]) for r in rows]))


def analog(kind, fc, q, bp_peak):
    w0 = 2.0 * np.pi * fc
    den = [1.0, w0 / q, w0 * w0]
    if kind == "HP":
        return [1.0, 0.0, 0.0], den
    if kind == "LP":
        return [w0 * w0], den
    return ([w0 / q if bp_peak == "q" else w0, 0.0], den)


def sampled(kind, fc, q, method, sr, bp_peak):
    num, den = analog(kind, fc, q, bp_peak)
    nd, dd, _ = cont2discrete((num, den), 1.0 / sr, method=method)
    return np.atleast_1d(nd).ravel(), dd


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("table")
    ap.add_argument("--type", choices=["HP", "LP", "BP"], required=True)
    ap.add_argument("--method", required=True)
    ap.add_argument("--sr", type=float, default=96000.0)
    ap.add_argument("--gain-db", type=float, default=19.0849)
    ap.add_argument("--tau", type=float, default=0.231)
    ap.add_argument("--loss", type=float, default=0.86)
    ap.add_argument("--fix-q", type=float)
    ap.add_argument("--fix-fc", type=float)
    ap.add_argument("--bp-peak", default="q")
    a = ap.parse_args()
    hz, db, ph = read_table(a.table)
    w = 2.0 * np.pi * hz / a.sr
    d = np.exp(-1j * w * a.tau) * (1.0 - a.loss * (w / np.pi) ** 2)
    amp = 10.0 ** (a.gain_db / 20.0)

    def model(x):
        p = list(x)
        fc = a.fix_fc if a.fix_fc is not None else p.pop(0)
        q = a.fix_q if a.fix_q is not None else p.pop(0)
        nd, dd = sampled(a.type, fc, q, a.method, a.sr, a.bp_peak)
        _, s = freqz(nd, dd, worN=w)
        return 1.0 + (amp - 1.0) * d * s, fc, q

    def resid(x):
        h = model(x)[0]
        e = 20 * np.log10(np.maximum(np.abs(h), 1e-9)) - db
        pe = (np.degrees(np.angle(h)) - ph + 180.0) % 360.0 - 180.0
        return np.concatenate([e, 0.1 * pe])

    best = None
    for fc in (60.0, 300.0, 1000.0, 3000.0, 6000.0, 10000.0, 16000.0, 23000.0):
        for q in (2.0, 3.0, 4.0):
            x0, lo, hi = [], [], []
            if a.fix_fc is None:
                x0.append(fc); lo.append(10.0); hi.append(0.6 * a.sr)
            if a.fix_q is None:
                x0.append(q); lo.append(0.3); hi.append(40.0)
            try:
                r = least_squares(resid, x0, bounds=(lo, hi))
            except Exception:
                continue
            if best is None or r.cost < best.cost:
                best = r
    h, fc, q = model(best.x)
    e = 20 * np.log10(np.maximum(np.abs(h), 1e-9)) - db
    pe = (np.degrees(np.angle(h)) - ph + 180.0) % 360.0 - 180.0
    print(f"{a.type} {a.method}: fc {fc:.1f} Hz  Q {q:.3f}  rms {np.sqrt(np.mean(e ** 2)):.2f} dB  worst {np.max(np.abs(e)):.2f} dB  phase rms {np.sqrt(np.mean(pe ** 2)):.1f} deg")
    return 0


if __name__ == "__main__":
    sys.exit(main())
