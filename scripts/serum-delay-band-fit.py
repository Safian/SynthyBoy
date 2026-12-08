#!/usr/bin/env python3
# SynthyBoy - fit the band filter of the first delay echo from a dry capture and an echo capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-delay-band-fit.py DRY.wav ECHO.wav [--dry-start-ms 40] [--wet-start-ms 290] [--len-ms 120] [--order 1] [--channel 0]

Measures |H(f)| of the first echo at the harmonics of the dry note (echo spectrum over dry spectrum) and fits
G * highpass(fHp) * lowpass(fLp) of the given order. Prints the measured table and the fitted G (dB), fHp and fLp (Hz),
with the residual in dB. Several ECHO files can be given (one fit each).
"""
import argparse

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares


def to_float(a):
    return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)


def response(dry, echo, rate, args):
    d0, w0, n = (int(rate * v * 0.001) for v in (args.dry_start_ms, args.wet_start_ms, args.len_ms))
    ds = dry[d0:d0 + n, args.channel]
    ws = echo[w0:w0 + n, args.channel]
    f = np.fft.rfftfreq(n, 1.0 / rate)
    zd, zw = np.fft.rfft(ds), np.fft.rfft(ws)
    mags = np.abs(zd)
    step = max(int(100.0 / (f[1] - f[0])), 1)
    peaks = []
    for k in np.argsort(mags)[::-1]:
        if f[k] < 60.0 or mags[k] < mags.max() * 0.004 or any(abs(int(k) - p) < step for p in peaks):
            continue
        peaks.append(int(k))
        if len(peaks) >= 60:
            break
    peaks.sort()
    return f[peaks], 20 * np.log10(np.maximum(np.abs(zw[peaks]) / mags[peaks], 1e-6))


def model_bp(params, f, order):
    gain, lf0, lq = params
    x = f / 10 ** lf0
    return gain + 10 * np.log10(1.0 / (1.0 + (10 ** lq) ** 2 * (x - 1.0 / x) ** 2))


def model(params, f, order):
    gain, lhp, llp = params
    hp = 1.0 / (1.0 + (10 ** lhp / f) ** 2) ** (order / 2.0)
    lp = 1.0 / (1.0 + (f / 10 ** llp) ** 2) ** (order / 2.0)
    return gain + 20 * np.log10(hp * lp)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dry")
    ap.add_argument("echoes", nargs="+")
    ap.add_argument("--dry-start-ms", type=float, default=40.0)
    ap.add_argument("--wet-start-ms", type=float, default=290.0)
    ap.add_argument("--len-ms", type=float, default=120.0)
    ap.add_argument("--order", type=float, default=1.0)
    ap.add_argument("--channel", type=int, default=0)
    ap.add_argument("--ref", help="a reference echo capture: print each echo's offset and rms difference to it instead of a fit")
    ap.add_argument("--bp", action="store_true", help="fit a 2nd-order band pass (G, f0, Q) instead of the high-pass x low-pass pair")
    ap.add_argument("--table",action="store_true", help="print the measured (Hz, dB) pairs")
    args = ap.parse_args()
    rate, dry = wavfile.read(args.dry)
    dry = to_float(dry)
    href = None
    if args.ref:
        _, ref_echo = wavfile.read(args.ref)
        _, href = response(dry, to_float(ref_echo), rate, args)
    for path in args.echoes:
        _, echo = wavfile.read(path)
        f, h = response(dry, to_float(echo), rate, args)
        if href is not None:
            diff = h - href
            print(f"{path.split('/')[-1]:36s} offset {np.mean(diff):+6.2f} dB  rms about offset {np.std(diff):5.2f} dB  max {np.max(np.abs(diff - np.mean(diff))):5.2f} dB")
            continue
        if args.table:
            print(" ".join(f"{x:.0f}:{y:.1f}" for x, y in zip(f, h)))
        if args.bp:
            fit = min((least_squares(lambda p: model_bp(p, f, 1) - h, [g0, np.log10(f0), np.log10(q0)]) for g0 in (0.0, 3.0) for f0 in (300.0, 700.0, 1500.0) for q0 in (0.3, 1.0, 3.0)), key=lambda r: r.cost)
            gain, lf0, lq = fit.x
            print(f"{path.split('/')[-1]:20s} BP: G {gain:+6.2f} dB  f0 {10 ** lf0:8.1f} Hz  Q {10 ** lq:6.3f}  rms {float(np.sqrt(np.mean(fit.fun ** 2))):5.2f} dB")
            continue
        fit = min((least_squares(lambda p: model(p, f, args.order) - h, [g0, np.log10(a0), np.log10(b0)]) for g0 in (0.0, 6.0, 12.0) for a0 in (60.0, 300.0, 900.0, 1500.0) for b0 in (300.0, 500.0, 2000.0, 9000.0)), key=lambda r: r.cost)
        gain, lhp, llp = fit.x
        rms = float(np.sqrt(np.mean(fit.fun ** 2)))
        print(f"{path.split('/')[-1]:28s} order {args.order:g}: G {gain:+6.2f} dB  fHp {10 ** lhp:8.1f} Hz  fLp {10 ** llp:8.1f} Hz  rms {rms:5.2f} dB  |H| {np.round(h[::6], 1).tolist()}")


if __name__ == "__main__":
    main()
