#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Difference of two chain response tables (scripts/serum-tf-table.py --csv): rms of the phase and gain difference of B against A.

Usage: scripts/serum-chain-compare.py A.csv B.csv [--fmin 20] [--fmax 18000] [--bins 8,16,...]
  Both tables have the columns f_hz, gain_db, phase_deg, coherence. On 700 log spaced frequencies between --fmin and --fmax (bins with coherence above 0.9 in both) prints
  `phase_rms_deg P gain_rms_db G`; the phase difference is the angle of B / A (wrapped). Exit 0; 1 on an unreadable file."""
import argparse
import sys

import numpy as np


def load(path, grid):
    d = np.genfromtxt(path, delimiter=",", names=True)
    good = d["coherence"] > 0.9
    f, g, p = d["f_hz"][good], d["gain_db"][good], np.radians(d["phase_deg"][good])
    h = 10 ** (g / 20) * np.exp(1j * p)
    return np.interp(grid, f, h.real) + 1j * np.interp(grid, f, h.imag)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--fmin", type=float, default=20.0)
    ap.add_argument("--fmax", type=float, default=18000.0)
    ap.add_argument("--bins", default="", help="instead of the comparison print, for table A, the full wet output H = 0.75 + 0.5 P at the FFT bins of a 1024 point probe (e.g. 8,16,32): `bin real imag`")
    a = ap.parse_args()
    if a.bins:
        d = np.genfromtxt(a.a, delimiter=",", names=True)
        for b in (int(v) for v in a.bins.split(",")):
            i = int(np.argmin(np.abs(d["f_hz"] - b * 48000.0 / 1024.0)))
            p = 10 ** (d["gain_db"][i] / 20) * np.exp(1j * np.radians(d["phase_deg"][i]))
            h = 0.75 + 0.5 * p
            print(f"{b} {h.real:.4f} {h.imag:.4f}")
        return 0
    try:
        grid = np.geomspace(a.fmin, a.fmax, 700)
        ha, hb = load(a.a, grid), load(a.b, grid)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ph = np.degrees(np.angle(hb * np.conj(ha)))
    gd = 20 * np.log10(np.abs(hb) / np.abs(ha))
    print(f"phase_rms_deg {np.sqrt(np.mean(ph ** 2)):.3f} gain_rms_db {np.sqrt(np.mean(gd ** 2)):.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
