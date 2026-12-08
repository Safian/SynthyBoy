#!/usr/bin/env python3
# SynthyBoy - fractional delay of isolated impulse response taps from the two strongest neighbouring samples (linear interpolation reading), against nominal delays.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-fraction.py IR.wav --channel N --nominal S1,S2,... [--tol SAMPLES] [--sr HZ]

IR.wav is an extracted impulse response (serum-ir-extract.py extract). For every nominal delay S (samples, fractional) the strongest sample within --tol (default 3) samples is
found, the stronger of its two neighbours is paired with it and the delay is estimated as n0 + w1 / (w0 + w1) (w0, w1 the absolute values of the sample pair, n0 the earlier sample).
Printed per nominal delay: the pair index, both values, the estimate and estimate - nominal. A constant estimate - nominal over delays and sizes means a fixed latency on top of
a nominal law. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description="fractional tap delays of an impulse response")
    ap.add_argument("ir")
    ap.add_argument("--channel", type=int, default=0)
    ap.add_argument("--nominal", required=True)
    ap.add_argument("--tol", type=float, default=3.0)
    a = ap.parse_args()
    try:
        _, x = wavfile.read(a.ir)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    h = x[:, a.channel].astype(float)
    for tok in a.nominal.split(","):
        nom = float(tok)
        lo, hi = int(nom - a.tol), int(nom + a.tol) + 1
        i = lo + int(np.argmax(np.abs(h[lo:hi])))
        j = i + 1 if abs(h[i + 1]) >= abs(h[i - 1]) else i - 1
        n0 = min(i, j)
        w0, w1 = abs(h[n0]), abs(h[n0 + 1])
        est = n0 + w1 / (w0 + w1)
        print(f"nominal {nom:9.2f}  pair {n0}/{n0 + 1} values {h[n0]:+.4f} {h[n0 + 1]:+.4f}  estimate {est:9.3f}  estimate - nominal {est - nom:+.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
