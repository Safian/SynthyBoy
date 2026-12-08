#!/usr/bin/env python3
# SynthyBoy - per click lag and correlation of two captures of a click train (source against engine), one line per click and a summary.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-click-compare.py REF.wav OTHER.wav [--first SEC] [--period SEC] [--len-ms MS] [--search-ms MS] [--quiet] [--taps DRY.wav] [--top N] [--eps E]

With --taps DRY.wav (the capture of the same clicks with the stage off) every click of REF and OTHER is deconvolved by the dry click (Wiener, eps relative) and the N strongest taps
(delay ms : gain, 0.05 ms resolution grouping) of the first 45 ms are printed per channel instead of the lag and correlation.
For every click (first at --first, then every --period) the window of --len-ms after it is cut from both captures; per channel the lag of OTHER behind REF (samples, parabolic
peak of the cross correlation within +- --search-ms) and the normalised correlation after that lag are printed, then the mean absolute lag and the mean correlation. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    return rate, x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def lag_corr(a, b, search):
    n = len(a)
    nfft = 1 << int(np.ceil(np.log2(2 * n)))
    c = np.fft.irfft(np.fft.rfft(b, nfft) * np.conj(np.fft.rfft(a, nfft)), nfft)
    c = np.concatenate([c[-search:], c[:search + 1]])
    k = int(np.argmax(c))
    frac = 0.0
    if 0 < k < len(c) - 1:
        d = c[k - 1] - 2 * c[k] + c[k + 1]
        frac = 0.5 * (c[k - 1] - c[k + 1]) / d if d != 0 else 0.0
    lag = k - search + frac
    na = float(np.sqrt(np.sum(a ** 2)) * np.sqrt(np.sum(b ** 2))) + 1e-30
    return lag, float(c[k]) / na


def top_taps(dry, wet, rate, eps, top, span):
    nfft = 1 << int(np.ceil(np.log2(len(dry) + len(wet))))
    D = np.fft.rfft(dry, nfft)
    W = np.fft.rfft(wet, nfft)
    h = np.fft.irfft(W * np.conj(D) / (np.abs(D) ** 2 + eps * float(np.mean(np.abs(D) ** 2))), nfft)[:span]
    out = []
    for _ in range(top):
        k = int(np.argmax(np.abs(h)))
        out.append((1000.0 * k / rate, float(h[k])))
        h[max(0, k - 12):k + 13] = 0.0
    return sorted(out)


def taps_mode(a, rate, d, x, y, w):
    span = int(0.045 * rate)
    tracks = {}
    k = 0
    while True:
        s = int((a.first + k * a.period) * rate)
        if s + w > min(len(x), len(y), len(d)):
            break
        cells = []
        for ch in range(2):
            for name, sig in (("src", x), ("our", y)):
                cand = [(ms, g) for ms, g in top_taps(d[s:s + w, ch], sig[s:s + w, ch], rate, a.eps, a.top + 2, span) if ms > 0.5]
                key = ("LR"[ch], name)
                prev = tracks.setdefault(key, [])
                if cand:
                    if prev:
                        cand.sort(key=lambda c: abs(c[0] - prev[-1]) - 40.0 * abs(c[1]))
                    else:
                        cand.sort(key=lambda c: -abs(c[1]))
                    prev.append(cand[0][0])
                else:
                    prev.append(float("nan"))
                cells.append(f"{key[0]} {name} {prev[-1]:6.2f}")
        if a.series:
            print(f"click {k:3d} " + " | ".join(cells))
        k += 1
    for key, tr in tracks.items():
        v = np.array(tr)
        dv = np.abs(np.diff(v))
        dv = dv[np.isfinite(dv)]
        good = dv[dv < 3.0 * np.median(dv) + 0.3] if len(dv) else dv
        print(f"{key[0]} {key[1]}: slope {np.mean(good) / a.period:.2f} ms/s (median step {np.median(dv):.2f} ms over {len(good)} of {len(dv)} steps), min {np.nanmin(v):.2f} max {np.nanmax(v):.2f} ms")
    return 0


def main():
    ap = argparse.ArgumentParser(description="per click lag and correlation of two click train captures")
    ap.add_argument("ref")
    ap.add_argument("other")
    ap.add_argument("--first", type=float, default=0.05)
    ap.add_argument("--period", type=float, default=0.5)
    ap.add_argument("--len-ms", type=float, default=60.0)
    ap.add_argument("--search-ms", type=float, default=3.0)
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--taps", default="")
    ap.add_argument("--series", action="store_true", help="with --taps print the tracked first delayed tap of every click")
    ap.add_argument("--top", type=int, default=5)
    ap.add_argument("--eps", type=float, default=0.002)
    a = ap.parse_args()
    try:
        rate, x = load(a.ref)
        _, y = load(a.other)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    w = int(a.len_ms * rate / 1000.0)
    search = int(a.search_ms * rate / 1000.0)
    if a.taps:
        _, d = load(a.taps)
        return taps_mode(a, rate, d, x, y, w)
    lags = [[], []]
    cors = [[], []]
    k = 0
    while True:
        s = int((a.first + k * a.period) * rate)
        if s + w + search > n:
            break
        row = []
        for ch in range(2):
            lag, c = lag_corr(x[s:s + w, ch], y[s:s + w, ch], search)
            lags[ch].append(lag)
            cors[ch].append(c)
            row.append(f"{'LR'[ch]} lag {lag:+7.2f} corr {c:+.3f}")
        if not a.quiet:
            print(f"click {k:2d} at {s / rate:6.3f} s  " + "   ".join(row))
        k += 1
    if k == 0:
        print("no click window fits", file=sys.stderr)
        return 1
    print(f"{k} clicks: L mean |lag| {np.mean(np.abs(lags[0])):.2f} samples corr {np.mean(cors[0]):.3f}   R mean |lag| {np.mean(np.abs(lags[1])):.2f} samples corr {np.mean(cors[1]):.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
