#!/usr/bin/env python3
# SynthyBoy - fit the three-allpass cascade of the imported Hall (gain, allpass coefficient, delays) to the early impulse response of the source.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-hall-cascade-fit.py IR.wav --size PERCENT [--channel 0|2] [--span SAMPLES] [--free-g] [--kernel allpass|linear] [--lead C]

IR.wav is a 4 channel extract (serum-ir-extract.py extract --cross) of a Hall probe with a short tail (Delay 0, Width 0), so the first --span samples (default 4000)
are the cascade of three Schroeder allpasses of one channel plus a small cross feedback. The model is A * shelf(f) * z^-1 * product of (z^-D_k - g) / (1 - g z^-D_k), with the delay
D_k = N_k + f_k read through a fractional delay kernel (first order all-pass: eta = (1 - f) / (1 + f); or linear), the shelf of the importer (12 kHz, S 0.65, +2.5 dB) and one
output sample of delay. Free: A, the three delays (start: nominal - 0.9), g with --free-g (else 0.62). Printed: the fitted values, D - nominal and the relative residual. --lead is the
number of samples the kernel output trails the integer read (default 2 for the engine). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares

BASE = {0: (0.013620, 0.017160, 0.021621), 2: (0.012134, 0.015288, 0.019262)}
NFFT = 1 << 15


def shelf_resp(sr, w, gain_db=2.5):
    fc, S = 12000.0, 0.65
    A = 10 ** (gain_db / 40.0)
    w0 = 2 * np.pi * fc / sr
    cw, sw = np.cos(w0), np.sin(w0)
    alpha = sw * 0.5 * np.sqrt(max(1e-6, (A + 1 / A) * (1 / S - 1) + 2))
    sq = 2 * np.sqrt(A) * alpha
    b = np.array([A * ((A + 1) + (A - 1) * cw + sq), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sq)])
    a = np.array([(A + 1) - (A - 1) * cw + sq, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sq])
    z = np.exp(-1j * w)
    return (b[0] + b[1] * z + b[2] * z ** 2) / (a[0] + a[1] * z + a[2] * z ** 2)


def delay_resp(D, w, kind, lead):
    N = np.floor(D)
    f = D - N
    z = np.exp(-1j * w)
    if kind == "linear":
        k = (1 - f) + f * z
    else:
        eta = (1 - f) / (1 + f)
        k = (eta + z) / (1 + eta * z)
    return z ** (N + lead - 1) * k


def model(p, w, shelf, kind, lead, free_g, g_fixed):
    amp = p[0]
    d = p[1:4]
    g = p[4] if free_g else g_fixed
    h = amp * shelf * np.exp(-1j * w)
    for D in d:
        zd = delay_resp(D, w, kind, lead)
        h = h * (zd - g) / (1 - g * zd)
    return np.fft.irfft(h, NFFT)


def main():
    ap = argparse.ArgumentParser(description="fit the Hall allpass cascade to a source impulse response")
    ap.add_argument("ir")
    ap.add_argument("--size", type=float, required=True)
    ap.add_argument("--channel", type=int, default=0, choices=[0, 2])
    ap.add_argument("--span", type=int, default=4000)
    ap.add_argument("--free-g", action="store_true")
    ap.add_argument("--kernel", default="allpass", choices=["allpass", "linear"])
    ap.add_argument("--lead", type=float, default=2.0)
    ap.add_argument("--shelf-db", type=float, default=2.5, help="gain of the 12 kHz input high shelf in the model (0 = none)")
    ap.add_argument("--g", type=float, default=0.62)
    ap.add_argument("--residual", type=int, default=0, help="print the N samples with the largest residual")
    a = ap.parse_args()
    try:
        sr, x = wavfile.read(a.ir)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    h = x[:a.span, a.channel].astype(float)
    w = np.linspace(0.0, np.pi, NFFT // 2 + 1)
    shelf = shelf_resp(sr, w, a.shelf_db)
    mul = 2.0 ** (5.0 * a.size / 100.0)
    nom = np.array([b * sr * mul for b in BASE[a.channel]])
    p0 = np.concatenate([[0.4], nom - 0.9] + ([[a.g]] if a.free_g else []))

    def resid(p):
        y = model(p, w, shelf, a.kernel, a.lead, a.free_g, a.g)[:a.span]
        return y - h

    best = None
    for off in (-0.9, -0.5, -1.3):
        q = p0.copy()
        q[1:4] = nom + off
        r = least_squares(resid, q, x_scale=np.concatenate([[0.1], np.ones(3)] + ([[0.05]] if a.free_g else [])))
        if best is None or r.cost < best.cost:
            best = r
    p = best.x
    rel = float(np.sum(best.fun ** 2) / np.sum(h ** 2))
    g = p[4] if a.free_g else a.g
    print(f"size {a.size:6.1f} ch {a.channel} A {p[0]:.4f} g {g:.4f} D {p[1]:.3f} {p[2]:.3f} {p[3]:.3f} d-nominal {p[1] - nom[0]:+.3f} {p[2] - nom[1]:+.3f} {p[3] - nom[2]:+.3f} residual {rel:.4f}")
    if a.residual:
        y = model(p, w, shelf, a.kernel, a.lead, a.free_g, a.g)[:a.span]
        for i in sorted(np.argsort(-np.abs(h - y))[:a.residual]):
            print(f"    sample {i:5d} source {h[i]:+.4f} model {y[i]:+.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
