#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Harmonic analysis of a steady tone in a capture: frequency, amplitude and phase of the fundamental and its harmonics by a least squares fit.

Usage: scripts/serum-harmonics.py WAV [--start 0.3] [--length 0.5] [--f0 110] [--harmonics 12] [--channel L|R|M] [--windows N] [--csv FILE] [--label TEXT]
  Fits sum_k a_k cos(2 pi k f t) + b_k sin(2 pi k f t) over the window (f is refined around --f0, or found from the spectrum peak when it is 0). Prints one line:
  `label f0=.. fund=.. dBFS h2..hN dB re fundamental, thd=.. dB resid=.. dB`; --windows N repeats the fit over N consecutive windows and prints the spread of f0 and fund
  (a smeared or amplitude modulated source shows there). --csv appends `label,f0,k,amp,phase_deg` rows (amp linear, the cosine phase of harmonic k relative to k times the
  fundamental phase). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path, channel):
    rate, a = wavfile.read(path)
    a = a.astype(np.float64) / (float(np.iinfo(a.dtype).max + 1) if a.dtype.kind == "i" else 1.0)
    a = a.reshape(-1, 1) if a.ndim == 1 else a
    return rate, (a[:, 0] if channel == "L" else a[:, -1] if channel == "R" else a.mean(axis=1))


def fit(x, rate, f, nh):
    t = np.arange(len(x)) / rate
    cols = []
    for k in range(1, nh + 1):
        cols += [np.cos(2 * np.pi * k * f * t), np.sin(2 * np.pi * k * f * t)]
    m = np.stack(cols, axis=1)
    coef, *_ = np.linalg.lstsq(m, x, rcond=None)
    return coef, x - m @ coef


def refine(x, rate, f0, nh):
    best = (np.inf, f0)
    span = f0 * 0.05
    for step in (span / 10, span / 100, span / 1000, span / 10000):
        grid = np.linspace(best[1] - 10 * step if best[0] < np.inf else f0 - span, best[1] + 10 * step if best[0] < np.inf else f0 + span, 21)
        for f in grid:
            _, r = fit(x, rate, f, min(nh, 3))
            e = float(np.sum(r * r))
            if e < best[0]:
                best = (e, f)
    return best[1]


def peak(x, rate):
    w = np.hanning(len(x))
    s = np.abs(np.fft.rfft(x * w, n=len(x) * 8))
    return float(np.argmax(s[1:]) + 1) * rate / (len(x) * 8)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("wav")
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--length", type=float, default=0.5)
    ap.add_argument("--f0", type=float, default=0.0)
    ap.add_argument("--harmonics", type=int, default=12)
    ap.add_argument("--channel", default="M")
    ap.add_argument("--windows", type=int, default=1)
    ap.add_argument("--csv", default="")
    ap.add_argument("--label", default="")
    ap.add_argument("--peaks", type=int, default=0, help="print the N strongest spectral peaks of the window (Hz, dB re the strongest) and exit")
    a = ap.parse_args()
    try:
        rate, x = load(a.wav, a.channel)
    except Exception as e:  # noqa: BLE001
        print(f"cannot read {a.wav}: {e}", file=sys.stderr)
        return 1
    n = int(a.length * rate)
    if a.peaks:
        seg = x[int(a.start * rate): int(a.start * rate) + n]
        s = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), n=len(seg) * 4))
        fr = np.arange(len(s)) * rate / (len(seg) * 4)
        idx = [i for i in range(1, len(s) - 1) if s[i] > s[i - 1] and s[i] >= s[i + 1]]
        idx = sorted(idx, key=lambda i: -s[i])[: a.peaks]
        print(" ".join(f"{fr[i]:.1f}Hz:{20 * np.log10(s[i] / s[idx[0]]):.1f}" for i in idx))
        return 0
    s0 = int(a.start * rate)
    results = []
    for w in range(a.windows):
        seg = x[s0 + w * n: s0 + (w + 1) * n]
        if len(seg) < n:
            break
        f0 = a.f0 if a.f0 > 0 else peak(seg, rate)
        f = refine(seg, rate, f0, a.harmonics)
        coef, res = fit(seg, rate, f, a.harmonics)
        amp = np.hypot(coef[0::2], coef[1::2])
        ph = np.arctan2(-coef[1::2], coef[0::2])
        results.append((f, amp, ph, float(np.sqrt(np.mean(res * res)))))
    if not results:
        print("window beyond the file", file=sys.stderr)
        return 1
    f, amp, ph, rr = results[0]
    db = lambda v: 20 * np.log10(max(v, 1e-12))
    hs = " ".join(f"{db(amp[k] / amp[0]):+.1f}" for k in range(1, a.harmonics))
    thd = db(float(np.sqrt(np.sum(amp[1:] ** 2))) / amp[0])
    spread = ""
    if len(results) > 1:
        fs = [r[0] for r in results]
        lv = [db(r[1][0]) for r in results]
        spread = f" f0 {min(fs):.3f}..{max(fs):.3f} fund {min(lv):.2f}..{max(lv):.2f}"
    print(f"{a.label or a.wav} f0={f:.3f} fund={db(amp[0] * 1.0):.2f}dBpk(amp {amp[0]:.5f}) h2..h{a.harmonics}: {hs} thd={thd:.1f} resid={db(rr / (amp[0] / np.sqrt(2))):.1f}{spread}")
    if a.csv:
        with open(a.csv, "a") as fh:
            for k in range(a.harmonics):
                fh.write(f"{a.label},{f:.4f},{k + 1},{amp[k]:.8f},{np.degrees(ph[k] - (k + 1) * ph[0]):.3f}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
