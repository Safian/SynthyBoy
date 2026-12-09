#!/usr/bin/env python3
# SynthyBoy - the allpass coefficient and tap levels of a Hall impulse response, source against ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-hall-gfit.py IR.wav --size PERCENT [--ref OTHER_IR.wav] [--tol 4]

IR.wav is a 2 channel impulse of the Hall at Width 0 (scripts/serum-ir-extract.py extract of a sustained noise capture, L to L and R to R). The three
series allpasses of a channel sit at d_i = base_i * sr * 2^(5 Size) (the engine bases, left 0.013620 / 0.017160 / 0.021621 s, right 0.012134 / 0.015288 /
0.019262 s). Per channel and allpass: the level of the tap at d_i and at 2 d_i (sum of the samples within --tol of d_i: the DC gain of the fractional delay kernel is 1, so the sum is the tap amplitude), their ratio (the allpass coefficient
g of a feedback allpass: the echoes of one allpass fall by g per pass), the tap at d_i over the first sample (the direct tap), and the level of the
triple sum tap d_1 + d_2 + d_3 over the first sample. With --ref the same table of a second impulse is printed beside it. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile

BASES = {0: (0.013620, 0.017160, 0.021621), 1: (0.012134, 0.015288, 0.019262)}


def read(path):
    rate, raw = wavfile.read(path)
    x = raw.astype(np.float64)
    if raw.dtype == np.int16:
        x /= 32768.0
    elif raw.dtype == np.int32:
        x /= 2147483648.0
    if x.ndim == 1:
        x = x[:, None]
    return rate, x


def tap(h, n, tol):
    n = int(round(n))
    lo, hi = max(0, n - tol), min(len(h), n + tol + 1)
    if hi <= lo:
        return 0.0, n
    k = lo + int(np.argmax(np.abs(h[lo:hi])))
    return float(h[lo:hi].sum()), k


def table(path, size, tol):
    rate, x = read(path)
    scale = 2.0 ** (5.0 * size / 100.0)
    rows = {}
    for ch in (0, 1):
        h = x[:, ch]
        direct = float(h[0:3].sum())
        d = [b * rate * scale for b in BASES[ch]]
        taps = []
        for di in d:
            a1, _ = tap(h, di, tol)
            a2, _ = tap(h, 2 * di, tol)
            taps.append((a1, a2))
        triple, _ = tap(h, sum(d), tol)
        rows[ch] = (direct, taps, triple)
    return rows


def show(name, rows):
    print(f"{name}")
    for ch, label in ((0, "L"), (1, "R")):
        direct, taps, triple = rows[ch]
        s = " ".join(f"[a(d)={a1:+.4f} a(2d)={a2:+.4f} g={a2 / a1 if a1 else 0:.3f} a(d)/dir={a1 / direct:+.3f}]" for a1, a2 in taps)
        print(f"  {label}: direct {direct:+.4f} {s} triple/dir {triple / direct:+.3f}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ir")
    ap.add_argument("--size", type=float, required=True)
    ap.add_argument("--ref", default=None)
    ap.add_argument("--tol", type=int, default=4)
    a = ap.parse_args()
    try:
        show(a.ir, table(a.ir, a.size, a.tol))
        if a.ref:
            show(a.ref, table(a.ref, a.size, a.tol))
    except (OSError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
