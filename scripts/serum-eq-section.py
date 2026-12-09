#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Extract the band section of an imported equaliser gain table.

Usage: scripts/serum-eq-section.py TABLE --gain-db 19.0849 [--tau 0.231] [--loss 0.86] [--sr 96000] [--sum-with TABLE2]
  TABLE has the lines `f Hz  gain dB  phase deg` (serum-harmonic-gain.py output). The model is y = x + (A - 1) D S x with D = exp (-j w tau) (1 - loss (w / pi)^2),
  w the angular frequency at --sr (tau in samples of that rate). Prints the measured section S = (H - 1) / ((A - 1) D) as `f Hz  dB  degrees`
  (the input of scripts/serum-fit-biquad-free.py). --gain-db is the band gain A in dB (Var 100 % is 19.0849).
  --sum-with TABLE2 prints S + S2 as `f Hz  |S + S2|  phase` of two tables of the same frequencies (a high-pass and a low-pass table of one corner sum to 1 when
  the low-pass is the complement of the high-pass). Exit 0.
"""
import argparse
import sys

import numpy as np


def section(path, a):
    rows = [l.split() for l in open(path) if len(l.split()) >= 3]
    f = np.array([float(r[0]) for r in rows])
    h = 10.0 ** (np.array([float(r[1]) for r in rows]) / 20.0) * np.exp(1j * np.radians([float(r[2]) for r in rows]))
    w = 2.0 * np.pi * f / a.sr
    d = np.exp(-1j * w * a.tau) * (1.0 - a.loss * (w / np.pi) ** 2)
    return f, (h - 1.0) / ((10.0 ** (a.gain_db / 20.0) - 1.0) * d)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("table")
    ap.add_argument("--gain-db", type=float, required=True)
    ap.add_argument("--tau", type=float, default=0.0)
    ap.add_argument("--loss", type=float, default=0.0)
    ap.add_argument("--sr", type=float, default=96000.0)
    ap.add_argument("--sum-with")
    a = ap.parse_args()
    f, s = section(a.table, a)
    if a.sum_with:
        f2, s2 = section(a.sum_with, a)
        n = min(len(f), len(f2))
        s = s[:n] + s2[:n]
    for fi, si in zip(f, s):
        print(f"{fi:9.1f} {20 * np.log10(abs(si)):+8.3f} {np.degrees(np.angle(si)):+8.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
