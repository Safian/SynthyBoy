#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a comb filter to a gain table: delay, feedback (or feed-forward) coefficient and gain.

Usage: scripts/serum-comb-fit.py TABLE.txt [TABLE.txt ...] [--dmin-ms 0.05] [--dmax-ms 25] [--fmax 16000] [--floor -60]
  TABLE is a `f Hz  gain dB  phase deg` file of scripts/serum-harmonic-gain.py (reference or native column of scripts/serum-eq-grid.sh). The model is the magnitude of
  g / (1 - c e^(-j w D)) (feedback comb, c in -0.95 .. 0.95, negative c is the N type) or g (1 + c e^(-j w D)) (feed-forward comb); D is searched over --dmin-ms .. --dmax-ms
  on a fine grid, c on 0.02 steps, g in closed form (mean dB difference). Per table prints the best model of each form: form, delay in ms (and 1 / D in Hz), c, gain dB, rms
  error dB over the rows between --floor dB and --fmax. Exit 0.
"""
import argparse
import sys
from pathlib import Path

import numpy as np


def load(path, fmax, floor):
    rows = {}
    for line in Path(path).read_text().splitlines():
        p = line.split()
        if len(p) >= 2:
            try:
                f, g = float(p[0]), float(p[1])
            except ValueError:
                continue
            if f <= fmax and g >= floor:
                rows[round(f, 1)] = g
    f = np.array(sorted(rows))
    return f, np.array([rows[k] for k in sorted(rows)])


def fit(f, g, form, delays, coefs):
    best = (1e9, 0, 0, 0)
    w = 2 * np.pi * f
    for d in delays:
        z = np.exp(-1j * w * d)
        for c in coefs:
            h = 20 * np.log10(np.abs(1.0 / (1 - c * z)) if form == "feedback" else np.abs(1 + c * z) + 1e-9)
            off = np.mean(g - h)
            err = np.sqrt(np.mean((g - h - off) ** 2))
            if err < best[0]:
                best = (err, d, c, off)
    return best


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tables", nargs="+")
    ap.add_argument("--dmin-ms", type=float, default=0.05)
    ap.add_argument("--dmax-ms", type=float, default=25.0)
    ap.add_argument("--fmax", type=float, default=16000.0)
    ap.add_argument("--floor", type=float, default=-60.0)
    a = ap.parse_args()
    delays = np.exp(np.linspace(np.log(a.dmin_ms * 1e-3), np.log(a.dmax_ms * 1e-3), 4000))
    coefs = np.arange(-0.95, 0.951, 0.05)
    for t in a.tables:
        f, g = load(t, a.fmax, a.floor)
        if len(f) < 8:
            print(f"{Path(t).name}: too few rows")
            continue
        for form in ("feedback", "feedforward"):
            err, d, c, off = fit(f, g, form, delays, coefs)
            print(f"{Path(t).name:36s} {form:11s} delay {d * 1e3:7.3f} ms ({1.0 / d:8.1f} Hz)  c {c:+.2f}  gain {off:+6.2f} dB  rms {err:5.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
