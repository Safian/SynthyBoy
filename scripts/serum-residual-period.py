#!/usr/bin/env python3
# SynthyBoy - periodicity of the high-passed difference of two captures (a stepwise updated gain leaves bursts at the update rate).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-residual-period.py A.wav B.wav [--hp 7200] [--start 0] [--end 0] [--peaks 6] [--right]

The difference A - B (sample aligned, left channel unless --right) is high-passed (4th order Butterworth at --hp Hz), its squared envelope is analysed with an FFT between 20 Hz and
10 kHz and the --peaks strongest lines are printed (frequency, the period in samples at the file rate, the level relative to the mean of the envelope spectrum in dB). A line at
rate / N means that the difference is concentrated at a block of N samples. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy import signal
from scipy.io import wavfile


def load(path, right):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.ndim > 1:
        d = d[:, 1 if right else 0]
    return rate, d


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--hp", type=float, default=7200.0)
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--peaks", type=int, default=6)
    ap.add_argument("--right", action="store_true")
    a = ap.parse_args()
    try:
        rate, x = load(a.a, a.right)
        _, y = load(a.b, a.right)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    lo = int(a.start * rate)
    hi = n if a.end <= 0 else min(n, int(a.end * rate))
    d = (x[:n] - y[:n])[lo:hi]
    sos = signal.butter(4, a.hp, "highpass", fs=rate, output="sos")
    e = signal.sosfilt(sos, d) ** 2
    e = e - e.mean()
    spec = np.abs(np.fft.rfft(e * np.hanning(len(e))))
    f = np.fft.rfftfreq(len(e), 1.0 / rate)
    m = (f >= 20) & (f <= 10000)
    spec_m, f_m = spec[m], f[m]
    mean = spec_m.mean()
    order = np.argsort(spec_m)[::-1]
    shown = []
    for i in order:
        if any(abs(f_m[i] - s) < 8.0 for s in shown):
            continue
        shown.append(f_m[i])
        print(f"{f_m[i]:9.1f} Hz  period {rate / f_m[i]:8.2f} samples  {20 * np.log10(spec_m[i] / mean):6.1f} dB over the mean")
        if len(shown) >= a.peaks:
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
