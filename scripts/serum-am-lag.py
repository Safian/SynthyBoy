#!/usr/bin/env python3
# SynthyBoy - time lag between the carrier zero crossings of two ring-modulated captures of the same input.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-am-lag.py IN.wav REF_OUT.wav OUR_OUT.wav [--win-ms 8] [--start 0.2] [--end 8] [--every 1]

The gain s(t) = <in, out> / <in, in> of each capture is taken over windows of --win-ms (scripts/serum-am-rate.py), the zero crossings of the two gains are paired (nearest in time,
at most a quarter of a half period apart) and one line per --every-th pair prints the time of the reference crossing, the lag of ours (ms, positive = ours later) and the gains
of both at the crossing neighbourhood (peak |s| within 40 ms). Left channel. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.ndim > 1:
        d = d[:, 0]
    return rate, d


def gain(x, y, rate, win_ms):
    w = int(win_ms * 0.001 * rate)
    n = min(len(x), len(y))
    t, s = [], []
    for i in range(0, n - w, w // 2):
        xx, yy = x[i:i + w], y[i:i + w]
        e = float(np.dot(xx, xx))
        if e < 1e-9:
            continue
        t.append((i + w / 2) / rate)
        s.append(float(np.dot(xx, yy)) / e)
    return np.array(t), np.array(s)


def crossings(t, s):
    return [(t[i] - s[i] * (t[i + 1] - t[i]) / (s[i + 1] - s[i]), i) for i in range(len(s) - 1) if s[i] * s[i + 1] < 0]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("inp")
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--win-ms", type=float, default=8.0)
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--end", type=float, default=8.0)
    ap.add_argument("--every", type=int, default=1)
    a = ap.parse_args()
    try:
        rate, x = load(a.inp)
        _, r = load(a.ref)
        _, o = load(a.ours)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    tr, sr = gain(x, r, rate, a.win_ms)
    to, so = gain(x, o, rate, a.win_ms)
    cr = [c for c in crossings(tr, sr) if a.start <= c[0] <= a.end]
    co = crossings(to, so)
    if not cr or not co:
        print("no crossings", file=sys.stderr)
        return 1
    cot = np.array([c[0] for c in co])
    shown = 0
    for k, (c, i) in enumerate(cr):
        j = int(np.argmin(np.abs(cot - c)))
        lag = cot[j] - c
        if abs(lag) > 0.25 * 0.0612:
            continue
        if shown % a.every == 0:
            m = np.abs(tr - c) < 0.04
            mo = np.abs(to - c) < 0.04
            print(f"{c:.4f} lag {lag * 1000:+6.2f} ms  |s| ref {np.abs(sr[m]).max():.3f} ours {np.abs(so[mo]).max():.3f}")
        shown += 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
