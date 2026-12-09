#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Chain response P = A^N of an imported phaser (Phase12 .. Phase48 N / P) from a measured gain table (wet against dry, `f Hz  gain dB  phase deg`).

Usage: scripts/serum-phaser-chain.py TABLE.txt --reso PERCENT [--negative|--positive] [--stages N] [--sr HZ] [--csv FILE] [--fit]
  The source topology (m-361): s = x + sgn k A^N s, out = 0.5 (s + sgn A^N s) / (1 + k) with sgn -1 for N and +1 for P and k = reso / 100, so with H the measured
  complex gain  P = (1 - sgn 2 (1 + k) H) / (1 + sgn 2 k (1 + k) H)  (for P read with sgn = +1: P = (2 (1 + k) H - 1) / (1 - 2 k (1 + k) H)).
  Prints per frequency |P| and the phase of P; with --fit also the least squares cutoff (Hz) and extra delay (samples) of N bilinear one-pole all-pass sections
  (phase of the chain = -N 2 atan (tan (w T / 2) / tan (wc T / 2)) - w d T) over the rows below 0.45 sr. Exit 0.
  --fit-rate R runs the sections at R times --sr (the delay is then in samples of that rate); --no-delay fixes the delay at 0.
"""
import argparse

import numpy as np
from scipy.optimize import least_squares


def read(path):
    rows = [list(map(float, l.split()[:3])) for l in open(path) if len(l.split()) >= 3]
    a = np.array(rows)
    return a[:, 0], a[:, 1], a[:, 2]


def chain(a):
    f, g, p = read(a.table)
    h = 10 ** (g / 20) * np.exp(1j * np.radians(p))
    k = a.reso / 100.0
    if a.negative:
        pp = (1 - 2 * (1 + k) * h) / (1 + 2 * k * (1 + k) * h)
    else:
        pp = (2 * (1 + k) * h - 1) / (1 - 2 * k * (1 + k) * h)
    return f, pp


def model(par, f, n, sr):
    fc, d = par
    w = 2 * np.pi * f / sr
    wc = 2 * np.pi * fc / sr
    return -n * 2 * np.arctan(np.tan(w / 2) / np.tan(wc / 2)) - w * d


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("table")
    ap.add_argument("--reso", type=float, required=True)
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--negative", action="store_true", default=True)
    g.add_argument("--positive", dest="negative", action="store_false")
    ap.add_argument("--stages", type=int, default=8)
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--csv")
    ap.add_argument("--fit", action="store_true")
    ap.add_argument("--fit-rate", type=float, default=1.0, help="rate factor of the all-pass sections against --sr (2 = double rate)")
    ap.add_argument("--no-delay", action="store_true", help="fix the extra delay at 0")
    a = ap.parse_args()
    f, pp = chain(a)
    order = np.argsort(f)
    f, pp = f[order], pp[order]
    mag = np.abs(pp)
    print(f"rows {len(f)}  |P| median {np.median(mag):.3f}  min {mag.min():.3f}  max {mag.max():.3f}")
    if a.csv:
        np.savetxt(a.csv, np.c_[f, mag, np.degrees(np.angle(pp))], fmt="%.3f")
    if a.fit:
        sel = f < 0.45 * a.sr
        ff, ph = f[sel], np.unwrap(np.angle(pp[sel]))
        best = None
        for fc0 in (100, 200, 400, 800, 1600, 3200, 6400, 9000, 12000, 16000, 20000):
            r = least_squares(lambda par: np.angle(np.exp(1j * (model([par[0], 0.0 if a.no_delay else par[1]], ff, a.stages, a.sr * a.fit_rate) - ph))), [fc0, 0.0])
            if best is None or r.cost < best.cost:
                best = r
        print(f"fit cutoff {best.x[0]:.2f} Hz  delay {best.x[1]:.3f} samples  rms {np.degrees(np.sqrt(2 * best.cost / len(ff))):.2f} deg")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
