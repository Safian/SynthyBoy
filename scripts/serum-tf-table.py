#!/usr/bin/env python3
# SynthyBoy - transfer function table (gain, phase, group delay, coherence) of a unit from a dry and a wet capture of the same noise.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-tf-table.py DRY.wav WET.wav [--start S] [--end S] [--channel L|R] [--cross-channel L|R] [--chain D,W] [--nfft N] [--points N] [--fmin HZ] [--fmax HZ] [--csv FILE]

Welch cross-spectrum estimate H = <Y X*> / <X X*> of a stationary noise probe (Hann windows of --nfft samples, half overlap) between --start and --end
seconds. Prints --points log-spaced frequencies as `f Hz  gain dB  phase deg  group delay ms  coherence`. A coherence far below 1 means the unit is not
linear and time-invariant on this probe (a frequency shift, a modulation, a nonlinearity). --cross-channel takes the wet from the other channel (the
L to R path). --csv also writes every bin (f, gain dB, phase deg, coherence). Exit 0; 1 on an unreadable file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, a = wavfile.read(path)
    a = a.astype(np.float64) / (float(np.iinfo(a.dtype).max + 1) if a.dtype.kind == "i" else 1.0)
    return (a.reshape(-1, 1) if a.ndim == 1 else a), rate


def main():
    ap = argparse.ArgumentParser(description="transfer function table from a dry and a wet noise capture")
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--channel", default="L", choices=["L", "R"])
    ap.add_argument("--cross-channel", default="", choices=["", "L", "R"])
    ap.add_argument("--nfft", type=int, default=16384)
    ap.add_argument("--points", type=int, default=40)
    ap.add_argument("--fmin", type=float, default=30.0)
    ap.add_argument("--fmax", type=float, default=18000.0)
    ap.add_argument("--csv", default="")
    ap.add_argument("--chain", default="", help="D,W: report P = (H - D) / W, the chain response of an output D dry + W P (for example 0.75,0.5 of the imported phaser at full wet)")
    a = ap.parse_args()
    try:
        (d, rate), (w, _) = load(a.dry), load(a.wet)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ci = lambda c: 0 if c == "L" else -1
    x = d[:, ci(a.channel)]
    y = w[:, ci(a.cross_channel or a.channel)]
    n = min(len(x), len(y))
    s, e = int(a.start * rate), int((a.end if a.end > 0 else n / rate) * rate)
    x, y = x[s:e], y[s:e]
    nf = a.nfft
    win = np.hanning(nf)
    sxx = np.zeros(nf // 2 + 1)
    syy = np.zeros(nf // 2 + 1)
    sxy = np.zeros(nf // 2 + 1, dtype=complex)
    count = 0
    for i in range(0, len(x) - nf, nf // 2):
        fx, fy = np.fft.rfft(x[i:i + nf] * win), np.fft.rfft(y[i:i + nf] * win)
        sxx += np.abs(fx) ** 2
        syy += np.abs(fy) ** 2
        sxy += fy * np.conj(fx)
        count += 1
    if count < 2:
        print("window too short for --nfft", file=sys.stderr)
        return 1
    h = sxy / np.maximum(sxx, 1e-30)
    if a.chain:
        dg, wg = (float(v) for v in a.chain.split(","))
        h = (h - dg) / wg
    coh = np.abs(sxy) ** 2 / np.maximum(sxx * syy, 1e-30)
    f = np.arange(len(h)) * rate / nf
    ph = np.unwrap(np.angle(h))
    gd = -np.gradient(ph, 2 * np.pi * f[1]) * 1000.0 if len(f) > 2 else np.zeros_like(ph)
    if a.csv:
        with open(a.csv, "w") as fh:
            fh.write("f_hz,gain_db,phase_deg,coherence\n")
            for i in range(len(f)):
                fh.write(f"{f[i]:.3f},{20 * np.log10(max(abs(h[i]), 1e-12)):.4f},{np.degrees(np.angle(h[i])):.3f},{coh[i]:.5f}\n")
    for fq in np.geomspace(a.fmin, a.fmax, a.points):
        i = int(round(fq / f[1]))
        lo, hi = max(i - 2, 1), min(i + 3, len(f))
        print(f"{f[i]:9.1f} Hz  {20 * np.log10(max(abs(h[i]), 1e-12)):7.2f} dB  {np.degrees(np.angle(h[i])):8.2f} deg  gd {np.mean(gd[lo:hi]):8.3f} ms  coh {coh[i]:.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
