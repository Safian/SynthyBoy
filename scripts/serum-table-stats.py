#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Peak and RMS of the frames of wavetable WAV files.

Usage: scripts/serum-table-stats.py WAV... [--frame 2048] [--frames 0,100,187,255]
  One line per file: the table peak (dB), the RMS of the whole table (dB) and, per listed frame, the frame peak and RMS (dB).
"""
import argparse
import warnings

import numpy as np
from scipy.io import wavfile


def db(x):
    return 20.0 * np.log10(max(float(x), 1e-12))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--frame", type=int, default=2048)
    ap.add_argument("--frames", default="0,100,187,255")
    a = ap.parse_args()
    picks = [int(v) for v in a.frames.split(",") if v]
    warnings.simplefilter("ignore")
    for path in a.files:
        _, x = wavfile.read(path)
        x = np.asarray(x, dtype=np.float64)
        if x.ndim > 1:
            x = x.mean(axis=1)
        n = len(x) // a.frame
        f = x[: n * a.frame].reshape(n, a.frame)
        parts = [f"peak={db(np.abs(x).max()):.2f}", f"rms={db(np.sqrt((x * x).mean())):.2f}", f"frames={n}"]
        for k in picks:
            if k < n:
                parts.append(f"f{k}: pk={db(np.abs(f[k]).max()):.2f} rms={db(np.sqrt((f[k] ** 2).mean())):.2f}")
        print(path.rsplit("/", 1)[-1], " ".join(parts))


if __name__ == "__main__":
    main()
