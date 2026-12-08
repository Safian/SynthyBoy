#!/usr/bin/env python3
# SynthyBoy - list the tap delays a chorus gives to each impulse of an impulse-train capture, or score one capture against another.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-chorus-taps.py DRY.wav WET.wav [--window-ms 40] [--threshold 0.1] [--first 12]
       serum-chorus-taps.py DRY.wav REF.wav --vs OTHER.wav [--skip 1] [--first 40] [--fit]

DRY holds the impulse train (one click per note), WET the chorus output for the same notes. For every click of DRY the peaks of WET
within the window after it are printed per channel as (delay ms : height relative to the click), so the sweep of the tap delays
over the clicks can be compared between two captures. With --vs the first peak of every click (per channel) of REF and OTHER is
compared instead: the rms and the mean signed difference in ms over the clicks after the first --skip ones (a positive mean means
OTHER has the larger delays) and the rms of the click to click steps of both (the sweep slope).
"""
import argparse

import numpy as np
from scipy.io import wavfile


def to_float(a):
    return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)


def find_clicks(dry, rate):
    mono = np.abs(dry).max(axis=1)
    clicks = [i for i in range(1, len(mono) - 1) if mono[i] > 0.3 * mono.max() and mono[i] >= mono[i - 1] and mono[i] > mono[i + 1]]
    merged = []
    for i in clicks:
        if not merged or i - merged[-1] > rate * 0.01:
            merged.append(i)
    return merged, mono


def peaks(wet, c, ch, window, height, threshold):
    seg = np.abs(wet[c : c + window, ch]) / height
    return [(j, seg[j]) for j in range(1, len(seg) - 1) if seg[j] > threshold and seg[j] >= seg[j - 1] and seg[j] > seg[j + 1]]


def first_taps_ms(wet, clicks, mono, rate, window, threshold, ch):
    out = []
    for c in clicks:
        taps = peaks(wet, c, ch, window, mono[c], threshold)
        out.append(1000.0 * taps[0][0] / rate if taps else np.nan)
    return np.array(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--window-ms", type=float, default=40.0)
    ap.add_argument("--threshold", type=float, default=0.1, help="peak height relative to the click height")
    ap.add_argument("--first", type=int, default=12, help="number of clicks to print / compare")
    ap.add_argument("--vs", help="second wet capture: print the first tap difference of WET and this file")
    ap.add_argument("--fit", action="store_true", help="with --vs: fit the difference as a constant plus a time shift of the sweep (difference = a + b * slope of REF per click): the constant is a tap offset, b x the click spacing the sweep shift")
    ap.add_argument("--skip", type=int, default=1, help="with --vs: leave out this many first clicks (the source treats the first one differently)")
    args = ap.parse_args()
    rate, dry = wavfile.read(args.dry)
    _, wet = wavfile.read(args.wet)
    dry, wet = to_float(dry), to_float(wet)
    merged, mono = find_clicks(dry, rate)
    window = int(rate * args.window_ms * 0.001)
    if args.vs:
        _, other = wavfile.read(args.vs)
        other = to_float(other)
        clicks = merged[args.skip : args.first]
        for ch, name in enumerate("LR"):
            a = first_taps_ms(wet, clicks, mono, rate, window, args.threshold, ch)
            b = first_taps_ms(other, clicks, mono, rate, window, args.threshold, ch)
            d = b - a
            ok = ~np.isnan(d)
            sa, sb = np.diff(a), np.diff(b)
            print(f"{name}: {ok.sum()} clicks, rms {np.sqrt(np.mean(d[ok] ** 2)):.3f} ms, mean {np.mean(d[ok]):+.3f} ms, step rms ref {np.sqrt(np.nanmean(sa ** 2)):.3f} other {np.sqrt(np.nanmean(sb ** 2)):.3f}")
            if args.fit and ok.sum() > 3:
                slope = np.gradient(a)
                good = ok & ~np.isnan(slope)
                mat = np.stack([np.ones(good.sum()), slope[good]], axis=1)
                coef, *_ = np.linalg.lstsq(mat, d[good], rcond=None)
                res = d[good] - mat @ coef
                spacing = 1000.0 * float(np.mean(np.diff(clicks))) / rate
                print(f"   fit: constant {coef[0]:+.3f} ms, sweep shift {coef[1] * spacing:+.2f} ms (OTHER later when positive), residual rms {np.sqrt(np.mean(res ** 2)):.3f} ms")
        return
    for n, c in enumerate(merged[: args.first]):
        parts = []
        for ch, name in enumerate("LR"):
            taps = peaks(wet, c, ch, window, mono[c], args.threshold)
            parts.append(name + " " + " ".join(f"{1000.0 * j / rate:.2f}:{h:.2f}" for j, h in taps[:4]))
        print(f"click {n} at {c / rate:.3f}s  " + "   ".join(parts))


if __name__ == "__main__":
    main()
