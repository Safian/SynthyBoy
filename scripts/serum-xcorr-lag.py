#!/usr/bin/env python3
# SynthyBoy - lag, gain and residual of two captures per window (sample-exact alignment check of a stage).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-xcorr-lag.py REF.wav OURS.wav [--win 0.25] [--start 0] [--end 0] [--max-lag 400] [--band LO:HI]

Per window and channel: the integer lag of OURS against REF that maximises the normalised cross correlation (positive = OURS later), that correlation, the least-squares gain of
OURS (dB) at that lag and the residual rms of REF - gain * shifted OURS relative to the REF rms (dB; a sample-exact match reads very low, unrelated signals about 0 dB).
--band limits both signals to a zero-phase Butterworth band-pass first. Windows below -80 dB of the REF peak are skipped. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt


def load(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4.0:
        d /= 32768.0
    return rate, (d if d.ndim == 2 else np.stack([d, d], 1))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--win", type=float, default=0.25)
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--max-lag", type=int, default=400)
    ap.add_argument("--band", default="")
    a = ap.parse_args()
    rate, r = load(a.ref)
    rate2, o = load(a.ours)
    if rate != rate2:
        print("sample rates differ", file=sys.stderr)
        return 1
    n = min(len(r), len(o))
    r, o = r[:n], o[:n]
    if a.band:
        lo, hi = (float(x) for x in a.band.split(":"))
        sos = butter(4, [lo, hi], btype="band", fs=rate, output="sos")
        r, o = sosfiltfilt(sos, r, axis=0), sosfiltfilt(sos, o, axis=0)
    end = int((a.end or n / rate) * rate)
    w = int(a.win * rate)
    peak = np.abs(r).max()
    m = a.max_lag
    for s in range(int(a.start * rate), end - w + 1, w):
        row = []
        for ch in range(2):
            x = r[s:s + w, ch]
            if np.sqrt(np.mean(x * x)) < peak * 1e-4:
                row.append("   skipped")
                continue
            best = (-2.0, 0)
            ypad = o[max(0, s - m):s + w + m, ch]
            off = s - max(0, s - m)
            for lag in range(-m, m + 1):
                lo_i = off + lag
                if lo_i < 0 or lo_i + w > len(ypad):
                    continue
                y = ypad[lo_i:lo_i + w]
                d = np.sqrt(np.dot(x, x) * np.dot(y, y))
                c = np.dot(x, y) / d if d > 0 else 0.0
                if c > best[0]:
                    best = (c, lag)
            c, lag = best
            y = ypad[off + lag:off + lag + w]
            g = np.dot(x, y) / max(np.dot(y, y), 1e-30)
            res = 20 * np.log10(max(np.sqrt(np.mean((x - g * y) ** 2)), 1e-12) / np.sqrt(np.mean(x * x)))
            row.append(f"lag {lag:+5d} corr {c:6.3f} gain {20 * np.log10(max(g, 1e-9)):+6.2f} dB res {res:+7.2f} dB")
        print(f"{s / rate:6.3f}  L {row[0]} | R {row[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
