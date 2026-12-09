#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Read the phase map of a sine oscillator with a phase warp from a capture: the cycle y(p) = sin(2 pi theta(p)), print theta and its slope.

Usage: scripts/serum-wave-phase-map.py WAV [WAV ...] --f0 HZ [--start 0.3] [--length 0.3] [--bins 96] [--channel mid|left|right]
  One unison voice, FX off, a sustained low note, the sine table with a monotonic phase warp (Bend, Asym ..). The window is folded onto one cycle (as scripts/wav-cycle.py),
  the cycle is normalised by its extremes, and theta is rebuilt from the quadrant order starting at the rising zero crossing: theta in 0 .. 1 over the cycle. Prints per bin
  `bin  p  y  theta  dtheta/dp` (p from the rising zero crossing). A phase map 1 + A cos(2 pi p) shows as a slope between 1 - A and 1 + A. Exit 0; 1 on a missing file.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import soundfile as sf


def cycle(path, f0, start, length, bins, channel):
    x, sr = sf.read(path)
    if x.ndim > 1:
        x = {"mid": 0.5 * (x[:, 0] + x[:, 1]), "left": x[:, 0], "right": x[:, 1]}[channel]
    seg = x[int(start * sr):int((start + length) * sr)]
    t = np.arange(len(seg)) / sr
    best, bf = -1.0, f0
    for f in np.linspace(f0 * 0.97, f0 * 1.03, 601):
        v = abs(np.sum(seg * np.exp(-2j * np.pi * f * t)))
        if v > best:
            best, bf = v, f
    z = np.sum(seg * np.exp(-2j * np.pi * bf * t))
    ph = (bf * t + np.angle(z) / (2 * np.pi)) % 1.0
    idx = np.minimum((ph * bins).astype(int), bins - 1)
    return np.array([seg[idx == b].mean() if np.any(idx == b) else 0.0 for b in range(bins)]), bf


def phase_map(y):
    n = len(y)
    y = y - 0.5 * (y.max() + y.min())
    y = y / (0.5 * (y.max() - y.min()))
    # start at the rising zero crossing nearest the minimum's successor
    up = [i for i in range(n) if y[i - 1] < 0 <= y[i]]
    s = up[0] if up else int(np.argmin(y))
    y = np.roll(y, -s)
    imax, imin = int(np.argmax(y)), int(np.argmin(y))
    theta = np.zeros(n)
    for i in range(n):
        a = np.arcsin(np.clip(y[i], -1, 1)) / (2 * np.pi)
        if i <= imax:
            theta[i] = a
        elif i <= imin:
            theta[i] = 0.5 - a
        else:
            theta[i] = 1.0 + a
    return y, theta, s


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wavs", type=Path, nargs="+")
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--length", type=float, default=0.3)
    ap.add_argument("--bins", type=int, default=96)
    ap.add_argument("--channel", default="mid", choices=["mid", "left", "right"])
    a = ap.parse_args()
    for w in a.wavs:
        if not w.is_file():
            print(f"missing {w}", file=sys.stderr)
            return 1
        cyc, bf = cycle(w, a.f0, a.start, a.length, a.bins, a.channel)
        y, th, s = phase_map(cyc)
        d = np.gradient(np.concatenate([th - 1.0, th, th + 1.0]))[a.bins:2 * a.bins] * a.bins
        print(f"# {w} f0 {bf:.3f} Hz, zero crossing at bin {s}")
        for i in range(a.bins):
            print(f"{i:3d} {i / a.bins:6.3f} {y[i]:+7.3f} {th[i]:6.3f} {d[i]:6.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
