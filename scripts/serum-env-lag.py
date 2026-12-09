#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Lag between the level envelopes of a reference and a native render (the phase error of a periodic modulation).

Usage: scripts/serum-env-lag.py CASE_DIR... [--from SEC] [--to SEC] [--win-ms 5] [--max-lag-ms 120]
  Per CASE_DIR (reference.wav and native.wav): the mono rms level in dB over windows of --win-ms between --from and --to, the mean removed, and the cross-correlation
  of the two series for lags of +-max-lag-ms. Prints the lag (ms; positive = the native modulation is late) the correlation at that lag and at lag 0, the swing (standard deviation, dB) of both series and the rms difference. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def level(path, a):
    sr, y = wavfile.read(path)
    y = y.astype(np.float64)
    if y.ndim > 1:
        y = y.mean(axis=1)
    if y.dtype.kind == "i" or np.abs(y).max() > 4:
        y = y / 32768.0
    w = int(sr * a.win_ms / 1000)
    i0, i1 = int(a.t0 * sr), int(a.t1 * sr)
    n = (i1 - i0) // w
    seg = y[i0:i0 + n * w].reshape(n, w)
    db = 10 * np.log10(np.maximum((seg ** 2).mean(axis=1), 1e-20))
    return db - db.mean()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cases", nargs="+", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=3.1)
    ap.add_argument("--to", dest="t1", type=float, default=4.6)
    ap.add_argument("--win-ms", type=float, default=5.0)
    ap.add_argument("--max-lag-ms", type=float, default=120.0)
    a = ap.parse_args()
    k = int(a.max_lag_ms / a.win_ms)
    for c in a.cases:
        r, n = level(c / "reference.wav", a), level(c / "native.wav", a)
        m = min(len(r), len(n))
        r, n = r[:m], n[:m]
        best = (-2.0, 0)
        corr = {}
        for lag in range(-k, k + 1):
            # the native series shifted by lag windows: n[i + lag] against r[i]
            lo, hi = max(0, -lag), min(m, m - lag)
            cc = float(np.corrcoef(r[lo:hi], n[lo + lag:hi + lag])[0, 1])
            corr[lag] = cc
            if cc > best[0]:
                best = (cc, lag)
        print(f"{c.name}: lag {best[1] * a.win_ms:+.1f} ms (corr {best[0]:.3f}), corr at 0 {corr[0]:.3f}, level swing (std dB) reference {r.std():.2f} native {n.std():.2f}, rms difference {np.sqrt(np.mean((r - n) ** 2)):.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
