#!/usr/bin/env python3
# SynthyBoy - print raw samples of one or more WAV files side by side.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: wav-samples.py START_SECONDS COUNT CHANNEL FILE [FILE...]

Prints COUNT samples of CHANNEL (0 = L, 1 = R) from START_SECONDS on, one row per sample, one column per file, scaled to +-1.
"""
import sys

import numpy as np
from scipy.io import wavfile


def main():
    if len(sys.argv) < 5 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0
    start, count, channel = float(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
    columns = []
    for path in sys.argv[4:]:
        rate, data = wavfile.read(path)
        data = data.astype(float) / (1 << (data.dtype.itemsize * 8 - 1)) if np.issubdtype(data.dtype, np.integer) else data.astype(float)
        first = int(start * rate)
        columns.append(data[first:first + count, channel])
    for i in range(count):
        print(f"{int(start * 48000) + i:8d} " + " ".join(f"{c[i]:+.5f}" for c in columns))
    return 0


if __name__ == "__main__":
    sys.exit(main())
