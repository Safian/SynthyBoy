#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Waveform correlation and lag of two captures (reference against native), per time window.

Usage: scripts/serum-wav-xcorr.py REF.wav NATIVE.wav [--from 0.5] [--to 2.0] [--win-ms 200] [--max-lag 64]
  Mean channel of both files, windows of --win-ms from --from to --to; per window prints the normalised correlation at lag 0, the best lag in samples within +-max-lag
  (positive: native later than the reference), the correlation at that lag and the rms ratio native / reference. A waveform that agrees in magnitude but not in phase shows a
  low correlation at lag 0 with a high rms ratio near 1. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def mono(path: Path) -> tuple[np.ndarray, int]:
    rate, data = wavfile.read(path)
    data = data.astype(np.float64)
    if data.dtype.kind == "i" or np.abs(data).max() > 4.0:
        data /= 32768.0
    return (data.mean(axis=1) if data.ndim == 2 else data), rate


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ref", type=Path)
    ap.add_argument("native", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.5)
    ap.add_argument("--to", dest="t1", type=float, default=2.0)
    ap.add_argument("--win-ms", type=float, default=200.0)
    ap.add_argument("--max-lag", type=int, default=64)
    a = ap.parse_args()
    r, rate = mono(a.ref)
    n, rate2 = mono(a.native)
    if rate != rate2:
        print("sample rates differ", file=sys.stderr)
        return 1
    win = int(a.win_ms * 1e-3 * rate)
    start = int(a.t0 * rate)
    while start + win + a.max_lag < min(len(r), len(n)) and start < a.t1 * rate:
        x = r[start:start + win]
        best = (0.0, -1.0)
        for lag in range(-a.max_lag, a.max_lag + 1):
            y = n[start + lag:start + lag + win]
            d = np.linalg.norm(x) * np.linalg.norm(y)
            c = float(np.dot(x, y) / d) if d > 0 else 0.0
            if lag == 0:
                c0 = c
            if c > best[1]:
                best = (lag, c)
        ratio = np.linalg.norm(n[start:start + win]) / max(np.linalg.norm(x), 1e-12)
        print(f"{start / rate:6.3f}  corr0 {c0:6.3f}  best lag {best[0]:4d}  corr {best[1]:6.3f}  rms ratio {ratio:6.3f}")
        start += win
    return 0


if __name__ == "__main__":
    sys.exit(main())
