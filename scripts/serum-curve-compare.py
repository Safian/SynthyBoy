#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Difference of two static transfer curves (scripts/serum-transfer-curve.py --csv): B against A at the x values of A.

Usage: scripts/serum-curve-compare.py A.csv B.csv
  Interpolates B at the x of A (inside the common x range) and prints `n N max_abs M mean_abs E rms R` of B - A (amplitude units of the captures) and the peak of A. Exit 0; 1 on a bad file."""
import sys

import numpy as np


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 1
    try:
        a = np.genfromtxt(sys.argv[1], delimiter=",", names=True)
        b = np.genfromtxt(sys.argv[2], delimiter=",", names=True)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    m = (a["x"] >= b["x"].min()) & (a["x"] <= b["x"].max())
    d = np.interp(a["x"][m], b["x"], b["y"]) - a["y"][m]
    print(f"n {int(m.sum())} max_abs {np.max(np.abs(d)):.4f} mean_abs {np.mean(np.abs(d)):.4f} rms {np.sqrt(np.mean(d ** 2)):.4f} peak_ref {np.max(np.abs(a['y'])):.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
