#!/usr/bin/env python3
# SynthyBoy - waveform difference of two captures per window relative to the reference level (a sample-exact match reads very low, an unrelated signal reads about 0 dB).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-diff-series.py REF.wav OURS.wav [--win-ms 100] [--band LO:HI] [--start 0] [--end 0] [--min-db -60] [--summary]

Per window the reference level (dB, both channels) and the rms of REF - OURS relative to the reference rms (dB); windows below --min-db of the reference are skipped. --summary prints only
the mean of the relative difference over the printed windows. --band limits both signals to a band with a zero-phase Butterworth band-pass first. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt


def load(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4.0:
        d = d / 32768.0
    return rate, d


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--win-ms", type=float, default=100.0)
    ap.add_argument("--band", default="")
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--min-db", type=float, default=-60.0)
    ap.add_argument("--summary", action="store_true")
    a = ap.parse_args()
    try:
        rate, x = load(a.ref)
        _, y = load(a.ours)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    x, y = x[:n], y[:n]
    if a.band:
        lo, hi = (float(v) for v in a.band.split(":"))
        sos = butter(4, [lo, min(hi, rate * 0.49)], btype="band", fs=rate, output="sos")
        x, y = sosfiltfilt(sos, x, axis=0), sosfiltfilt(sos, y, axis=0)
    w = max(int(a.win_ms * 0.001 * rate), 1)
    end = int((a.end if a.end > 0 else n / rate) * rate)
    rows = []
    for i in range(int(a.start * rate), min(end, n) - w, w):
        r = np.sqrt(np.mean(x[i:i + w] ** 2))
        d = np.sqrt(np.mean((x[i:i + w] - y[i:i + w]) ** 2))
        lr = 20 * np.log10(max(r, 1e-12))
        if lr >= a.min_db:
            rows.append((i / rate, lr, 20 * np.log10(max(d, 1e-12) / r)))
    if a.summary:
        print(f"{np.mean([r[2] for r in rows]):+.2f} dB over {len(rows)} windows" if rows else "no window above the minimum level")
    else:
        for t, lr, rel in rows:
            print(f"{t:6.3f}  {lr:+7.2f}  {rel:+7.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
