#!/usr/bin/env python3
# SynthyBoy - fit the dry and wet gain of a unit's Wet knob from captures at several Wet values.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-fx-mixfit.py DRY.wav FULL.wav WET.wav [WET.wav ...] [--start 0.3] [--end 1.5]

DRY is the capture with the unit at Wet 0 (the input), FULL the capture at Wet 100 %. For every WET capture the output is fitted as D * dry + E * full
(least squares over both channels in the window) and D, E (linear and dB), and the residual (dB below the output) are printed. Linear units only
(the IR convolution, filters): the wet signal at Wet w is E times the wet signal of FULL.
"""
import argparse
import math
import os

import numpy as np
from scipy.io import wavfile


def read(path):
    rate, raw = wavfile.read(path)
    a = raw.astype(float) / (1 << (raw.dtype.itemsize * 8 - 1)) if np.issubdtype(raw.dtype, np.integer) else raw.astype(float)
    return rate, a


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("full")
    ap.add_argument("wets", nargs="+")
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--end", type=float, default=1.5)
    args = ap.parse_args()
    rate, dry = read(args.dry)
    _, full = read(args.full)
    lo, hi = int(args.start * rate), int(args.end * rate)
    db = lambda x: 20 * math.log10(max(abs(x), 1e-9))
    for path in args.wets:
        _, w = read(path)
        a = np.stack([dry[lo:hi].ravel(), full[lo:hi].ravel()], 1)
        sol, *_ = np.linalg.lstsq(a, w[lo:hi].ravel(), rcond=None)
        res = w[lo:hi].ravel() - a @ sol
        print(f"{os.path.basename(path)[:-4]:8s} D {sol[0]:+8.4f} ({db(sol[0]):+7.2f} dB)  E {sol[1]:+8.4f} ({db(sol[1]):+7.2f} dB)  residual {db(np.sqrt(np.mean(res ** 2)) / max(np.sqrt(np.mean(w[lo:hi] ** 2)), 1e-9)):+7.1f} dB")


if __name__ == "__main__":
    main()
