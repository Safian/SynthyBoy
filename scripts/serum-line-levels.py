#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Levels (dBFS) of spectral lines of a steady capture, left and right.

Usage: scripts/serum-line-levels.py WAV HZ[,HZ...] [--start 0.5] [--end 0] [--tol 3]
  Hann windowed FFT of the whole span (--start .. --end seconds, 0 = to the end); for every frequency the largest bin within +-tol Hz is reported as the amplitude of a sine in dBFS
  (`HZ L_db R_db`). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wav")
    ap.add_argument("freqs")
    ap.add_argument("--start", type=float, default=0.5)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--tol", type=float, default=3.0)
    a = ap.parse_args()
    try:
        rate, x = wavfile.read(a.wav)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    x = x.astype(np.float64) / (float(np.iinfo(x.dtype).max + 1) if x.dtype.kind == "i" else 1.0)
    x = x.reshape(-1, 1) if x.ndim == 1 else x
    s, e = int(a.start * rate), int((a.end if a.end > 0 else len(x) / rate) * rate)
    seg = x[s:e]
    win = np.hanning(len(seg))
    spec = [np.abs(np.fft.rfft(seg[:, c] * win)) * 2.0 / win.sum() for c in range(seg.shape[1])]
    f = np.fft.rfftfreq(len(seg), 1.0 / rate)
    for hz in (float(v) for v in a.freqs.split(",")):
        m = np.abs(f - hz) <= a.tol
        levels = [20 * np.log10(max(float(np.max(sp[m])), 1e-12)) for sp in spec]
        print(f"{hz:g} " + " ".join(f"{v:.2f}" for v in (levels if len(levels) > 1 else levels * 2)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
