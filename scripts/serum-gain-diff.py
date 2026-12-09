#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Difference of two gain tables (`f Hz  gain dB  phase deg`, serum-harmonic-gain.py output) at the frequencies both have.

Usage: scripts/serum-gain-diff.py REFERENCE.txt NATIVE.txt [--fmin HZ] [--fmax HZ] [--floor DB] [--tol-hz HZ]...
  Rows are paired when their frequencies agree within 0.5 Hz. Per pair of tables one line: rows, rms and worst gain difference (native minus reference, dB), the
  frequency of the worst, and the rms phase difference in degrees. With several pairs on the command line (REF NATIVE REF NATIVE ...) one line each. Exit 0.
"""
import argparse
import sys

import numpy as np


def read(path):
    out = {}
    for line in open(path):
        p = line.split()
        if len(p) >= 3:
            try:
                out[round(float(p[0]), 1)] = (float(p[1]), float(p[2]))
            except ValueError:
                pass
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tables", nargs="+")
    ap.add_argument("--fmin", type=float, default=0.0)
    ap.add_argument("--fmax", type=float, default=1e9)
    ap.add_argument("--floor", type=float, default=-1e9, help="ignore rows whose reference gain is below this level in dB")
    a = ap.parse_args()
    if len(a.tables) % 2:
        print("tables come in pairs", file=sys.stderr)
        return 1
    for i in range(0, len(a.tables), 2):
        r, n = read(a.tables[i]), read(a.tables[i + 1])
        keys = sorted(k for k in r if k in n and a.fmin <= k <= a.fmax and abs(n[k][0]) > 1e-6 and r[k][0] >= a.floor)
        if not keys:
            print(f"{a.tables[i + 1]}: no common rows")
            continue
        d = np.array([n[k][0] - r[k][0] for k in keys])
        p = np.array([((n[k][1] - r[k][1] + 180.0) % 360.0) - 180.0 for k in keys])
        w = int(np.argmax(np.abs(d)))
        print(f"{a.tables[i + 1].rsplit('/', 1)[-1]:32s} rows {len(keys):4d}  rms {np.sqrt(np.mean(d ** 2)):5.2f} dB  worst {d[w]:+6.2f} dB @ {keys[w]:8.1f} Hz  phase rms {np.sqrt(np.mean(p ** 2)):6.1f} deg")
    return 0


if __name__ == "__main__":
    sys.exit(main())
