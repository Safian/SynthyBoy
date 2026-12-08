#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Onset times of a WAV.

Usage: scripts/serum-onset-times.py WAV --after T[,T...] [--thresh-db -70] [--window 0.4]
  For every start time T (seconds) prints the time of the first sample after T whose absolute value (loudest channel)
  is above the threshold (dBFS), searched over the next `--window` seconds, and the delay to T.
  Prints `none` for a start time without such a sample. Exit 0.
"""
import argparse

import numpy as np
from scipy.io import wavfile


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("wav")
    ap.add_argument("--after", required=True, help="comma separated start times in seconds")
    ap.add_argument("--thresh-db", type=float, default=-70.0)
    ap.add_argument("--window", type=float, default=0.4)
    a = ap.parse_args()
    rate, x = wavfile.read(a.wav)
    x = x.astype(float)
    if x.dtype.kind == "i" or np.abs(x).max() > 4.0:
        x = x / 32768.0
    peak = np.abs(x) if x.ndim == 1 else np.abs(x).max(axis=1)
    thr = 10.0 ** (a.thresh_db / 20.0)
    for t in (float(v) for v in a.after.split(",")):
        lo, hi = int(t * rate), int((t + a.window) * rate)
        idx = np.nonzero(peak[lo:hi] > thr)[0]
        if len(idx) == 0:
            print(f"after {t:.3f}: none")
        else:
            on = (lo + idx[0]) / rate
            print(f"after {t:.3f}: onset {on:.4f} delay {on - t:.4f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
