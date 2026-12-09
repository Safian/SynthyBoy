#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Weight of the all-pass branch of a phaser variant at one Var, from two reference gain tables of the same filter at Reso 0 (no feedback).

Usage: scripts/serum-phaser-var-weight.py FULL.txt TEST.txt [--sign -1] [--fmin HZ] [--fmax HZ]
  FULL.txt  table (`f Hz  gain dB  phase deg`, serum-harmonic-gain.py output) of the filter with the full all-pass branch: H = 0.5 (1 + sign A)
  TEST.txt  table of the same filter at another Var: H = 0.5 (1 + sign w A), A the all-pass response taken from FULL.txt
  Prints, per frequency where both tables exist, w = (2 H_test - 1) / (sign A) (complex; magnitude and angle in degrees), and the median of the real part and of the magnitude.
  --fit hp|lp|bp  fit the corner of a one pole high-pass x j/(1 + x j) (hp), low-pass 1/(1 + x j) (lp) or both (bp: --fit bp prints the high-pass and the low-pass corner), x = f / fc, to the weights and print it with the rms error
  --sign is -1 for the N variants (default) and +1 for P. Exit 0.
"""
import argparse

import numpy as np


def read(path, fmin, fmax):
    rows = [[float(x) for x in line.split()[:3]] for line in open(path) if line.strip() and not line.startswith("#")]
    d = {}
    for f, g, p in rows:
        if fmin <= f <= fmax:
            d[round(f, 1)] = 10 ** (g / 20) * np.exp(1j * np.radians(p))
    return d


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("full")
    ap.add_argument("test")
    ap.add_argument("--sign", type=float, default=-1.0)
    ap.add_argument("--fmin", type=float, default=50.0)
    ap.add_argument("--complement", nargs=2, metavar=("FULL2", "TEST2"), help="print the rms of w - (1 - w2) with w2 the weight from these two tables (a high-pass variant against the low-pass variant of the same Var)")
    ap.add_argument("--rate", type=float, default=96000.0, help="sample rate of the bilinear corner mapping (default 96000)")
    ap.add_argument("--fit", choices=["hp", "lp", "bp", "hpg", "lpg"])
    ap.add_argument("--fmax", type=float, default=16000.0)
    a = ap.parse_args()
    full, test = read(a.full, a.fmin, a.fmax), read(a.test, a.fmin, a.fmax)
    ws = []
    for f in sorted(set(full) & set(test)):
        A = (2 * full[f] - 1) / a.sign
        if abs(A) < 0.5:
            continue
        w = (2 * test[f] - 1) / (a.sign * A)
        ws.append((f, w))
    if a.complement:
        f2, t2 = read(a.complement[0], a.fmin, a.fmax), read(a.complement[1], a.fmin, a.fmax)
        d = []
        for f, w in ws:
            if f in f2 and f in t2:
                A2 = (2 * f2[f] - 1) / a.sign
                d.append(abs(w - (1 - (2 * t2[f] - 1) / (a.sign * A2))) ** 2)
        print(f"rms of w - (1 - w2) {np.sqrt(np.mean(d)):.4f} over {len(d)} rows")
        return 0
    if a.fit:
        from scipy.optimize import least_squares

        fs = np.array([f for f, _ in ws])
        wv = np.array([w for _, w in ws])

        def model(p):
            tf = np.tan(np.pi * fs / a.rate)
            x = 1j * tf / np.tan(np.pi * np.minimum(np.exp(p[0]), 0.4999 * a.rate) / a.rate)
            if a.fit == "hpg":
                return p[1] * x / (1 + x)
            if a.fit == "lpg":
                return p[1] / (1 + x)
            if a.fit == "hp":
                return x / (1 + x)
            if a.fit == "lp":
                return 1 / (1 + x)
            return x / (1 + x) / (1 + 1j * tf / np.tan(np.pi * np.minimum(np.exp(p[1]), 0.4999 * a.rate) / a.rate))

        def resid(p):
            d = model(p) - wv
            return np.r_[d.real, d.imag]

        best = None
        for c0 in np.log(np.geomspace(20.0, 100000.0, 12)):
            for c1 in ([0.5, 1.0, 2.0] if a.fit in ("hpg", "lpg") else np.log(np.geomspace(20.0, 100000.0, 12))):
                r = least_squares(resid, [c0, c1])
                if best is None or r.cost < best.cost:
                    best = r
        print("fit " + a.fit + ": " + (f"{np.exp(best.x[0]):.1f} Hz gain {best.x[1]:.3f}" if a.fit in ("hpg", "lpg") else ", ".join(f"{np.exp(c):.1f} Hz" for c in best.x[: 2 if a.fit == "bp" else 1])) + f"  rms {np.sqrt(2 * best.cost / len(fs) / 2):.4f}")
        return 0
    for f, w in ws[:: max(1, len(ws) // 14)]:
        print(f"{f:9.1f} Hz  |w| {abs(w):6.3f}  angle {np.degrees(np.angle(w)):+7.1f} deg  re {w.real:+6.3f}")
    print(f"median re {np.median([w.real for _, w in ws]):+.3f}  median |w| {np.median([abs(w) for _, w in ws]):.3f}  rows {len(ws)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
