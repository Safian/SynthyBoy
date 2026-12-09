#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Static transfer curve y (x) of an isolated unit from a slow ramp: the dry capture is x, the wet capture y, binned by x.

Usage: scripts/serum-transfer-curve.py DRY.wav WET.wav [--bins 41] [--start 0.5] [--end 0] [--channel L|R] [--lag-max 96] [--csv FILE] [--rate-hz R]
  A slow sawtooth (a note a few Hz) passes the unit at Wet 0 (DRY) and at Wet 100 (WET); both captures have the same timing. The wet signal is shifted by the lag (samples, within
  +-lag-max) that makes the curve single valued (smallest spread of y within an x bin), then y is averaged in --bins equal bins of x between the extremes of the dry capture.
  Prints `x y spread` per bin (spread = the standard deviation of y inside the bin: a hysteresis or a filter in the path shows there) and the lag; --csv writes the same. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path, channel):
    rate, a = wavfile.read(path)
    a = a.astype(np.float64) / (float(np.iinfo(a.dtype).max + 1) if a.dtype.kind == "i" else 1.0)
    a = a.reshape(-1, 1) if a.ndim == 1 else a
    return rate, a[:, 0 if channel == "L" else -1]


def curve(x, y, bins, lo, hi):
    edges = np.linspace(lo, hi, bins + 1)
    idx = np.clip(np.digitize(x, edges) - 1, 0, bins - 1)
    xs, ys, sp = np.zeros(bins), np.zeros(bins), np.zeros(bins)
    for b in range(bins):
        m = idx == b
        if m.sum() < 3:
            xs[b], ys[b], sp[b] = np.nan, np.nan, np.nan
            continue
        xs[b], ys[b], sp[b] = x[m].mean(), y[m].mean(), y[m].std()
    return xs, ys, sp


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--bins", type=int, default=41)
    ap.add_argument("--start", type=float, default=0.5)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--channel", default="L", choices=["L", "R"])
    ap.add_argument("--lag-max", type=int, default=96)
    ap.add_argument("--csv", default="")
    a = ap.parse_args()
    try:
        rate, x = load(a.dry, a.channel)
        _, y = load(a.wet, a.channel)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    s, e = int(a.start * rate), int((a.end if a.end > 0 else n / rate) * rate)
    s = max(s, a.lag_max)
    e = min(e, n - a.lag_max)
    lo, hi = float(np.percentile(x[s:e], 0.5)), float(np.percentile(x[s:e], 99.5))
    best = None
    for lag in range(-a.lag_max, a.lag_max + 1):
        xs, ys, sp = curve(x[s:e], y[s + lag:e + lag], a.bins, lo, hi)
        score = np.nanmean(sp)
        if best is None or score < best[0]:
            best = (score, lag, xs, ys, sp)
    _, lag, xs, ys, sp = best
    print(f"lag {lag} samples, mean spread {best[0]:.5f}")
    rows = [f"{xs[i]:.5f} {ys[i]:.5f} {sp[i]:.5f}" for i in range(a.bins) if not np.isnan(xs[i])]
    print("\n".join(rows))
    if a.csv:
        open(a.csv, "w").write("x,y,spread\n" + "\n".join(r.replace(" ", ",") for r in rows) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
