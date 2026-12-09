#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Write a synthetic wavetable WAV (32 bit float, 2048 samples per frame) for the reference captures.

Usage: scripts/serum-make-table.py OUT.wav --shape sine|saw|square|noise|pulse|ramp --amp 1.0 [--frames 1] [--harmonics 0] [--dc 0.0]
  Every frame holds the same cycle. --harmonics N limits a saw or square to its first N harmonics (0 = all up to Nyquist of the frame).
"""
import argparse

import numpy as np
from scipy.io import wavfile

CYCLE = 2048


def cycle(shape, harmonics):
    t = np.arange(CYCLE) / CYCLE
    top = harmonics if harmonics > 0 else CYCLE // 2 - 1
    if shape == "sine":
        return np.sin(2 * np.pi * t)
    if shape == "saw":
        return sum(np.sin(2 * np.pi * k * t) / k for k in range(1, top + 1)) * (2 / np.pi)
    if shape == "square":
        return sum(np.sin(2 * np.pi * k * t) / k for k in range(1, top + 1, 2)) * (4 / np.pi)
    if shape == "ramp":
        return 2.0 * t - 1.0
    if shape == "pulse":
        return np.where(t < 0.1, 1.0, -1.0)
    if shape == "noise":
        return np.random.default_rng(1).uniform(-1, 1, CYCLE)
    raise SystemExit(f"unknown shape {shape}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("--shape", default="sine")
    ap.add_argument("--amp", type=float, default=1.0)
    ap.add_argument("--frames", type=int, default=1)
    ap.add_argument("--harmonics", type=int, default=0)
    ap.add_argument("--dc", type=float, default=0.0)
    a = ap.parse_args()
    c = cycle(a.shape, a.harmonics)
    c = c / np.abs(c).max() * a.amp + a.dc
    wavfile.write(a.out, 44100, np.tile(c, a.frames).astype(np.float32))


if __name__ == "__main__":
    main()
