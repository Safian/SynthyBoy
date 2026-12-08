#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Level difference per third-octave band between two captures over one time window (reference minus native, dB).

Usage: scripts/serum-band-diff.py REFERENCE.wav NATIVE.wav [--start 0.1] [--length 0.4] [--bands 100,200,400,800,1600,3200,6400,12800]
  --start / --length  window in seconds (the Hann-windowed mean-channel spectrum, power per band)
  --bands             band edges in Hz (octave bands between the edges); prints one line per band: edges, reference dB, native dB, difference
  Exit 1 when a file is unreadable.
"""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def spectrum(path, start, length):
    rate, x = wavfile.read(path)
    s = x.astype(np.float64)
    s = s.mean(axis=1) if s.ndim > 1 else s
    seg = s[int(start * rate):int((start + length) * rate)]
    seg = seg * np.hanning(len(seg))
    return rate, np.abs(np.fft.rfft(seg)) ** 2, np.fft.rfftfreq(len(seg), 1 / rate)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("reference")
    ap.add_argument("native")
    ap.add_argument("--start", type=float, default=0.1)
    ap.add_argument("--length", type=float, default=0.4)
    ap.add_argument("--bands", default="100,200,400,800,1600,3200,6400,12800")
    a = ap.parse_args()
    try:
        _, pr, fr = spectrum(a.reference, a.start, a.length)
        _, pn, fn = spectrum(a.native, a.start, a.length)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    edges = [float(v) for v in a.bands.split(",")]
    for lo, hi in zip(edges, edges[1:]):
        r = 10 * np.log10(pr[(fr >= lo) & (fr < hi)].sum() + 1e-18)
        n = 10 * np.log10(pn[(fn >= lo) & (fn < hi)].sum() + 1e-18)
        print(f"{lo:7.0f}-{hi:7.0f} Hz  ref {r:7.1f}  native {n:7.1f}  diff {r - n:+6.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
