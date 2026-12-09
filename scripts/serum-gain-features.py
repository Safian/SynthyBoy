#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the features of gain tables (`f Hz  gain dB  phase deg`, serum-harmonic-gain.py output): the lowest, the highest and the extreme points.

Usage: scripts/serum-gain-features.py TABLE... [--fmin HZ] [--fmax HZ] [--smooth N]
  Per table one line: the gain at the lowest and at the highest frequency, the maximum (frequency, dB) and the minimum (frequency, dB) of the table, and the
  frequencies where the gain crosses the middle between the lowest-frequency gain and the highest-frequency gain. --smooth N averages N neighbouring rows
  (default 3) before the extremes are taken. Exit 0.
"""
import argparse
import sys

import numpy as np


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tables", nargs="+")
    ap.add_argument("--fmin", type=float, default=0.0)
    ap.add_argument("--fmax", type=float, default=1e9)
    ap.add_argument("--smooth", type=int, default=3)
    a = ap.parse_args()
    for path in a.tables:
        rows = []
        for line in open(path):
            p = line.split()
            if len(p) >= 3:
                try:
                    rows.append((float(p[0]), float(p[1])))
                except ValueError:
                    pass
        rows = [r for r in rows if a.fmin <= r[0] <= a.fmax and abs(r[1]) > 1e-6]
        if len(rows) < 6:
            print(f"{path}: fewer than six rows")
            continue
        f = np.array([r[0] for r in rows])
        g = np.array([r[1] for r in rows])
        k = max(1, a.smooth)
        gs = np.convolve(g, np.ones(k) / k, mode="same") if k > 1 else g
        lo, hi = float(np.mean(g[:k])), float(np.mean(g[-k:]))
        mid = 0.5 * (lo + hi)
        cross = [float(f[i]) for i in range(1, len(f)) if (gs[i - 1] - mid) * (gs[i] - mid) < 0]
        imax, imin = int(np.argmax(gs[k:-k])) + k, int(np.argmin(gs[k:-k])) + k
        name = path.rsplit("/", 1)[-1]
        print(f"{name:34s} low {lo:+6.2f} @ {f[0]:7.0f}  high {hi:+6.2f} @ {f[-1]:7.0f}  max {gs[imax]:+6.2f} @ {f[imax]:7.0f}  min {gs[imin]:+6.2f} @ {f[imin]:7.0f}  mid-crossings {', '.join(f'{c:.0f}' for c in cross[:4])}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
