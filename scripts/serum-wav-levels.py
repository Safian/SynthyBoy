#!/usr/bin/env python3
# SynthyBoy - RMS level (dBFS) of windows of WAV files, per channel and mid / side, one line per file.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-wav-levels.py FILE.wav... [--window START:END ...] [--channels L,R,M,S]

Every window (seconds, default the whole file) gives one column per channel: the RMS level in dBFS (M = (L+R)/2, S = (L-R)/2). With --window given several times the
columns repeat per window. Prints `name | window channel dB ...`. Exit 0; 1 on a bad file."""
import argparse
import os
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    if x.dtype.kind == "i":
        x = x.astype(np.float64) / np.iinfo(x.dtype).max
    else:
        x = x.astype(np.float64)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    return rate, x


def main():
    ap = argparse.ArgumentParser(description="RMS level of windows of WAV files")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--window", action="append", default=[])
    ap.add_argument("--channels", default="L,R,M,S")
    a = ap.parse_args()
    windows = [tuple(float(v) for v in w.split(":")) for w in a.window] or [None]
    names = a.channels.split(",")
    for path in a.files:
        try:
            rate, x = load(path)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        parts = []
        for w in windows:
            seg = x if w is None else x[int(w[0] * rate):int(w[1] * rate)]
            chan = {"L": seg[:, 0], "R": seg[:, 1], "M": 0.5 * (seg[:, 0] + seg[:, 1]), "S": 0.5 * (seg[:, 0] - seg[:, 1])}
            label = "all" if w is None else f"{w[0]:g}-{w[1]:g}"
            for c in names:
                parts.append(f"{label} {c} {20 * np.log10(np.sqrt(np.mean(chan[c] ** 2)) + 1e-12):7.2f}")
        print(f"{os.path.splitext(os.path.basename(path))[0]:12s} | " + "  ".join(parts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
