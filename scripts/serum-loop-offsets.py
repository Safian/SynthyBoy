#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Start offset into a looping clip of every key of a one-note-per-segment render, against the first segment.

Usage: scripts/serum-loop-offsets.py WAV --keys 36,37,... [--first 0.1] [--spacing 4.0] [--length 3.0] [--loop 4.0] [--hop 0.005] [--channel mean]
  WAV holds one held note per key, the segment of key i starting at FIRST + i * SPACING and lasting LENGTH seconds. The level envelope (dB, HOP seconds) of segment i is
  matched against the first segment, looped with period LOOP seconds, at lags 0 .. LOOP; the lag with the smallest mean level difference is the start offset of that key
  into the first key's pattern (seconds and, at 120 BPM, beats). Prints `key lag_s lag_beats error_db`. Exit 0.
"""
import argparse

import numpy as np
from scipy.io import wavfile


def envelope(x: np.ndarray, sr: int, hop: float, t0: float, t1: float) -> np.ndarray:
    n = int(hop * sr)
    a = int(t0 * sr)
    b = int(t1 * sr)
    out = []
    for i in range(a, b - n, n):
        out.append(10 * np.log10(np.mean(x[i:i + n] ** 2) + 1e-12))
    return np.array(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wav")
    ap.add_argument("--keys", required=True)
    ap.add_argument("--first", type=float, default=0.1)
    ap.add_argument("--spacing", type=float, default=4.0)
    ap.add_argument("--length", type=float, default=3.0)
    ap.add_argument("--loop", type=float, default=4.0)
    ap.add_argument("--hop", type=float, default=0.005)
    a = ap.parse_args()
    sr, x = wavfile.read(a.wav)
    x = x.astype(np.float64)
    if x.dtype.kind == "i" or np.abs(x).max() > 4:
        x /= 32768.0
    if x.ndim > 1:
        x = x.mean(axis=1)
    keys = [int(k) for k in a.keys.split(",")]
    base0 = envelope(x, sr, a.hop, a.first, a.first + a.length)
    steps = int(a.loop / a.hop)
    for i, key in enumerate(keys):
        t0 = a.first + i * a.spacing
        seg = envelope(x, sr, a.hop, t0, t0 + a.length)
        m = len(seg)
        best = (1e9, 0)
        valid = len(base0)
        for lag in range(steps):
            pos = [(j + lag) % steps for j in range(m)]
            ok = [(j, p) for j, p in enumerate(pos) if p < valid]
            if len(ok) < 0.4 * m:
                continue
            err = float(np.mean([abs(max(seg[j], -80) - max(base0[p], -80)) for j, p in ok]))
            best = min(best, (err, lag))
        lag_s = best[1] * a.hop
        print(f"{key:4d} {lag_s:7.3f} s {lag_s * 2:6.2f} beats  err {best[0]:5.2f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
