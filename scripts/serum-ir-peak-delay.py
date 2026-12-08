#!/usr/bin/env python3
# SynthyBoy - fractional position of the main tap of extracted impulse responses (parabolic interpolation of the peak), with the product of delay and a frequency.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-peak-delay.py IR.wav[=HZ] ... [--ch 0]

For every impulse response (a wav written by serum-ir-extract.py extract) prints the delay of its largest tap in samples and ms (parabolic peak), its amplitude,
and, when `=HZ` follows the name, the product delay * HZ (a constant for a delay that scales with 1 / frequency). Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--ch", type=int, default=0)
    ap.add_argument("--exp-law", help="A,B,X0: the number after `=` is a knob value x and the frequency is A * exp(B * (x - X0)) Hz")
    args = ap.parse_args()
    law = [float(v) for v in args.exp_law.split(",")] if args.exp_law else None
    for spec in args.files:
        name, _, hz = spec.partition("=")
        rate, raw = wavfile.read(name)
        x = raw.astype(float)
        if np.issubdtype(raw.dtype, np.integer):
            x /= float(1 << (raw.dtype.itemsize * 8 - 1))
        if x.ndim > 1:
            x = x[:, args.ch]
        k = int(np.argmax(np.abs(x)))
        a, b, c = (abs(x[k - 1]), abs(x[k]), abs(x[k + 1])) if 0 < k < len(x) - 1 else (0.0, abs(x[k]), 0.0)
        den = a - 2 * b + c
        frac = 0.5 * (a - c) / den if den != 0 else 0.0
        pos = k + frac
        line = f"{name.split('/')[-1]}: delay {pos:.3f} samples = {1000.0 * pos / rate:.4f} ms, peak {x[k]:+.4f}"
        if hz:
            freq = law[0] * np.exp(law[1] * (float(hz) - law[2])) if law else float(hz)
            line += f", frequency {freq:.3f} Hz, delay*hz = {pos / rate * freq:.4f}"
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
