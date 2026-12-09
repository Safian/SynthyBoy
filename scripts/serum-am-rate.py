#!/usr/bin/env python3
# SynthyBoy - amplitude-modulation rate of a ring-modulated capture against its unmodulated input.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-am-rate.py IN.wav OUT.wav [--win-ms 8] [--start 0.2] [--end 4.0] [--dump N]

The gain s(t) = <in, out> / <in, in> is taken over windows of --win-ms (a window is much longer than the period of the input), the captures being sample aligned. The rate is the
zero crossing rate of s(t) (two crossings per carrier period) and the phase is the time of the first crossing after --start. Prints the crossing times, the rate (Hz), the rms of s and
with --dump N the first N values of s. Left channel (--right: right). Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path, ch=0):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.issubdtype(d.dtype, np.integer) or d.max() > 1000:
        d = d / 32768.0
    return rate, (d[:, ch] if d.ndim > 1 else d)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--win-ms", type=float, default=8.0)
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--end", type=float, default=4.0)
    ap.add_argument("--dump", type=int, default=0)
    ap.add_argument("--right", action="store_true", help="use the right channel (default left)")
    ap.add_argument("--track", action="store_true", help="print every peak of |s| with the active time T that the fitted ramp (G 1.0307, y0 0.02663, tau 0.3891 s at 8.176 Hz) needs to reach it, and T minus the elapsed time")
    ap.add_argument("--ramp-fit", type=float, default=None, metavar="T0", help="fit the peaks of |s| after the time T0 (the note start) with G y / sqrt (1 + y^2), y = y0 exp ((t - T0) / tau), and print G, y0, tau and the rms error")
    a = ap.parse_args()
    try:
        rate, x = load(a.inp, 1 if a.right else 0)
        _, y = load(a.out, 1 if a.right else 0)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    w = int(a.win_ms * 0.001 * rate)
    t, s = [], []
    for i in range(0, n - w, w // 2):
        xx, yy = x[i:i + w], y[i:i + w]
        e = float(np.dot(xx, xx))
        if e < 1e-9:
            continue
        t.append((i + w / 2) / rate)
        s.append(float(np.dot(xx, yy)) / e)
    t, s = np.array(t), np.array(s)
    m = (t >= a.start) & (t <= a.end)
    t, s = t[m], s[m]
    if len(s) < 4:
        print("too little signal", file=sys.stderr)
        return 1
    cross = [t[i] - s[i] * (t[i + 1] - t[i]) / (s[i + 1] - s[i]) for i in range(len(s) - 1) if s[i] * s[i + 1] < 0]
    print(f"s rms {np.sqrt(np.mean(s ** 2)):.3f} peak {np.abs(s).max():.3f}; {len(cross)} zero crossings")
    print(f"s mean {s.mean():+.4f} max {s.max():+.4f} min {s.min():+.4f}")
    if len(cross) >= 2:
        half = np.diff(cross)
        print(f"crossings (s): {' '.join(f'{c:.4f}' for c in cross[:12])}")
        print(f"rate {0.5 / np.median(half):.4f} Hz (median half period {np.median(half) * 1000:.2f} ms)")
        if len(cross) >= 4:
            # the crossing index against the time: the slope is the carrier rate over the whole window (insensitive to the quantisation of single crossings)
            slope, offset = np.polyfit(np.array(cross), 0.5 * np.arange(len(cross)), 1)
            print(f"linear fit rate {slope:.4f} Hz over {len(cross)} crossings, cycle {offset:+.4f} at t 0 (rms residual {np.sqrt(np.mean((np.polyval([slope, offset], cross) - 0.5 * np.arange(len(cross))) ** 2)) / slope * 1000:.2f} ms)")
    if a.track:
        mag = np.abs(s)
        for i in range(1, len(s) - 1):
            if mag[i] > mag[i - 1] and mag[i] >= mag[i + 1] and 0.02 < mag[i] < 1.0:
                u = mag[i] / 1.0307
                yv = u / np.sqrt(1.0 - u * u)
                big_t = 0.3891 * np.log(yv / 0.02663)
                print(f"peak t {t[i]:.3f} |s| {mag[i]:.3f} T {big_t:.3f} s")
    if a.ramp_fit is not None:
        from scipy.optimize import least_squares
        mag = np.abs(s)
        pk = [i for i in range(1, len(s) - 1) if mag[i] > mag[i - 1] and mag[i] >= mag[i + 1] and t[i] >= a.ramp_fit]
        tp, ap_ = t[pk] - a.ramp_fit, mag[pk]
        def model(p, tt):
            y = np.exp(p[1] + tt / p[2])
            return p[0] * y / np.sqrt(1.0 + y * y)
        r = least_squares(lambda p: model(p, tp) - ap_, [1.0, -3.5, 0.4])
        print(f"ramp fit over {len(pk)} peaks: G {r.x[0]:.4f} y0 {np.exp(r.x[1]):.5f} tau {r.x[2]:.4f} s, rms error {np.sqrt(np.mean(r.fun ** 2)):.4f}")
    for i in range(min(a.dump, len(s))):
        print(f"{t[i]:.4f} {s[i]:+.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
