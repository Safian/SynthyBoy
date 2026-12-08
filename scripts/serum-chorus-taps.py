#!/usr/bin/env python3
# SynthyBoy - list the tap delays a chorus gives to each impulse of an impulse-train capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-chorus-taps.py DRY.wav WET.wav [--window-ms 40] [--threshold 0.1] [--first 12]

DRY holds the impulse train (one click per note), WET the chorus output for the same notes. For every click of DRY the peaks of WET
within the window after it are printed per channel as (delay ms : height relative to the click), so the sweep of the tap delays
over the clicks can be compared between two captures.
"""
import argparse

import numpy as np
from scipy.io import wavfile


def to_float(a):
    return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)


def fit_triangle(clicks, mono, wet, rate, window, args):
    """Fit min + (max - min) * triangle(t / period + phase) to the first tap of every click, per channel."""
    from scipy.optimize import least_squares
    for ch, name in enumerate("LR"):
        times, delays = [], []
        for c in clicks:
            seg = np.abs(wet[c : c + window, ch]) / mono[c]
            taps = [j for j in range(1, len(seg) - 1) if seg[j] > args.threshold and seg[j] >= seg[j - 1] and seg[j] > seg[j + 1]]
            if taps:
                times.append(c / rate)
                delays.append(1000.0 * taps[0] / rate)
        t, d = np.array(times), np.array(delays)
        def tri(x):
            x = x - np.floor(x)
            return 1.0 - np.abs(2.0 * x - 1.0)
        best = None
        for period in np.arange(0.8, 4.0, 0.02):
            for phase in np.arange(0.0, 1.0, 0.05):
                fit = least_squares(lambda p: p[0] + (p[1] - p[0]) * tri(t / p[2] + p[3]) - d, [d.min(), d.max(), period, phase])
                if best is None or fit.cost < best.cost:
                    best = fit
        lo, hi, period, phase = best.x
        print(f"{name}: {len(t)} clicks, min {lo:.2f} ms, max {hi:.2f} ms, period {period:.3f} s (rate {1.0 / period:.3f} Hz), phase at t=0 {phase % 1.0:.3f}, rms {np.sqrt(2.0 * best.cost / len(t)):.3f} ms")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--window-ms", type=float, default=40.0)
    ap.add_argument("--threshold", type=float, default=0.1, help="peak height relative to the click height")
    ap.add_argument("--fit", action="store_true", help="fit a triangle sweep to the first tap of every click instead of listing")
    ap.add_argument("--first", type=int, default=12, help="number of clicks to print")
    args = ap.parse_args()
    rate, dry = wavfile.read(args.dry)
    _, wet = wavfile.read(args.wet)
    dry, wet = to_float(dry), to_float(wet)
    mono = np.abs(dry).max(axis=1)
    clicks = [i for i in range(1, len(mono) - 1) if mono[i] > 0.3 * mono.max() and mono[i] >= mono[i - 1] and mono[i] > mono[i + 1]]
    merged = []
    for i in clicks:
        if not merged or i - merged[-1] > rate * 0.01:
            merged.append(i)
    window = int(rate * args.window_ms * 0.001)
    if args.fit:
        fit_triangle(merged, mono, wet, rate, window, args)
        return
    for n, c in enumerate(merged[: args.first]):
        height = mono[c]
        parts = []
        for ch, name in enumerate("LR"):
            seg = np.abs(wet[c : c + window, ch]) / height
            taps = [(j, seg[j]) for j in range(1, len(seg) - 1) if seg[j] > args.threshold and seg[j] >= seg[j - 1] and seg[j] > seg[j + 1]]
            parts.append(name + " " + " ".join(f"{1000.0 * j / rate:.2f}:{h:.2f}" for j, h in taps[:4]))
        print(f"click {n} at {c / rate:.3f}s  " + "   ".join(parts))


if __name__ == "__main__":
    main()
