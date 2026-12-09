#!/usr/bin/env python3
# SynthyBoy - mid and side level per time window (and per band) of an input, a source capture and our replay.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-stereo-windows.py IN.wav REF.wav OURS.wav [--start 0.2] [--length 1.0] [--step 1.5] [--count 7] [--bands 0,20000] [--lag N]

For every window (start + k * step, length seconds, Hann) the mid (L+R)/2 and side (L-R)/2 power in dB inside the band edges of --bands
(octave-wide intervals between consecutive edges) of the input, the source capture and our replay, and the side/mid ratio of each,
and ours minus source for side, mid and side/mid. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    return rate, x


def ms_power(x, rate, t0, length, lo, hi):
    seg = x[int(t0 * rate):int((t0 + length) * rate)]
    w = np.hanning(len(seg))
    m = np.fft.rfft((seg[:, 0] + seg[:, 1]) / 2 * w)
    s = np.fft.rfft((seg[:, 0] - seg[:, 1]) / 2 * w)
    f = np.fft.rfftfreq(len(seg), 1 / rate)
    k = (f >= lo) & (f < hi)
    pm = float(np.sum(np.abs(m[k]) ** 2)) + 1e-30
    ps = float(np.sum(np.abs(s[k]) ** 2)) + 1e-30
    return 10 * np.log10(pm), 10 * np.log10(ps)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inp")
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--length", type=float, default=1.0)
    ap.add_argument("--step", type=float, default=1.5)
    ap.add_argument("--count", type=int, default=7)
    ap.add_argument("--bands", default="0,20000")
    ap.add_argument("--summary", action="store_true", help="print only the rms of ours minus source (side, mid, side/mid) and the correlation of the side/mid series")
    a = ap.parse_args()
    try:
        r, xi = load(a.inp)
        _, xr = load(a.ref)
        _, xo = load(a.ours)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    edges = [float(v) for v in a.bands.split(",")]
    dd = []
    for k in range(a.count):
        t0 = a.start + k * a.step
        for lo, hi in zip(edges[:-1], edges[1:]):
            vals = [ms_power(x, r, t0, a.length, lo, hi) for x in (xi, xr, xo)]
            sm = [v[1] - v[0] for v in vals]
            dd.append((vals[2][1] - vals[1][1], vals[2][0] - vals[1][0], sm[2] - sm[1], sm[1], sm[2]))
            if a.summary:
                continue
            print(f"t {t0:5.2f} {lo:6.0f}-{hi:6.0f}  in M {vals[0][0]:6.1f} S {vals[0][1]:6.1f} S/M {sm[0]:+6.1f} | ref M {vals[1][0]:6.1f} S {vals[1][1]:6.1f} S/M {sm[1]:+6.1f}"
                  f" | ours M {vals[2][0]:6.1f} S {vals[2][1]:6.1f} S/M {sm[2]:+6.1f} | d M {vals[2][0] - vals[1][0]:+5.1f} S {vals[2][1] - vals[1][1]:+5.1f} S/M {sm[2] - sm[1]:+5.1f}")
    if a.summary and dd:
        arr = np.array(dd)
        rms = np.sqrt(np.mean(arr[:, :3] ** 2, axis=0))
        cor = float(np.corrcoef(arr[:, 3], arr[:, 4])[0, 1])
        print(f"rms S {rms[0]:.2f} M {rms[1]:.2f} S/M {rms[2]:.2f} corr {cor:+.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
