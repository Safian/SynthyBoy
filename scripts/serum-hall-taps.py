#!/usr/bin/env python3
# SynthyBoy - delay of each of the three Hall allpass taps per channel from extracted impulse responses (first moment of the tap), over Size.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-hall-taps.py SRC_IR.wav [OUR_IR.wav] [--size PERCENT] [--lo N] [--hi N] [--tol SAMPLES]

SRC_IR.wav is a 4 channel extract of the Hall (serum-ir-extract.py extract --cross; channel 0 = left, 2 = right), OUR_IR.wav the same extract of the engine for the same probe.
The three first taps of each channel sit near nominal = base * sr * 2^(5 Size) (base 0.013620 / 0.017160 / 0.021621 left, 0.012134 / 0.015288 / 0.019262 right, the engine
constants). The delay of a tap is its first moment sum(n h[n]) / sum(h[n]) over the window peak - lo .. peak + hi: the DC group delay of any unit-gain fractional delay kernel
(linear, cubic, first order all-pass) is the delay itself, so source and engine are comparable whatever their kernel is. Printed per channel and tap: the engine nominal delay,
the moment of the source tap, of the engine tap (when given), and engine - source (positive = the engine is late). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile

BASE = {0: (0.013620, 0.017160, 0.021621), 2: (0.012134, 0.015288, 0.019262)}


def moment(h, centre, lo, hi):
    n = np.arange(centre - lo, centre + hi + 1)
    seg = h[centre - lo:centre + hi + 1]
    return float(np.dot(n, seg) / seg.sum())


def peak_near(h, nominal, tol):
    lo, hi = int(nominal - tol), int(nominal + tol) + 1
    return lo + int(np.argmax(np.abs(h[lo:hi])))


def main():
    ap = argparse.ArgumentParser(description="Hall allpass tap delays")
    ap.add_argument("src")
    ap.add_argument("our", nargs="?")
    ap.add_argument("--size", type=float, required=True, help="Size knob in percent")
    ap.add_argument("--lo", type=int, default=3)
    ap.add_argument("--hi", type=int, default=12)
    ap.add_argument("--tol", type=float, default=6.0)
    ap.add_argument("--dump", type=int, default=0, help="also print this many raw samples from two before the peak")
    a = ap.parse_args()
    try:
        sr, xs = wavfile.read(a.src)
        xo = wavfile.read(a.our)[1] if a.our else None
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    mul = 2.0 ** (5.0 * a.size / 100.0)
    for ch, name in ((0, "L"), (2, "R")):
        hs = xs[:, ch].astype(float)
        ho = xo[:, ch].astype(float) if xo is not None else None
        for t, base in enumerate(BASE[ch]):
            nom = base * sr * mul
            c = peak_near(hs, nom + 1.0, a.tol)
            ms = moment(hs, c, a.lo, a.hi)
            line = f"size {a.size:6.1f} {name}{t + 1} nominal {nom:10.3f} source {ms:10.3f}"
            if ho is not None:
                co = peak_near(ho, nom + 1.0, a.tol)
                mo = moment(ho, co, a.lo, a.hi)
                line += f" engine {mo:10.3f} engine-source {mo - ms:+7.3f}"
            print(line)
            if a.dump:
                print("    " + " ".join(f"{v:+.4f}" for v in hs[c - 2:c - 2 + a.dump]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
