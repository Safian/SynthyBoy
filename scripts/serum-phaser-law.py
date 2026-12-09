#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""All-pass cutoff of an imported phaser over the Freq knob: fits the chain of every Reso 0 table of a directory.

Usage: scripts/serum-phaser-law.py DIR [DIR ...] [--stages N] [--rate-factor R] [--sr HZ]
  Reads DIR/g_*_fNN_r0_v*_reference.txt (scripts/serum-eq-grid.sh output, Freq = NN / 100), takes the chain P = 1 - 2 H of the table (negative type), fits N bilinear one pole
  all-pass sections at R times --sr (default 2) with free cutoff and no delay, and prints per knob value: Freq, cutoff in Hz, log2 of it, rms phase error in degrees,
  sorted by Freq. Exit 0.
"""
import argparse
import glob
import re

import numpy as np
from scipy.optimize import least_squares


def read(path):
    a = np.array([list(map(float, l.split()[:3])) for l in open(path) if len(l.split()) >= 3])
    return a[:, 0], 10 ** (a[:, 1] / 20) * np.exp(1j * np.radians(a[:, 2]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dirs", nargs="+")
    ap.add_argument("--stages", type=int, default=8)
    ap.add_argument("--rate-factor", type=float, default=2.0)
    ap.add_argument("--sr", type=float, default=48000.0)
    a = ap.parse_args()
    rows = []
    for d in a.dirs:
        for path in glob.glob(f"{d}/g_*_f*_r0_v*_reference.txt"):
            m = re.search(r"_f(\d+)_r0_", path)
            f, h = read(path)
            sel = f < 0.45 * a.sr
            f, p = f[sel], np.unwrap(np.angle(1 - 2 * h[sel]))
            sr2 = a.sr * a.rate_factor
            best = None
            for fc0 in np.geomspace(3, 22000, 80):
                r = least_squares(lambda par: np.angle(np.exp(1j * (-a.stages * 2 * np.arctan(np.tan(np.pi * f / sr2) / np.tan(np.pi * par[0] / sr2)) - p))), [fc0])
                if best is None or r.cost < best.cost:
                    best = r
            rows.append((int(m.group(1)) / 100, best.x[0], np.degrees(np.sqrt(2 * best.cost / len(f)))))
    for fr, fc, err in sorted(rows):
        print(f"{fr:5.2f}  {fc:10.3f} Hz  log2 {np.log2(fc):8.4f}  rms {err:5.2f} deg")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
