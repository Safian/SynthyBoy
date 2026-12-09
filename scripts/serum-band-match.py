#!/usr/bin/env python3
# SynthyBoy - which of several candidate captures has the band spectrum of a reference capture (rms of the third-octave band differences).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-band-match.py REF.wav CAND.wav [CAND.wav ...] [--start 1.5] [--length 3] [--lo 12] [--hi 8000]

The Hann-windowed mid-channel power spectrum of the window is summed per third-octave band between --lo and --hi Hz for REF and every candidate; for each candidate the rms (dB) of
the band differences (candidate - REF) and the mean difference are printed, and the candidate with the smallest rms last. A noise probe makes a filter response comparable this way.
Exit 0; 1 on an unreadable file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def bands(path, start, length, lo, hi):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    if x.ndim > 1:
        x = x.mean(axis=1)
    seg = x[int(start * rate):int((start + length) * rate)]
    seg = seg * np.hanning(len(seg))
    p = np.abs(np.fft.rfft(seg)) ** 2
    f = np.fft.rfftfreq(len(seg), 1.0 / rate)
    edges = []
    e = lo
    while e < hi:
        edges.append(e)
        e *= 2 ** (1 / 3)
    out = []
    for a, b in zip(edges[:-1], edges[1:]):
        m = (f >= a) & (f < b)
        out.append(10 * np.log10(max(p[m].sum(), 1e-30)))
    return np.array(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ref")
    ap.add_argument("cands", nargs="+")
    ap.add_argument("--start", type=float, default=1.5)
    ap.add_argument("--length", type=float, default=3.0)
    ap.add_argument("--lo", type=float, default=12.0)
    ap.add_argument("--hi", type=float, default=8000.0)
    a = ap.parse_args()
    try:
        r = bands(a.ref, a.start, a.length, a.lo, a.hi)
        best = None
        for c in a.cands:
            d = bands(c, a.start, a.length, a.lo, a.hi) - r
            rms = float(np.sqrt(np.mean(d ** 2)))
            print(f"{c.rsplit('/', 1)[-1]:24s} rms {rms:6.2f} dB  mean {d.mean():+6.2f} dB")
            if best is None or rms < best[0]:
                best = (rms, c)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    print(f"best {best[1].rsplit('/', 1)[-1]} (rms {best[0]:.2f} dB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
