#!/usr/bin/env python3
# SynthyBoy - least squares gains of fractional delay taps of the side signal of a stage, fitted on a white noise capture; scans the residual for further taps.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-tap-fit.py IN.wav OUT.wav --delays MS[,MS...] [--signal side|mid|left|right] [--from SEC] [--to SEC] [--scan N] [--max-ms T]

IN is the stereo input of the stage (stage off), OUT the stage output on the same noise. The target is the chosen signal of OUT (side = (L-R)/2) and the regressors are the mono input
(L+R)/2 delayed by each --delays value (milliseconds, fractional delays by FFT phase shift). Prints the gain of every tap, the fraction of the target power the taps explain and,
with --scan N, the N strongest remaining delays of the residual (cross-correlation peaks in ms). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    return rate, x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def delayed(x, samples):
    n = len(x)
    f = np.fft.rfft(x)
    w = np.exp(-2j * np.pi * np.fft.rfftfreq(n) * samples)
    return np.fft.irfft(f * w, n)


def main():
    ap = argparse.ArgumentParser(description="fractional delay tap gains of the side signal of a stage")
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--delays", default="")
    ap.add_argument("--signal", default="side", choices=["side", "mid", "left", "right"])
    ap.add_argument("--from", dest="t0", type=float, default=0.4)
    ap.add_argument("--to", dest="t1", type=float, default=1.9)
    ap.add_argument("--scan", type=int, default=0)
    ap.add_argument("--max-ms", type=float, default=250.0)
    ap.add_argument("--pairs", default="", help="groups of two delays A,B[;C,D...]: each group is one regressor (delayed A minus delayed B); with --track the gains are fitted per window")
    ap.add_argument("--refine", action="store_true", help="with --track: move every delay of the --pairs groups to the value that leaves the least residual (coordinate descent, 0.04 ms down to 0.0025 ms steps) and print them")
    ap.add_argument("--track", type=float, default=0.0, help="window length in seconds of the gain track of the --pairs groups over the whole capture")
    a = ap.parse_args()
    try:
        rate, x = load(a.inp)
        _, y = load(a.out)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(y))
    m = 0.5 * (x[:n, 0] + x[:n, 1])
    tgt = {"side": 0.5 * (y[:n, 0] - y[:n, 1]), "mid": 0.5 * (y[:n, 0] + y[:n, 1]), "left": y[:n, 0], "right": y[:n, 1]}[a.signal]
    i0, i1 = int(a.t0 * rate), min(int(a.t1 * rate), n)
    if a.track > 0 and a.pairs:
        groups = [[float(v) for v in g.split(",")] for g in a.pairs.split(";")]
        w = int(a.track * rate)

        def build(grp):
            return [delayed(m, g[0] * rate / 1000.0) - delayed(m, g[1] * rate / 1000.0) for g in grp]

        def residual(grp):
            rg = build(grp)
            tot = 0.0
            for s in range(i0, i1 - w + 1, w):
                A = np.stack([r[s:s + w] for r in rg], axis=1)
                g, *_ = np.linalg.lstsq(A, tgt[s:s + w], rcond=None)
                tot += float(np.sum((tgt[s:s + w] - A @ g) ** 2))
            return tot

        if a.refine:
            best = residual(groups)
            for step in (0.04, 0.02, 0.01, 0.005, 0.0025):
                moved = True
                while moved:
                    moved = False
                    for gi in range(len(groups)):
                        for k in range(2):
                            for sgn in (-1, 1):
                                trial = [list(g) for g in groups]
                                trial[gi][k] += sgn * step
                                r = residual(trial)
                                if r < best * 0.99999:
                                    best, groups, moved = r, trial, True
            print("delays " + ";".join(",".join(f"{v:.4f}" for v in g) for g in groups) + f"  residual {10 * np.log10(best / float(np.sum(tgt[i0:i1] ** 2)) + 1e-30):.2f} dB of the target")
        regs = build(groups)
        centres, angles, amps = [], [], []
        for s in range(i0, i1 - w + 1, w):
            A = np.stack([r[s:s + w] for r in regs], axis=1)
            g, *_ = np.linalg.lstsq(A, tgt[s:s + w], rcond=None)
            print(f"{s / rate:6.3f} s  " + "  ".join(f"{v:+.4f}" for v in g) + f"  amp {float(np.hypot(*g)):.4f}  angle {float(np.degrees(np.arctan2(g[-1], g[0]))):+8.2f}")
            centres.append((s + w / 2) / rate)
            angles.append(float(np.arctan2(g[-1], g[0])))
            amps.append(float(np.hypot(*g)))
        if len(centres) > 2:
            ang = np.unwrap(np.array(angles))
            slope, icpt = np.polyfit(np.array(centres), ang, 1)
            print(f"rotation {slope / (2 * np.pi):.4f} Hz, phase at t=0 {float(np.degrees(icpt)):+.2f} deg, mean amplitude {float(np.mean(amps)):.4f}, fit residual {float(np.degrees(np.std(ang - (slope * np.array(centres) + icpt)))):.2f} deg")
        return 0
    delays = [float(v) for v in a.delays.split(",") if v]
    cols = [delayed(m, d * rate / 1000.0)[i0:i1] for d in delays]
    t = tgt[i0:i1]
    p = float(np.mean(t ** 2)) + 1e-30
    res = t
    if cols:
        A = np.stack(cols, axis=1)
        g, *_ = np.linalg.lstsq(A, t, rcond=None)
        res = t - A @ g
        for d, v in zip(delays, g):
            print(f"{d:9.3f} ms  gain {v:+.4f}")
        print(f"explained {100 * (1 - float(np.mean(res ** 2)) / p):.2f} % of the {a.signal} power ({10 * np.log10(p):.2f} dB)")
    if a.scan > 0:
        seg = m[i0:i1]
        nfft = 1 << int(np.ceil(np.log2(2 * len(seg))))
        c = np.fft.irfft(np.fft.rfft(res, nfft) * np.conj(np.fft.rfft(seg, nfft)), nfft)
        norm = float(np.sum(seg ** 2))
        lags = np.arange(int(a.max_ms * rate / 1000.0))
        vals = c[lags] / norm
        order = np.argsort(-np.abs(vals))[:a.scan]
        for k in order:
            print(f"scan {lags[k] * 1000.0 / rate:9.3f} ms  gain {vals[k]:+.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
