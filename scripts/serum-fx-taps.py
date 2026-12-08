#!/usr/bin/env python3
# SynthyBoy - decompose a stereo FX output of a periodic probe into delay taps (delay, gain) per channel with a non-negative fit of the transfer function.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-fx-taps.py DRY.wav WET.wav [--f0 261.63] [--at 0.4,0.8] [--win-ms 100] [--max-ms 12] [--step-ms 0.02] [--fmax 9000] [--peaks 8]
       serum-fx-taps.py DRY.wav WET.wav --track [--hop-ms 100]

DRY is a periodic probe (a sustained note, fundamental --f0) and WET the output of the unit for the same note. For every analysis window the
complex gain H(k f0) = FFT(wet) / FFT(dry) at the harmonics k f0 up to --fmax is fitted per channel with a sum of delayed non-negative gains
sum_v g_v exp(-j 2 pi k f0 d_v) on a delay grid (non-negative least squares) and the largest taps are printed as delay ms : gain. Taps closer
than the bandwidth resolution (about 1 / fmax) merge. Both channels use the same grid, so a voice pan shows as the gain ratio of the L and R
tap at one delay. With --track one line per window prints the L and R tap lists with the same delays on one line (tap delay, gL, gR).
"""
import argparse

import numpy as np
from scipy.io import wavfile
from scipy.optimize import nnls


def read(path):
    rate, raw = wavfile.read(path)
    a = raw.astype(float) / (1 << (raw.dtype.itemsize * 8 - 1)) if np.issubdtype(raw.dtype, np.integer) else raw.astype(float)
    if a.ndim == 1:
        a = np.stack([a, a], 1)
    return rate, a


def harmonic_gain(sig_dry, sig_wet, rate, f0, kmax, win):
    n = len(sig_dry)
    t = np.arange(n) / rate
    out = np.zeros(kmax, complex)
    w = np.hanning(n)
    for k in range(1, kmax + 1):
        e = np.exp(-2j * np.pi * k * f0 * t) * w
        out[k - 1] = np.dot(sig_wet, e) / np.dot(sig_dry, e)
    return out


def fit_taps(h, f0, grid_ms, bw_taps):
    k = np.arange(1, len(h) + 1)
    w = 2 * np.pi * k * f0
    cols = np.exp(-1j * np.outer(w, grid_ms * 1e-3))
    a = np.vstack([cols.real, cols.imag])
    b = np.concatenate([h.real, h.imag])
    g, _ = nnls(a, b, maxiter=20000)
    return g


def merge_peaks(grid, g, res_ms, count):
    order = np.argsort(g)[::-1]
    taps = []
    for i in order:
        if g[i] < 0.02:
            break
        if any(abs(grid[i] - d) < res_ms for d, _ in taps):
            continue
        # gain of the cluster around the peak
        sel = np.abs(grid - grid[i]) < res_ms
        taps.append((float(np.sum(grid[sel] * g[sel]) / np.sum(g[sel])), float(np.sum(g[sel]))))
        if len(taps) >= count:
            break
    return sorted(taps)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--f0", type=float, default=261.6256)
    ap.add_argument("--at", default="0.4,0.8")
    ap.add_argument("--win-ms", type=float, default=100.0)
    ap.add_argument("--max-ms", type=float, default=12.0)
    ap.add_argument("--step-ms", type=float, default=0.02)
    ap.add_argument("--fmax", type=float, default=9000.0)
    ap.add_argument("--peaks", type=int, default=8)
    ap.add_argument("--track", action="store_true")
    ap.add_argument("--main", action="store_true", help="print only the strongest tap later than 1 ms per channel (delay ms, gain) per window")
    ap.add_argument("--hop-ms", type=float, default=100.0)
    ap.add_argument("--from", dest="t0", type=float, default=0.25)
    ap.add_argument("--to", dest="t1", type=float, default=1.2)
    args = ap.parse_args()
    rate, dry = read(args.dry)
    _, wet = read(args.wet)
    kmax = int(args.fmax // args.f0)
    grid = np.arange(0.0, args.max_ms, args.step_ms)
    res = 1000.0 / args.fmax
    n = int(rate * args.win_ms * 1e-3)
    starts = [int(float(x) * rate) for x in args.at.split(",")] if not args.track else \
        list(range(int(args.t0 * rate), int(args.t1 * rate) - n, int(args.hop_ms * 1e-3 * rate)))
    for s in starts:
        d = dry[s : s + n, 0]
        taps = []
        for ch in (0, 1):
            h = harmonic_gain(d, wet[s : s + n, ch], rate, args.f0, kmax, n)
            g = fit_taps(h, args.f0, grid, 0)
            taps.append(merge_peaks(grid, g, res, args.peaks))
        if args.main:
            best = []
            for ch in (0, 1):
                late = [t for t in taps[ch] if t[0] > 1.0]
                best.append(max(late, key=lambda t: t[1]) if late else (0.0, 0.0))
            print(f"t={s / rate:5.2f}s  L {best[0][0]:6.2f}ms {best[0][1]:4.2f}   R {best[1][0]:6.2f}ms {best[1][1]:4.2f}")
        elif taps:
            # pair the taps of both channels by delay
            used = set()
            rows = []
            for dl, gl in taps[0]:
                j = min(range(len(taps[1])), key=lambda i: abs(taps[1][i][0] - dl)) if taps[1] else -1
                if j >= 0 and abs(taps[1][j][0] - dl) < 1.5 * res and j not in used:
                    used.add(j)
                    rows.append((0.5 * (dl + taps[1][j][0]), gl, taps[1][j][1]))
                else:
                    rows.append((dl, gl, 0.0))
            rows += [(taps[1][i][0], 0.0, taps[1][i][1]) for i in range(len(taps[1])) if i not in used]
            rows.sort()
            print(f"t={s / rate:5.2f}s  " + "  ".join(f"{d:5.2f}ms:{gl:4.2f}/{gr:4.2f}" for d, gl, gr in rows))


if __name__ == "__main__":
    main()
