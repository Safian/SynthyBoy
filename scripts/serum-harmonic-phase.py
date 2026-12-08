#!/usr/bin/env python3
# SynthyBoy - gain and phase of a unit at the harmonics of a periodic probe, window by window (wet against dry).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-harmonic-phase.py DRY.wav WET.wav [--f0 261.6256] [--harm 1,2,3,5] [--start S] [--win S] [--hop S] [--end S] [--channel L|R]

DRY and WET are captures of the same sustained periodic probe (WET went through the unit, DRY did not). For every window the complex gain
H(k f0) = <wet, e^{-j 2 pi k f0 t}> / <dry, e^{-j 2 pi k f0 t}> (Hann window) is printed per harmonic as `gain dB / phase degrees`. A constant phase
column is a phase rotation (for example a frequency shifter at zero shift); a phase that moves by d degrees per second is a frequency offset of d / 360 Hz;
a gain that moves with the time is a modulation. Exit 0; 1 on an unreadable file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, a = wavfile.read(path)
    a = a.astype(np.float64) / (float(np.iinfo(a.dtype).max + 1) if a.dtype.kind == "i" else 1.0)
    return (a.reshape(-1, 1) if a.ndim == 1 else a), rate


def main():
    ap = argparse.ArgumentParser(description="gain and phase at the harmonics of a periodic probe, wet against dry")
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--f0", type=float, default=261.6256)
    ap.add_argument("--harm", default="1,2,3,5")
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--win", type=float, default=0.1)
    ap.add_argument("--hop", type=float, default=0.1)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--channel", default="L", choices=["L", "R"])
    a = ap.parse_args()
    try:
        (d, rate), (w, rate2) = load(a.dry), load(a.wet)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ci = 0 if a.channel == "L" else -1
    d, w = d[:, ci], w[:, ci]
    n = min(len(d), len(w))
    end = a.end if a.end > 0 else n / rate
    harms = [int(h) for h in a.harm.split(",")]
    t0 = a.start
    while t0 + a.win <= end:
        s, m = int(t0 * rate), int(a.win * rate)
        win = np.hanning(m)
        t = np.arange(m) / rate
        cells = []
        for k in harms:
            c = np.exp(-2j * np.pi * k * a.f0 * t)
            hd, hw = np.sum(d[s:s + m] * win * c), np.sum(w[s:s + m] * win * c)
            if abs(hd) < 1e-9:
                cells.append("      -      ")
                continue
            h = hw / hd
            cells.append(f"{20 * np.log10(max(abs(h), 1e-12)):6.2f} / {np.degrees(np.angle(h)):7.1f}")
        print(f"{t0:6.3f}s  " + "   ".join(f"h{k}: {c}" for k, c in zip(harms, cells)))
        t0 += a.hop
    return 0


if __name__ == "__main__":
    sys.exit(main())
