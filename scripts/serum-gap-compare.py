#!/usr/bin/env python3
# SynthyBoy - per click of a gap probe: how well one capture follows another (waveform difference and correlation), source against ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-gap-compare.py REF.wav OTHER.wav --notes NOTES [--win 0.3] [--pairs]

NOTES is the note list of the capture (note:velocity:start:length,...): only the start times are used. For every click the window of --win seconds from its start is cut from both
captures; printed per click: its time, the level of REF in the window (dBFS), the rms of REF - OTHER relative to REF (dB, a sample exact match reads very low, an unrelated signal about 0)
and the normalised correlation. With --pairs the clicks are taken two by two as a pair (first click, second click after a gap) and one line per pair prints the gap and the two differences
(a sweep or carrier that kept the same phase through the gap reads the same at both clicks of the source and of ours). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    return rate, (x if x.ndim == 2 else np.stack([x, x], axis=1))


def window(rate, ref, other, t, win):
    a = int(t * rate)
    r, o = ref[a:a + int(win * rate)], other[a:a + int(win * rate)]
    n = min(len(r), len(o))
    r, o = r[:n], o[:n]
    level = 10 * np.log10(np.mean(r ** 2) + 1e-30)
    rel = 10 * np.log10(np.mean((r - o) ** 2) / (np.mean(r ** 2) + 1e-30) + 1e-30)
    corr = float(np.sum(r * o) / (np.sqrt(np.sum(r ** 2) * np.sum(o ** 2)) + 1e-30))
    return level, rel, corr


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref")
    ap.add_argument("other")
    ap.add_argument("--notes", required=True)
    ap.add_argument("--win", type=float, default=0.3)
    ap.add_argument("--pairs", action="store_true")
    a = ap.parse_args()
    try:
        rate, ref = load(a.ref)
        rate2, other = load(a.other)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    times = [float(n.split(":")[2]) for n in a.notes.split(",")]
    rows = [window(rate, ref, other, t, a.win) for t in times]
    if a.pairs:
        for k in range(0, len(times) - 1, 2):
            print(f"gap {times[k + 1] - times[k]:5.2f} s  first {rows[k][1]:+6.1f} dB corr {rows[k][2]:+.3f}   second {rows[k + 1][1]:+6.1f} dB corr {rows[k + 1][2]:+.3f}")
    else:
        for t, (level, rel, corr) in zip(times, rows):
            print(f"t {t:7.3f}  ref {level:7.1f} dBFS  diff {rel:+6.1f} dB  corr {corr:+.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
