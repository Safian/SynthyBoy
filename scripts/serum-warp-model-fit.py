#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a phase-map model of a sine oscillator warp to the harmonic amplitudes of a capture.

Usage: scripts/serum-warp-model-fit.py WAV --f0 HZ --model sinmap|spow|tanmap [--harmonics 24] [--start 0.3] [--length 0.3] [--pmin 0.05] [--pmax 12] [--steps 400]
  The oscillator plays y(p) = sin(2 pi theta(p)) with the phase map theta of --model (scanned over its one parameter P between --pmin and --pmax):
    sinmap   theta = p - P sin(2 pi p) / (2 pi)            (slow at the cycle ends, fast in the middle; P above 1 folds back)
    spow     theta = 0.5 (2 p)^P below the middle, 1 - 0.5 (2 (1 - p))^P above  (P 1 = identity)
    tanmap   theta = 0.5 + atan (P tan (pi (p - 0.5))) / pi  (slow at the ends, fast in the middle for P above 1)
    sync     theta = frac (P p)  (hard sync with the ratio P, scanned with --pmin 1)
  The harmonic amplitudes (dB re the fundamental) of the capture (scripts/serum-harmonics.py fit) and of the model are compared over harmonics 2 .. N; prints the best P,
  its rms difference in dB, and the model's first harmonics next to the capture's. Exit 0.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import soundfile as sf


def capture_harmonics(path, f0, start, length, n):
    x, sr = sf.read(path)
    if x.ndim > 1:
        x = 0.5 * (x[:, 0] + x[:, 1])
    seg = x[int(start * sr):int((start + length) * sr)]
    t = np.arange(len(seg)) / sr
    best, bf = -1.0, f0
    for f in np.linspace(f0 * 0.94, f0 * 1.06, 1201):
        v = abs(np.sum(seg * np.exp(-2j * np.pi * f * t)))
        if v > best:
            best, bf = v, f
    amps = np.array([abs(np.sum(seg * np.exp(-2j * np.pi * k * bf * t))) for k in range(1, n + 1)])
    return 20 * np.log10(amps / amps[0] + 1e-12)


def theta(model, p, P):
    if model == "sinmap":
        return p - P * np.sin(2 * np.pi * p) / (2 * np.pi)
    if model == "spow":
        return np.where(p < 0.5, 0.5 * (2 * p) ** P, 1 - 0.5 * (2 * (1 - p)) ** P)
    if model == "tanmap":
        return 0.5 + np.arctan(P * np.tan(np.pi * (np.clip(p, 1e-9, 1 - 1e-9) - 0.5))) / np.pi
    if model == "sync":
        return np.mod(P * p, 1.0)
    raise SystemExit(f"unknown model {model}")


def model_harmonics(model, P, n, size=8192):
    p = (np.arange(size) + 0.5) / size
    y = np.sin(2 * np.pi * theta(model, p, P))
    spec = np.abs(np.fft.rfft(y))[1:n + 1]
    return 20 * np.log10(spec / (spec[0] + 1e-30) + 1e-12)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wav", type=Path)
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--model", required=True, choices=["sinmap", "spow", "tanmap", "sync"])
    ap.add_argument("--harmonics", type=int, default=24)
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--length", type=float, default=0.3)
    ap.add_argument("--pmin", type=float, default=0.05)
    ap.add_argument("--pmax", type=float, default=12.0)
    ap.add_argument("--steps", type=int, default=400)
    a = ap.parse_args()
    if not a.wav.is_file():
        print(f"missing {a.wav}", file=sys.stderr)
        return 1
    cap = capture_harmonics(a.wav, a.f0, a.start, a.length, a.harmonics)
    best = (1e9, 0.0)
    for P in np.linspace(a.pmin, a.pmax, a.steps):
        m = model_harmonics(a.model, P, a.harmonics)
        err = float(np.sqrt(np.mean((m[1:] - cap[1:]) ** 2)))
        if err < best[0]:
            best = (err, P)
    m = model_harmonics(a.model, best[1], a.harmonics)
    print(f"{a.wav.parent.name}: {a.model} P {best[1]:.3f} rms {best[0]:.2f} dB")
    print("  capture " + " ".join(f"{v:6.1f}" for v in cap[1:13]))
    print("  model   " + " ".join(f"{v:6.1f}" for v in m[1:13]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
