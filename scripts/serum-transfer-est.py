#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Complex transfer function between two captures of the same source (cross spectrum of the wet render with the dry render), gain and phase per band.

Usage: scripts/serum-transfer-est.py DRY.wav WET.wav [--start 1.0] [--length 0.5] [--bands 100,200,...] [--delay-samples N] [--channel m|0|1]
  The renders must have been made with the same source signal (a filter on / off pair of one engine). H(f) = sum (W D*) / sum (D D*) over the Hann windowed
  mean channel, averaged per band (power weighted); prints `lo-hi Hz  gain dB  phase deg` (phase with --delay-samples N removed: a pure delay of N samples
  at 48 kHz added back, so a latency shows as a flat phase). Exit 1 when a file is unreadable.
"""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path, channel="m"):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1) if channel == "m" else x[:, int(channel)]
    return rate, x


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--start", type=float, default=1.0)
    ap.add_argument("--length", type=float, default=0.5)
    ap.add_argument("--bands", default="1000,2000,3000,4000,5000,6000,7000,8000,9000,10000,12000,14000,16000,20000")
    ap.add_argument("--channel", default="m", help="m (mean), 0 or 1")
    ap.add_argument("--delay-samples", type=float, default=0.0)
    a = ap.parse_args()
    ra, d = load(a.dry, a.channel)
    rb, w = load(a.wet, a.channel)
    i0, n = int(a.start * ra), int(a.length * ra)
    win = np.hanning(n)
    dd = np.fft.rfft(d[i0:i0 + n] * win)
    ww = np.fft.rfft(w[i0:i0 + n] * win)
    f = np.fft.rfftfreq(n, 1.0 / ra)
    edges = [float(v) for v in a.bands.split(",")]
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (f >= lo) & (f < hi)
        if not m.any():
            continue
        h = np.sum(ww[m] * np.conj(dd[m])) / np.sum(np.abs(dd[m]) ** 2)
        ph = np.angle(h) + 2 * np.pi * np.mean(f[m]) * a.delay_samples / ra
        print(f"{lo:7.0f}-{hi:7.0f} Hz  {20 * np.log10(abs(h)):+7.2f} dB  {np.degrees(np.angle(np.exp(1j * ph))):+8.1f} deg")
    return 0


if __name__ == "__main__":
    sys.exit(main())
