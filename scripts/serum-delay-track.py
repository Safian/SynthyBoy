#!/usr/bin/env python3
# SynthyBoy - delay of the strongest taps of a noise-driven module per time window (cross-correlation of its input and output).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-delay-track.py IN.wav OUT.wav [--chan left] [--start 0.2] [--stop 8] [--win 0.2] [--hop 0.1] [--min-ms 0.5] [--max-ms 14] [--peaks 5] [--mid]

IN is the white-noise input of the module, OUT its output. Per window (--win seconds, hop --hop) the cross-spectrum OUT x conj(IN) divided by the input
power gives the impulse response of the module in that window; its --peaks largest local maxima between --min-ms and --max-ms (the dry tap at
0 ms is skipped) are printed as `delay ms : gain` with a parabolic refinement of the delay, in the order of their delay. With --mid the channel
is (L+R)/2 of both IN and OUT, with --chan side the side signal of the output only (the input is mid). Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    return rate, x


def pick(x, which):
    return {"left": x[:, 0], "right": x[:, 1], "mid": (x[:, 0] + x[:, 1]) / 2, "side": (x[:, 0] - x[:, 1]) / 2}[which]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--chan", default="left", choices=["left", "right", "mid", "side"])
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--stop", type=float, default=8.0)
    ap.add_argument("--win", type=float, default=0.2)
    ap.add_argument("--hop", type=float, default=0.1)
    ap.add_argument("--min-ms", type=float, default=0.5)
    ap.add_argument("--max-ms", type=float, default=14.0)
    ap.add_argument("--peaks", type=int, default=5)
    a = ap.parse_args()
    try:
        r, xi = load(a.inp)
        _, xo = load(a.out)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    sin = pick(xi, "mid" if a.chan == "side" else a.chan)
    sout = pick(xo, a.chan)
    n = int(a.win * r)
    w = np.hanning(n)
    lo, hi = int(a.min_ms * 1e-3 * r), int(a.max_ms * 1e-3 * r)
    t = a.start
    while t + a.win <= a.stop:
        i0 = int(t * r)
        fi = np.fft.rfft(sin[i0:i0 + n] * w)
        fo = np.fft.rfft(sout[i0:i0 + n] * w)
        h = np.fft.irfft(fo * np.conj(fi) / (np.abs(fi) ** 2 + 1e-18), n)
        seg = np.abs(h[lo:hi])
        idx = [k for k in range(1, len(seg) - 1) if seg[k] >= seg[k - 1] and seg[k] > seg[k + 1]]
        idx.sort(key=lambda k: -seg[k])
        taps = []
        for k in idx[:a.peaks]:
            y0, y1, y2 = seg[k - 1], seg[k], seg[k + 1]
            d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 + 1e-30)
            taps.append(((lo + k + d) / r * 1000.0, float(h[lo + k])))
        taps.sort()
        print(f"t={t:5.2f} " + " ".join(f"{d:6.3f}:{g:+.2f}" for d, g in taps))
        t += a.hop
    return 0


if __name__ == "__main__":
    sys.exit(main())
