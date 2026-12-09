#!/usr/bin/env python3
# SynthyBoy - track the modulated delay of each first Hall allpass tap on a click train and fit a sine to it (rate, depth, phase).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-hall-modtrack.py DRY.wav WET.wav --size PERCENT [--first SEC] [--period SEC] [--count N] [--win SEC] [--series] [--fmin HZ] [--fmax HZ]

DRY is the capture of a click train with the Hall off, WET the same clicks through the Hall (Delay 0, so the response of one click is the cascade of the three allpasses per channel;
first click at --first seconds, default 0.1, then every --period seconds, default 0.1, --count clicks, default 76). Every click window of --win seconds (default 0.09) is
deconvolved by the dry click (Wiener) and the delay of the three first taps per channel is fitted (serum-hall-tapfit.py fit_tap, first order all-pass kernel). Per tap a sine
D0 + A sin (2 pi f t + p) is fitted by a scan of f between --fmin (0.1) and --fmax (6) Hz and a linear least squares; printed: D0, A (samples), f, phase p at t = 0 (radians,
t = time of the click in the capture), the rms residual. --series also prints the delays of every click. Exit 0; 1 on a bad file."""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

spec = importlib.util.spec_from_file_location("tapfit", Path(__file__).with_name("serum-hall-tapfit.py"))
tapfit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tapfit)


def sine_fit(t, d, fmin, fmax):
    best = None
    for f in np.arange(fmin, fmax, 0.005):
        m = np.stack([np.ones_like(t), np.sin(2 * np.pi * f * t), np.cos(2 * np.pi * f * t)], 1)
        c, *_ = np.linalg.lstsq(m, d, rcond=None)
        r = float(np.sum((m @ c - d) ** 2))
        if best is None or r < best[0]:
            best = (r, f, c)
    r, f, c = best
    amp = float(np.hypot(c[1], c[2]))
    phase = float(np.arctan2(c[2], c[1]))
    return float(c[0]), amp, float(f), phase, float(np.sqrt(r / len(t)))


def main():
    ap = argparse.ArgumentParser(description="track the modulated Hall allpass taps on a click train")
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--size", type=float, required=True)
    ap.add_argument("--first", type=float, default=0.1)
    ap.add_argument("--period", type=float, default=0.1)
    ap.add_argument("--count", type=int, default=76)
    ap.add_argument("--win", type=float, default=0.09)
    ap.add_argument("--series", action="store_true")
    ap.add_argument("--static", action="store_true", help="print the mean and the spread of every tap delay instead of a sine fit (Width 0)")
    ap.add_argument("--skip", type=int, default=4, help="first clicks left out of the sine fit")
    ap.add_argument("--span", type=float, default=40.0, help="search range of a tap delay around its nominal value (samples)")
    ap.add_argument("--fmin", type=float, default=0.1)
    ap.add_argument("--fmax", type=float, default=6.0)
    a = ap.parse_args()
    try:
        sr, dry = wavfile.read(a.dry)
        _, wet = wavfile.read(a.wet)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    dry = dry.astype(float)
    wet = wet.astype(float)
    n = int(a.win * sr)
    mul = 2.0 ** (5.0 * a.size / 100.0)
    series = {}
    times = []
    for i in range(a.count):
        t0 = a.first + i * a.period
        s = int((t0 - 0.004) * sr)
        times.append(t0)
        for ch, name in ((0, "L"), (1, "R")):
            x = dry[s:s + n, ch]
            y = wet[s:s + n, ch]
            nfft = 1 << int(np.ceil(np.log2(2 * n)))
            X, Y = np.fft.rfft(x, nfft), np.fft.rfft(y, nfft)
            h = np.fft.irfft(Y * np.conj(X) / (np.abs(X) ** 2 + 1e-3 * float(np.mean(np.abs(X) ** 2)) + 1e-30), nfft)[:n]
            for k, base in enumerate(tapfit.BASE[0 if ch == 0 else 2]):
                nom = base * sr * mul
                D, amp, rel = tapfit.fit_tap(h, nom, half=14, tol=a.span, span=a.span, step=a.span / 600.0)
                series.setdefault(f"{name}{k + 1}", []).append(D)
    t = np.array(times)
    for key in sorted(series, key=lambda s: (s[0], s[1])):
        d = np.array(series[key])
        if a.series:
            print(key, " ".join(f"{v:.2f}" for v in d))
        if a.static:
            print(f"{key} D {np.mean(d[a.skip:]):10.3f} spread {np.std(d[a.skip:]):6.3f}")
            continue
        d0, amp, f, ph, rms = sine_fit(t[a.skip:], d[a.skip:], a.fmin, a.fmax)
        print(f"{key} D0 {d0:9.3f} amplitude {amp:6.3f} rate {f:6.3f} Hz phase {ph:+6.3f} rad rms {rms:6.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
