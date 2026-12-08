#!/usr/bin/env python3
# SynthyBoy - sub-sample lag of every strong tap of a reference impulse response against another impulse response (source against engine).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-taplags.py REF.wav OTHER.wav [--channel N] [--thresh A] [--max-ms T] [--half S] [--up K] [--top N] [--early N] [--centroid R]

The strongest taps of REF (channel --channel, default 0; absolute value at least --thresh, default 0.03, within --max-ms, default 600, at least 3 samples apart) are cut from REF
and OTHER (+- --half samples, default 10, the OTHER window moves with the lag) and the lag of OTHER behind REF is found by a K times (--up, default 16) interpolated cross
correlation. One line per tap in time order: time in ms, the sample index in REF, REF and OTHER peak value and the lag in samples (positive = OTHER later). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly


def lag_of(x, y, up):
    xu, yu = resample_poly(x, up, 1), resample_poly(y, up, 1)
    n = len(xu)
    nfft = 1 << int(np.ceil(np.log2(2 * n)))
    c = np.fft.irfft(np.fft.rfft(yu, nfft) * np.conj(np.fft.rfft(xu, nfft)), nfft)
    k = int(np.argmax(np.concatenate([c[-n // 2:], c[:n // 2 + 1]])))
    k = k - n // 2
    return k / up


def main():
    ap = argparse.ArgumentParser(description="sub-sample tap lags of two impulse responses")
    ap.add_argument("ref")
    ap.add_argument("other")
    ap.add_argument("--channel", type=int, default=0)
    ap.add_argument("--thresh", type=float, default=0.03)
    ap.add_argument("--max-ms", type=float, default=600.0)
    ap.add_argument("--half", type=int, default=10)
    ap.add_argument("--up", type=int, default=16)
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--centroid", type=int, default=3, help="half width in samples of the energy centroid printed next to the cross correlation lag")
    ap.add_argument("--early", type=int, default=0, help="take the first N taps above the threshold in time instead of the strongest")
    a = ap.parse_args()
    try:
        rate, x = wavfile.read(a.ref)
        _, y = wavfile.read(a.other)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    x = x[:, a.channel].astype(float)
    y = y[:, a.channel].astype(float)
    mag = np.abs(x[:int(a.max_ms * rate / 1000.0)]).copy()
    mag[:3] = 0.0
    taps = []
    if a.early:
        over = np.flatnonzero(mag >= a.thresh)
        for i in over:
            if len(taps) < a.early and (not taps or i - taps[-1] > 12) and mag[i] >= mag[max(0, i - 6):i + 7].max():
                taps.append(int(i))
    while not a.early and len(taps) < a.top:
        i = int(np.argmax(mag))
        if mag[i] < a.thresh:
            break
        taps.append(i)
        mag[max(0, i - 3):i + 4] = 0.0
    for i in sorted(taps):
        if i - a.half < 0 or i + a.half + 1 > len(x):
            continue
        w = x[i - a.half:i + a.half + 1]
        lg = lag_of(w, y[i - a.half:i + a.half + 1], a.up)
        j = i + int(round(lg))
        lg = int(round(lg)) + lag_of(w, y[j - a.half:j + a.half + 1], a.up) if j - a.half >= 0 and j + a.half + 1 <= len(y) else lg
        def cen(s, c, r=a.centroid):
            seg = s[c - r:c + r + 1] ** 2
            return c + float(np.dot(np.arange(-r, r + 1), seg) / (seg.sum() + 1e-30))
        co = cen(y, int(round(i + lg)))
        print(f"{1000.0 * i / rate:8.2f} ms [{i:6d}] ref {x[i]:+.4f} other {y[min(max(j, 0), len(y) - 1)]:+.4f} lag {lg:+.3f} centroid lag {co - cen(x, i):+.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
