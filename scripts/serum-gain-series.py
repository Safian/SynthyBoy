#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Amplitude gain of a modulated capture over an unmodulated one, as a time series (linear ratio of the windowed rms of the mean channel).

Usage: scripts/serum-gain-series.py PLAIN.wav MODULATED.wav [MODULATED2.wav ...] [--win-ms 20] [--from 0.1] [--to 3.5] [--step-ms 20]
  One line per window: time after the start of the files, then the gain of every modulated file. The gain is rms(modulated) / rms(plain) over the same Hann-free window of
  --win-ms; the plain capture must hold the same note and carry no modulation. Exit 0 / 1 (unreadable file).
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def load(path: Path) -> np.ndarray:
    sr, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.dtype.kind == "i" or np.abs(d).max() > 4:
        d /= 32768.0
    return (d.mean(axis=1) if d.ndim > 1 else d), sr


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("plain", type=Path)
    ap.add_argument("modulated", type=Path, nargs="+")
    ap.add_argument("--win-ms", type=float, default=20.0)
    ap.add_argument("--from", dest="t0", type=float, default=0.1)
    ap.add_argument("--to", dest="t1", type=float, default=3.5)
    ap.add_argument("--step-ms", type=float, default=20.0)
    a = ap.parse_args()
    try:
        plain, sr = load(a.plain)
        mods = [load(m)[0] for m in a.modulated]
    except Exception as e:  # noqa: BLE001
        print(f"serum-gain-series: {e}", file=sys.stderr)
        return 1
    win = int(a.win_ms * sr / 1000)
    t = a.t0
    while t < a.t1:
        i = int((t + 0.1) * sr)  # the captures start with a 100 ms preroll
        p = np.sqrt(np.mean(plain[i:i + win] ** 2)) + 1e-12
        print(f"{t:6.3f} " + " ".join(f"{np.sqrt(np.mean(m[i:i + win] ** 2)) / p:8.4f}" for m in mods))
        t += a.step_ms / 1000
    return 0


if __name__ == "__main__":
    sys.exit(main())
