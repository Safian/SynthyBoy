#!/usr/bin/env python3
# SynthyBoy - print the value of one sample of impulse responses (source against engine), for example the direct path of a network.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-value.py SRC.wav OUR.wav... [--index N] [--channel C] [--width W]

Prints, for every OUR.wav, the sample at --index (default 1) of channel --channel (default 0) of SRC.wav and OUR.wav, their ratio in dB (OUR / SRC) and the energy ratio over the
first --width samples (default 1, the sample itself; a larger value gives the energy of a window starting at the index). Exit 0; 1 on a bad file."""
import argparse
import math
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description="one impulse response sample, source against engine")
    ap.add_argument("src")
    ap.add_argument("ours", nargs="+")
    ap.add_argument("--index", type=int, default=1)
    ap.add_argument("--channel", type=int, default=0)
    ap.add_argument("--width", type=int, default=1)
    a = ap.parse_args()
    try:
        _, s = wavfile.read(a.src)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ws = s[a.index:a.index + a.width, a.channel].astype(float)
    for path in a.ours:
        try:
            _, o = wavfile.read(path)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        wo = o[a.index:a.index + a.width, a.channel].astype(float)
        es, eo = float(np.dot(ws, ws)), float(np.dot(wo, wo))
        print(f"{path.split('/')[-1]:20s} src {ws[0]:+.5f} ours {wo[0]:+.5f} ratio {20 * math.log10(abs(wo[0]) / abs(ws[0])):+6.2f} dB  window energy {10 * math.log10(eo / es):+6.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
