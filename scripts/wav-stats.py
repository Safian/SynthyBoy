#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Level statistics of a WAV window: RMS (dBFS, mid and per channel), DC, and optional harmonic amplitudes.

Usage: scripts/wav-stats.py WAV [WAV...] [--start SEC] [--length SEC] [--f0 HZ --harmonics N] [--bands LO-HI,LO-HI,...]
  --start / --length  analysis window in seconds (default 0.15 s and 0.30 s)
  --f0 HZ --harmonics N  amplitude (linear, Hann window, coherent gain corrected) of the first N harmonics of F0 (peak search +-5 percent)
  --bands LO-HI,...      mean power (dB) of the mid channel per band in Hz
  Prints one line per file. Exit 1 when a file is missing.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import soundfile as sf


def stats(path: Path, start: float, length: float, f0: float, harmonics: int, bands) -> str:
    x, sr = sf.read(path)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    seg = x[int(start * sr):int((start + length) * sr)]
    mid = 0.5 * (seg[:, 0] + seg[:, 1])
    db = lambda v: 20.0 * np.log10(v + 1e-12)
    out = f"{path.name}: rms mid {db(np.sqrt(np.mean(mid ** 2))):7.2f} L {db(np.sqrt(np.mean(seg[:, 0] ** 2))):7.2f} R {db(np.sqrt(np.mean(seg[:, 1] ** 2))):7.2f} dBFS dc {np.mean(mid):+.6f}"
    if f0 > 0:
        w = np.hanning(len(mid))
        sp = np.abs(np.fft.rfft((mid - np.mean(mid)) * w)) * 2.0 / np.sum(w)
        fr = np.fft.rfftfreq(len(mid), 1.0 / sr)
        amps = [float(np.max(sp[(fr > k * f0 * 0.95) & (fr < k * f0 * 1.05)])) for k in range(1, harmonics + 1)]
        out += " harm " + " ".join(f"{a:.5f}" for a in amps)
    if bands:
        p = np.abs(np.fft.rfft(mid)) ** 2
        fr = np.fft.rfftfreq(len(mid), 1.0 / sr)
        out += " bands " + " ".join(f"{10 * np.log10(np.mean(p[(fr >= lo) & (fr < hi)]) + 1e-30):.1f}" for lo, hi in bands)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wavs", type=Path, nargs="+")
    ap.add_argument("--start", type=float, default=0.15)
    ap.add_argument("--length", type=float, default=0.30)
    ap.add_argument("--f0", type=float, default=0.0)
    ap.add_argument("--harmonics", type=int, default=6)
    ap.add_argument("--bands", default="")
    a = ap.parse_args()
    bands = [tuple(float(v) for v in b.split("-")) for b in a.bands.split(",") if b]
    for w in a.wavs:
        if not w.is_file():
            print(f"missing {w}", file=sys.stderr)
            return 1
        print(stats(w, a.start, a.length, a.f0, a.harmonics, bands))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
