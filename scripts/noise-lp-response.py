#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Magnitude response (dB) of the imported noise low pass biquad of core/engine/dsp/noise_coeff.h at given dial values.

Usage: scripts/noise-lp-response.py --colour 0.47 [--colour 0.44 ...] [--rate 48000] [--freqs 100,1000,5000,10000,16000,20000]
  Re-computes the coefficients as computeClassicNoiseBiquad does (float32) and prints the gain at the frequencies. Exit 0.
"""
import argparse

import numpy as np

f32 = np.float32


def coeffs(col: float, sr: float):
    fc = f32(20.1) * f32(2.0) ** (f32(22.15) * f32(col))
    fc = min(fc, f32(0.495) * f32(sr))
    w0 = f32(2 * np.pi) * fc / f32(sr)
    k = w0 * f32(0.70710678)
    r = np.exp(-k)
    a1 = f32(-2.0) * r * np.cos(k)
    a2 = r * r
    nyq_tan = f32(1.0) / np.tan(f32(np.pi * 0.5) * fc / f32(sr))
    h2 = f32(1.0) / (f32(1.0) + nyq_tan ** 4)
    s0 = f32(1.0) + a1 + a2
    s1 = np.sqrt(h2) * (f32(1.0) - a1 + a2)
    phi0 = np.sin(f32(0.5) * w0)
    p0 = phi0 * phi0
    cw0 = f32(1.0) - f32(2.0) * p0
    d2 = f32(1.0) + a1 * a1 + a2 * a2 + f32(2.0) * a1 * (f32(1.0) + a2) * cw0 + f32(2.0) * a2 * (f32(2.0) * cw0 * cw0 - f32(1.0))
    lin = s0 * (f32(1.0) - p0) - s1 * p0
    diff = max(f32(0.0), f32(0.5) * d2 - lin * lin)
    delta = np.sqrt(diff / max(f32(1e-12), f32(4.0) * p0 * (f32(1.0) - p0)))
    b0 = f32(0.25) * (s0 + s1) + f32(0.5) * delta
    b2 = f32(0.25) * (s0 + s1) - f32(0.5) * delta
    b1 = f32(0.5) * (s0 - s1)
    return float(fc), [float(b0), float(b1), float(b2)], [1.0, float(a1), float(a2)]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--colour", type=float, action="append", required=True)
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--freqs", default="100,1000,5000,10000,16000,20000")
    a = ap.parse_args()
    fs = [float(x) for x in a.freqs.split(",")]
    print("colour    fc_Hz  " + "  ".join(f"{int(f):>6d}" for f in fs))
    for c in a.colour:
        fc, b, den = coeffs(c, a.rate)
        row = []
        for f in fs:
            z = np.exp(-1j * 2 * np.pi * f / a.rate)
            h = (b[0] + b[1] * z + b[2] * z * z) / (den[0] + den[1] * z + den[2] * z * z)
            row.append(20 * np.log10(abs(h)))
        print(f"{c:6.3f} {fc:8.0f}  " + "  ".join(f"{v:6.2f}" for v in row))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
