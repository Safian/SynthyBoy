#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Additivity of captures: the level of a chord render against the incoherent power sum of the renders of its notes played alone.

Usage: scripts/serum-additivity.py CHORD.wav SINGLE.wav [SINGLE.wav ...] [--start 0.2] [--length 0.4] [--band LO:HI]
  Mean channel of every file, window --start .. --start+length seconds (optionally band-passed with a zero-phase Butterworth). Prints the level of every single (dB), their
  power sum, the level of the chord and the excess (chord minus power sum, dB): 0 for a linear system with independent voices. Exit 0 / 1.
"""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt


def load(path, start, length, band):
    sr, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.dtype.kind == "i" or np.abs(d).max() > 4:
        d = d / 32768.0
    m = d.mean(axis=1) if d.ndim > 1 else d
    if band:
        lo, hi = band
        m = sosfiltfilt(butter(4, [lo, hi], btype="band", fs=sr, output="sos"), m)
    a, b = int(start * sr), int((start + length) * sr)
    return float(np.mean(m[a:b] ** 2))


def db(p):
    return 10 * np.log10(max(p, 1e-30))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("chord")
    ap.add_argument("singles", nargs="+")
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--length", type=float, default=0.4)
    ap.add_argument("--band")
    a = ap.parse_args()
    band = tuple(float(x) for x in a.band.split(":")) if a.band else None
    try:
        ps = [load(f, a.start, a.length, band) for f in a.singles]
        pc = load(a.chord, a.start, a.length, band)
    except OSError as e:
        print(e, file=sys.stderr)
        return 1
    print("singles " + " ".join(f"{db(p):.2f}" for p in ps) + f" sum {db(sum(ps)):.2f} chord {db(pc):.2f} excess {db(pc) - db(sum(ps)):+.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
