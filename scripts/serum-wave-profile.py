#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print one cycle of a rising-ramp oscillator capture as a transfer curve: the output at evenly spaced points of the ramp.

Usage: scripts/serum-wave-profile.py WAV... [--start 0.5] [--period 1500] [--points 9] [--channel L]
  Finds the ramp reset (the largest drop between samples) after --start seconds and samples the next --period samples at --points places
  (first and last included, a 3 sample mean each). Use with a ramp table (scripts/serum-make-table.py --shape ramp), one unison voice, a low note.
"""
import argparse
import warnings

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--start", type=float, default=0.5)
    ap.add_argument("--period", type=int, default=1500)
    ap.add_argument("--points", type=int, default=9)
    ap.add_argument("--channel", default="L")
    a = ap.parse_args()
    warnings.simplefilter("ignore")
    for path in a.files:
        rate, x = wavfile.read(path)
        x = np.asarray(x, dtype=np.float64)
        x = x[:, 0 if a.channel == "L" else 1] if x.ndim > 1 else x
        s = int(a.start * rate)
        seg = x[s: s + 6 * a.period]
        d = np.diff(seg)
        h = a.period // 2
        k1 = int(np.argmin(d[: a.period + h]))
        k2 = k1 + h + int(np.argmin(d[k1 + h: k1 + a.period + h]))
        k, period = k1 + 1, k2 - k1
        cyc = x[s + k + 2: s + k + 2 + period - 4]
        idx = np.linspace(2, len(cyc) - 3, a.points).astype(int)
        print(path.rsplit("/", 2)[-2] + "/" + path.rsplit("/", 1)[-1], " ".join(f"{cyc[i - 1: i + 2].mean() * 1000:8.3f}" for i in idx))


if __name__ == "__main__":
    main()
