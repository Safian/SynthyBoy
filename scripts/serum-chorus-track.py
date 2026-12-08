#!/usr/bin/env python3
# SynthyBoy - track the two swept taps of a chorus on a click train (Wiener deconvolution per click) and compare two captures tap by tap.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-chorus-track.py DRY.wav WET.wav [--first SEC] [--period SEC] [--win SEC] [--max-ms MS] [--channel left|right] [--series] [--vs OTHER.wav]

DRY is the capture of the click train with the stage off, WET the same clicks through the chorus (first click at --first seconds, then every --period). Every click window of --win
seconds is deconvolved by the dry click (Wiener) and the two delayed taps whose centre is nearest to the median centre of all clicks give the delays D1 < D2 (taps closer than
0.6 ms are one tap). Printed: the centre, the half distance range, and the sweep slope per tap (median step of the half distance over the clicks below 90 percent of its maximum).
--series prints every click. --vs OTHER.wav tracks a second capture of the same clicks (for example the engine render) and prints the mean and the rms of OTHER - WET for D1 and D2
(per quarter of the capture and in total). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    return rate, x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def click_taps(dry, wet, rate, hi):
    nfft = 1 << int(np.ceil(np.log2(len(dry) + len(wet))))
    d = np.fft.rfft(dry, nfft)
    w = np.fft.rfft(wet, nfft)
    h = np.fft.irfft(w * np.conj(d) / (np.abs(d) ** 2 + 0.002 * float(np.mean(np.abs(d) ** 2)) + 1e-30), nfft)[:hi]
    h[:int(0.0006 * rate)] = 0.0
    out = []
    for _ in range(4):
        k = int(np.argmax(np.abs(h)))
        if abs(h[k]) < 0.03:
            break
        out.append((1000.0 * k / rate, float(h[k])))
        h[max(0, k - 20):k + 21] = 0.0
    return out


def track(dry, wet, rate, ch, first, period, win, max_ms):
    w, hi = int(win * rate), int(max_ms * 0.001 * rate)
    cand, k = [], 0
    n = min(len(dry), len(wet))
    while int((first + k * period) * rate) + w <= n:
        s = int((first + k * period) * rate)
        cand.append((s, click_taps(dry[s:s + w, ch], wet[s:s + w, ch], rate, hi)))
        k += 1
    centre = float(np.median([0.5 * (p[0][0] + p[1][0]) for _, p in cand if len(p) >= 2]))
    rows = []
    for s, p in cand:
        best = None
        for i in range(len(p)):
            for j in range(i + 1, len(p)):
                e = abs(0.5 * (p[i][0] + p[j][0]) - centre)
                if best is None or e < best[0]:
                    best = (e, p[i][0], p[j][0])
        if best is not None:
            lo, hi2 = sorted((best[1], best[2]))
            rows.append((s / rate, lo, hi2))
    return np.array(rows)


def main():
    ap = argparse.ArgumentParser(description="track the two swept chorus taps on a click train")
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--first", type=float, default=0.05)
    ap.add_argument("--period", type=float, default=0.1)
    ap.add_argument("--win", type=float, default=0.06)
    ap.add_argument("--max-ms", type=float, default=75.0)
    ap.add_argument("--channel", default="left", choices=["left", "right"])
    ap.add_argument("--series", action="store_true")
    ap.add_argument("--vs", default="")
    a = ap.parse_args()
    try:
        rate, x = load(a.dry)
        _, y = load(a.wet)
        z = load(a.vs)[1] if a.vs else None
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ch = 0 if a.channel == "left" else 1
    t = track(x, y, rate, ch, a.first, a.period, a.win, a.max_ms)
    if len(t) < 3:
        print("too few clicks with two taps", file=sys.stderr)
        return 1
    half = 0.5 * (t[:, 2] - t[:, 1])
    if a.series:
        for row, hv in zip(t, half):
            print(f"{row[0]:6.2f} s  D1 {row[1]:6.2f}  D2 {row[2]:6.2f}  half distance {hv:6.2f}")
    steps = np.abs(np.diff(half)) / a.period
    free = steps[(half[:-1] < 0.9 * half.max()) & (half[1:] < 0.9 * half.max()) & (np.diff(t[:, 0]) < 1.5 * a.period)]
    print(f"{len(t)} clicks: centre median {np.median(0.5 * (t[:, 1] + t[:, 2])):.2f} ms, half distance max {half.max():.2f} ms, slope {float(np.median(free)):.3f} ms/s per tap ({len(free)} steps)")
    if z is not None:
        u = track(x, z, rate, ch, a.first, a.period, a.win, a.max_ms)
        common = np.intersect1d(np.round(t[:, 0] * 1000), np.round(u[:, 0] * 1000))
        i = np.isin(np.round(t[:, 0] * 1000), common)
        j = np.isin(np.round(u[:, 0] * 1000), common)
        diff = u[j][:, 1:3] - t[i][:, 1:3]
        q = np.array_split(np.arange(len(diff)), 4)
        for name, idx in [("all", np.arange(len(diff)))] + [(f"quarter {n + 1}", ix) for n, ix in enumerate(q)]:
            d = diff[idx]
            print(f"{name:9s} OTHER - WET  D1 mean {d[:, 0].mean():+.3f} rms {np.sqrt(np.mean(d[:, 0] ** 2)):.3f} ms   D2 mean {d[:, 1].mean():+.3f} rms {np.sqrt(np.mean(d[:, 1] ** 2)):.3f} ms")
    return 0


if __name__ == "__main__":
    sys.exit(main())
