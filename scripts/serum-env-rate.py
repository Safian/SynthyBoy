#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Repetition rate of the level envelope of a capture (an LFO read through the volume of a steady note), from the spectrum of the envelope.

Usage: scripts/serum-env-rate.py FILE.wav [FILE.wav ...] [--from 0.3] [--to 5.0] [--window-ms 10] [--min-hz 0.3] [--max-hz 12]
  The mono mix is measured as linear rms per --window-ms between --from and --to (seconds); the Hann windowed spectrum of that series (zero padded) is searched for its highest peak
  between --min-hz and --max-hz, refined by a parabola through the neighbours. Prints per file the rate in Hz. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def series(path: Path, t0: float, t1: float, win_ms: float):
    rate, raw = wavfile.read(path)
    x = raw.astype(np.float64)
    if np.issubdtype(raw.dtype, np.integer):
        x /= np.iinfo(raw.dtype).max
    m = x.mean(axis=1) if x.ndim > 1 else x
    w = int(rate * win_ms / 1000)
    a, b = int(t0 * rate), min(int(t1 * rate), len(m))
    n = (b - a) // w
    frames = m[a:a + n * w].reshape(n, w)
    return np.sqrt((frames ** 2).mean(axis=1)), win_ms / 1000


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.3)
    ap.add_argument("--to", dest="t1", type=float, default=5.0)
    ap.add_argument("--window-ms", type=float, default=10.0)
    ap.add_argument("--min-hz", type=float, default=0.3)
    ap.add_argument("--max-hz", type=float, default=12.0)
    a = ap.parse_args()
    for f in a.files:
        try:
            s, dt = series(f, a.t0, a.t1, a.window_ms)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        s = (s - s.mean()) * np.hanning(len(s))
        nfft = 1 << 18
        spec = np.abs(np.fft.rfft(s, nfft))
        freqs = np.fft.rfftfreq(nfft, dt)
        sel = np.where((freqs >= a.min_hz) & (freqs <= a.max_hz))[0]
        i = sel[int(np.argmax(spec[sel]))]
        y0, y1, y2 = spec[i - 1], spec[i], spec[i + 1]
        den = y0 - 2 * y1 + y2
        off = 0.5 * (y0 - y2) / den if den < 0 else 0.0
        print(f"{f}: rate {freqs[i] + off * (freqs[1] - freqs[0]):.4f} Hz")
    return 0


if __name__ == "__main__":
    sys.exit(main())
