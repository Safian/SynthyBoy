#!/usr/bin/env python3
# SynthyBoy - per sample gain trace of a dynamics stage on a held note: out / in in dB, with the input peak envelope, around a time.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-gr-trace.py IN.wav OUT.wav [--at SECONDS] [--len SAMPLES] [--step N] [--info] [--curve-ms MS]

IN is the input of the stage (stage inactive), OUT the stage output; both stereo, same length. Prints per sample (every --step) at --at seconds: the sample index, the input (left),
the output (left) and the gain out / in in dB where |in| is above 1e-3. --info prints the note period (zero crossings of the left input) and the extreme gains of one period at --at.
Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    return rate, x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def main():
    ap = argparse.ArgumentParser(description="per sample gain trace of a stage on a held note")
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--at", type=float, default=1.2)
    ap.add_argument("--len", type=int, default=480)
    ap.add_argument("--step", type=int, default=1)
    ap.add_argument("--info", action="store_true")
    ap.add_argument("--curve-ms", type=float, default=0.0, help="print the window RMS of the input and the gain per window of this length from 0 to the end of the clip")
    a = ap.parse_args()
    try:
        rate, x = load(a.inp)
        _, y = load(a.out)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    x, y = x[:n, 0], y[:n, 0]
    i0 = int(a.at * rate)
    if a.curve_ms > 0:
        w = int(a.curve_ms * rate / 1000)
        for k in range(n // w):
            xi, yo = x[k * w:(k + 1) * w], y[k * w:(k + 1) * w]
            lin = 10 * np.log10(np.mean(xi ** 2) + 1e-24)
            print(f"{k * a.curve_ms:8.1f} ms  in {lin:7.2f} dB  gain {10 * np.log10(np.mean(yo ** 2) + 1e-24) - lin:7.2f} dB")
        return 0
    if a.info:
        z = np.nonzero((x[:-1] < 0) & (x[1:] >= 0))[0]
        z = z[z > i0][:10]
        per = float(np.mean(np.diff(z))) if len(z) > 1 else float("nan")
        seg = slice(int(z[0]), int(z[0] + per)) if len(z) > 1 else slice(i0, i0 + 480)
        ok = np.abs(x[seg]) > 1e-3
        g = 20 * np.log10(np.abs(y[seg][ok]) / np.abs(x[seg][ok]))
        print(f"period {per:.2f} samples ({rate / per:.2f} Hz), peak in {np.abs(x[seg]).max():.4f}, gain min {g.min():.2f} max {g.max():.2f} mean {g.mean():.2f} dB")
        return 0
    for i in range(i0, min(i0 + a.len, n), a.step):
        g = 20 * np.log10(abs(y[i]) / abs(x[i])) if abs(x[i]) > 1e-3 else float("nan")
        print(f"{i} {x[i]:+.5f} {y[i]:+.5f} {g:+7.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
