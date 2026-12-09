#!/usr/bin/env python3
# SynthyBoy - fit the delay of each first Hall allpass tap of an impulse response with the shape of a first order all-pass fractional delay.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-hall-tapfit.py IR.wav --size PERCENT [--half N] [--tol S] [--kernel allpass|linear] [--lead C] [--span S]

IR.wav is a 4 channel extract of the Hall (serum-ir-extract.py extract --cross; channel 0 = left, 2 = right). The three first taps of each channel lie near
nominal = base * sr * 2^(5 Size) (the engine bases of the Hall, left 0.013620 / 0.017160 / 0.021621 s, right 0.012134 / 0.015288 / 0.019262 s). The window of --half samples
(default 14) either side of the strongest sample near the nominal delay is fitted with a * (fractional delay kernel of delay D) by a grid over D (step 0.01 within --span, default 4,
of the nominal) and a linear amplitude. Printed per tap: D (the delay value at which the engine would place the kernel, so that --lead 2 reproduces an engine response), the
amplitude, D - nominal and the residual relative to the window energy. fit_tap () is imported by serum-hall-modtrack.py. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile

BASE = {0: (0.013620, 0.017160, 0.021621), 2: (0.012134, 0.015288, 0.019262)}


def kernel(f, kind, n=48):
    """impulse response of the fractional part: first sample at 0, DC delay f (all-pass) or taps (1 - f, f) (linear)"""
    h = np.zeros(n)
    if kind == "linear":
        h[0], h[1] = 1 - f, f
        return h
    eta = (1 - f) / (1 + f)
    h[0] = eta
    h[1:] = (1 - eta * eta) * (-eta) ** np.arange(n - 1)
    return h


def fit_tap(h, nom, half=14, tol=6.0, kind="allpass", lead=2, span=4.0, step=0.01):
    """returns (D, amplitude, relative residual) of the tap of h near nom"""
    lo, hi = int(nom - tol), int(nom + tol) + 1
    c = lo + int(np.argmax(np.abs(h[lo:hi])))
    start = c - half
    length = 2 * half + 1
    win = h[start:start + length]
    best = None
    for D in np.arange(nom - span, nom + span, step):
        N = int(np.floor(D))
        k = kernel(D - N, kind)
        pos = N + lead - start
        seg = np.zeros(length)
        for i, v in enumerate(k):
            j = pos + i
            if 0 <= j < length:
                seg[j] = v
        den = float(np.dot(seg, seg))
        if den <= 0:
            continue
        amp = float(np.dot(seg, win) / den)
        res = float(np.sum((win - amp * seg) ** 2))
        if best is None or res < best[0]:
            best = (res, D, amp)
    res, D, amp = best
    return D, amp, res / max(float(np.dot(win, win)), 1e-30)


def main():
    ap = argparse.ArgumentParser(description="fit Hall allpass tap delays with a fractional delay kernel")
    ap.add_argument("ir")
    ap.add_argument("--size", type=float, required=True)
    ap.add_argument("--half", type=int, default=14)
    ap.add_argument("--tol", type=float, default=6.0)
    ap.add_argument("--lead", type=int, default=2)
    ap.add_argument("--span", type=float, default=4.0)
    ap.add_argument("--kernel", default="allpass", choices=["allpass", "linear"])
    a = ap.parse_args()
    try:
        sr, x = wavfile.read(a.ir)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    mul = 2.0 ** (5.0 * a.size / 100.0)
    for ch, name in ((0, "L"), (2, "R")):
        h = x[:, ch].astype(float)
        for t, base in enumerate(BASE[ch]):
            nom = base * sr * mul
            D, amp, rel = fit_tap(h, nom, a.half, a.tol, a.kernel, a.lead, a.span)
            print(f"size {a.size:6.1f} {name}{t + 1} nominal {nom:10.3f} fit D {D:10.3f} D-nominal {D - nom:+7.3f} amp {amp:+.4f} residual {rel:.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
