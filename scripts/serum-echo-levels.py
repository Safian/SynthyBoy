#!/usr/bin/env python3
# SynthyBoy - level of the echoes of one short note through a feedback delay, source against ours: dB of echo k relative to the first echo, and the level step per pass.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-echo-levels.py SOURCE.wav OURS.wav --first S --period S [--count 12] [--win 0.04] [--channel M|L|R]

The peak-hold level (rms of the --win seconds after each echo start, the best of +-3 ms start offsets so that a small delay error does not matter) of echo k at FIRST + k x PERIOD seconds
(k = 0 is the first echo) is printed in dB for the source and for ours, as the level relative to echo 0, then the step from echo k - 1 to echo k (dB per pass) for both and
ours minus the source. A step column of ours that is above the source's is a loop gain that is too high. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path, channel):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    if x.ndim == 2:
        x = {"L": x[:, 0], "R": x[:, 1]}.get(channel, x.mean(axis=1))
    return rate, x


def echo_db(rate, x, first, period, count, win):
    out = []
    for k in range(count):
        best = -300.0
        for off in np.arange(-0.003, 0.0031, 0.0005):
            a = int((first + k * period + off) * rate)
            seg = x[max(a, 0):a + int(win * rate)]
            if len(seg):
                best = max(best, 10 * np.log10(np.mean(seg ** 2) + 1e-30))
        out.append(best)
    return np.array(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source")
    ap.add_argument("ours")
    ap.add_argument("--first", type=float, required=True)
    ap.add_argument("--period", type=float, required=True)
    ap.add_argument("--count", type=int, default=12)
    ap.add_argument("--win", type=float, default=0.04)
    ap.add_argument("--channel", default="M")
    a = ap.parse_args()
    try:
        rate, s = load(a.source, a.channel)
        _, o = load(a.ours, a.channel)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ls, lo = echo_db(rate, s, a.first, a.period, a.count, a.win), echo_db(rate, o, a.first, a.period, a.count, a.win)
    print("echo  source dB  ours dB   source step  ours step  ours - source step")
    for k in range(a.count):
        ss = ls[k] - ls[k - 1] if k else 0.0
        so = lo[k] - lo[k - 1] if k else 0.0
        print("%4d  %9.2f  %7.2f  %11.2f  %9.2f  %18.2f" % (k, ls[k], lo[k], ss, so, so - ss))
    return 0


if __name__ == "__main__":
    sys.exit(main())
