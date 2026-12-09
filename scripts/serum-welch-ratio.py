#!/usr/bin/env python3
# SynthyBoy - Welch spectrum of one channel (left, right, mid, side) of two captures and their ratio per band.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-welch-ratio.py REF.wav OURS.wav [--chan side] [--start 1.0] [--length 6.0] [--seg 16384] [--lo 20] [--hi 2000] [--per-octave 6]

Averaged power spectrum (Welch, Hann, 50 % overlap) of the channel (left, right, mid = (L+R)/2, side = (L-R)/2) of both captures inside the window
and, per band of 1 / --per-octave octave between --lo and --hi, the level of each and ours minus reference in dB. Used to read a transfer
difference of a noise-driven module (a missing or extra high pass, a shelf) as a function of frequency. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import welch


def chan(path, which, t0, length):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    x = x[int(t0 * rate):int((t0 + length) * rate)]
    sig = {"left": x[:, 0], "right": x[:, 1], "mid": (x[:, 0] + x[:, 1]) / 2, "side": (x[:, 0] - x[:, 1]) / 2}[which]
    return rate, sig


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--chan", default="side", choices=["left", "right", "mid", "side"])
    ap.add_argument("--start", type=float, default=1.0)
    ap.add_argument("--length", type=float, default=6.0)
    ap.add_argument("--seg", type=int, default=16384)
    ap.add_argument("--lo", type=float, default=20.0)
    ap.add_argument("--hi", type=float, default=2000.0)
    ap.add_argument("--per-octave", type=int, default=6)
    a = ap.parse_args()
    try:
        r, s1 = chan(a.ref, a.chan, a.start, a.length)
        _, s2 = chan(a.ours, a.chan, a.start, a.length)
    except (OSError, ValueError, KeyError) as e:
        print(e, file=sys.stderr)
        return 1
    f, p1 = welch(s1, r, window="hann", nperseg=a.seg)
    _, p2 = welch(s2, r, window="hann", nperseg=a.seg)
    edge = a.lo
    step = 2.0 ** (1.0 / a.per_octave)
    while edge < a.hi:
        nxt = edge * step
        k = (f >= edge) & (f < nxt)
        if k.any():
            l1 = 10 * np.log10(np.sum(p1[k]) + 1e-30)
            l2 = 10 * np.log10(np.sum(p2[k]) + 1e-30)
            print(f"{edge:8.1f}-{nxt:8.1f} Hz  ref {l1:7.2f}  ours {l2:7.2f}  ours-ref {l2 - l1:+6.2f}")
        edge = nxt
    return 0


if __name__ == "__main__":
    sys.exit(main())
