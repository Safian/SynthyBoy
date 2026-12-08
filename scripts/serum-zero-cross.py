#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Frequency of a WAV by rising zero crossings in windows.

Usage: scripts/serum-zero-cross.py WAV... --times T[,T...] [--window 0.05]
  For every start time T (seconds) prints the number of rising zero crossings of the left channel in the window and the frequency they give. Exit 0."""
import argparse

import numpy as np
from scipy.io import wavfile


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("wav", nargs="+")
    ap.add_argument("--times", required=True)
    ap.add_argument("--window", type=float, default=0.05)
    a = ap.parse_args()
    for path in a.wav:
        rate, x = wavfile.read(path)
        x = x.astype(float)
        if x.ndim == 2:
            x = x[:, 0]
        out = []
        for t in (float(v) for v in a.times.split(",")):
            seg = x[int(t * rate):int((t + a.window) * rate)]
            up = np.nonzero((seg[:-1] < 0) & (seg[1:] >= 0))[0]
            out.append(f"{t:.3f}s: n={len(up)} f={(len(up) - 1) * rate / (up[-1] - up[0]):.1f}Hz" if len(up) > 1 else f"{t:.3f}s: n={len(up)}")
        print(f"{path[-40:]:40s} " + "  ".join(out))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
