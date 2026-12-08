#!/usr/bin/env python3
# SynthyBoy - cut time ranges out of a WAV file and join the rest (for example to remove the silent gaps between notes of a capture).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/wav-cut.py IN.wav OUT.wav --drop FROM:TO [--drop FROM:TO ...] [--pad-to SEC]

FROM and TO are seconds. The dropped ranges are removed and the remaining parts are joined without a crossfade; --pad-to appends silence up to that length. The sample format of the
input is kept. Exit 0; 1 on a bad file or range."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description="drop time ranges of a WAV file")
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--drop", action="append", default=[], metavar="FROM:TO")
    ap.add_argument("--pad-to", type=float, default=0.0)
    a = ap.parse_args()
    try:
        rate, x = wavfile.read(a.src)
        ranges = sorted((int(float(r.split(":")[0]) * rate), int(float(r.split(":")[1]) * rate)) for r in a.drop)
    except (OSError, ValueError, IndexError) as e:
        print(e, file=sys.stderr)
        return 1
    keep, pos = [], 0
    for lo, hi in ranges:
        if lo < pos or hi < lo:
            print(f"bad or overlapping range {lo / rate}:{hi / rate}", file=sys.stderr)
            return 1
        keep.append(x[pos:lo])
        pos = hi
    keep.append(x[pos:])
    y = np.concatenate(keep)
    if a.pad_to > 0 and len(y) < int(a.pad_to * rate):
        y = np.concatenate([y, np.zeros((int(a.pad_to * rate) - len(y),) + y.shape[1:], dtype=y.dtype)])
    wavfile.write(a.dst, rate, y)
    return 0


if __name__ == "__main__":
    sys.exit(main())
