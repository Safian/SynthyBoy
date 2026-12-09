#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""All-pass cutoff of an imported phaser at Reso 0 from the Welch spectrum ratio of a wet and a dry capture of the same notes (broadband or inharmonic sources).

Usage: scripts/serum-phaser-ratio-cutoff.py DRY.wav WET.wav --start S --length L [--stages N] [--fmin HZ] [--fmax HZ] [--sr-factor R]
  |H (f)| = |sin (phi / 2)| with phi the phase of N bilinear one pole all-pass sections at R times the sample rate (default 2) and the cutoff swept over 20 Hz .. 22 kHz; the
  level of the ratio is compared in dB over [fmin, fmax] (default 300 .. 16000 Hz) with the mean of the difference removed. Prints the best cutoff and the rms in dB. Exit 0.
"""
import argparse

import numpy as np
import soundfile as sf
from scipy.signal import welch


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--start", type=float, required=True)
    ap.add_argument("--length", type=float, required=True)
    ap.add_argument("--stages", type=int, default=8)
    ap.add_argument("--fmin", type=float, default=300.0)
    ap.add_argument("--fmax", type=float, default=16000.0)
    ap.add_argument("--print", action="store_true", help="print the measured ratio in dB at 24 log spaced frequencies")
    ap.add_argument("--sr-factor", type=float, default=2.0)
    a = ap.parse_args()
    d, sr = sf.read(a.dry)
    w, _ = sf.read(a.wet)
    i0, i1 = int(a.start * sr), int((a.start + a.length) * sr)
    f, pd = welch(d[i0:i1].mean(axis=1), sr, nperseg=4096)
    _, pw = welch(w[i0:i1].mean(axis=1), sr, nperseg=4096)
    sel = (f >= a.fmin) & (f <= a.fmax)
    f, ratio = f[sel], 10 * np.log10(pw[sel] / np.maximum(pd[sel], 1e-30))
    if a.print:
        for fq in np.geomspace(a.fmin, a.fmax, 24):
            j = int(np.argmin(np.abs(f - fq)))
            print(f"{f[j]:9.1f} Hz  {ratio[j]:+7.2f} dB")
    s2 = sr * a.sr_factor
    best = None
    for fc in np.geomspace(20.0, 22000.0, 800):
        g = np.tan(np.pi * fc / s2)
        c = (1 - g) / (1 + g)
        zi = np.exp(-1j * 2 * np.pi * f / s2)
        p = ((zi - c) / (1 - c * zi)) ** a.stages
        m = 20 * np.log10(np.maximum(np.abs(0.5 * (1 - p)), 1e-9))
        e = ratio - m
        e = e - np.mean(e)
        r = np.sqrt(np.mean(e ** 2))
        if best is None or r < best[0]:
            best = (r, fc)
    print(f"best cutoff {best[1]:.1f} Hz  rms {best[0]:.2f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
