#!/usr/bin/env python3
# SynthyBoy - fit an allpass cascade with a rotation and a delay to a wet capture in the time domain (identical input).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-allpass-tdfit.py FIT.json DRY.wav WET.wav OUT.json [--start S] [--end S] [--channel L|R] [--iters N] [--free-n N] [--decim K]

The model is y = Re[ IFFT( FFT(A x) e^{j phi} e^{-j w D} ) ] with A the cascade of first-order allpass sections of FIT.json (corner_hz, as scripts/serum-allpass-fit.py
writes it), phi the phase rotation of every positive frequency (an ideal Hilbert rotation, DC and Nyquist take cos phi) and D a delay in samples. FIT.json gives the start
values (its delay and const_deg are the start of D and phi when present). The corners (log), phi and D are fitted by least squares of y - WET over [start, end] (seconds,
the capture of DRY aligned with WET). OUT.json gets corner_hz, delay, phi_deg and the rms error; the unit-less relative error 20 log10(rms(y - wet) / rms(wet)) is printed.
Exit 0; 1 on a bad file."""
import argparse
import json
import sys

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares
from scipy.signal import lfilter


def load(path, ch):
    rate, a = wavfile.read(path)
    a = a.astype(np.float64) / (float(np.iinfo(a.dtype).max + 1) if a.dtype.kind == "i" else 1.0)
    a = a.reshape(-1, 1) if a.ndim == 1 else a
    return rate, a[:, 0 if ch == "L" else -1]


def render(x, rate, nfft, ramp_w, corners, phi, delay):
    y = x
    for fc in corners:
        t = np.tan(np.pi * fc / rate)
        c = (t - 1) / (1 + t)
        y = lfilter([c, 1.0], [1.0, c], y)
    spec = np.fft.rfft(y, nfft)
    rot = np.exp(1j * phi * np.ones_like(ramp_w))
    rot[0] = np.cos(phi)
    rot[-1] = np.cos(phi)
    spec = spec * rot * np.exp(-1j * ramp_w * delay)
    return np.fft.irfft(spec, nfft)[:len(x)]


def main():
    ap = argparse.ArgumentParser(description="time domain fit of an allpass cascade with rotation and delay")
    ap.add_argument("fit")
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("out")
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--channel", default="L", choices=["L", "R"])
    ap.add_argument("--iters", type=int, default=60)
    ap.add_argument("--fix-corners", action="store_true", help="fit only phi and D")
    a = ap.parse_args()
    try:
        fit = json.load(open(a.fit))
        rate, x = load(a.dry, a.channel)
        _, w = load(a.wet, a.channel)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = min(len(x), len(w))
    s, e = int(a.start * rate), int((a.end if a.end > 0 else n / rate) * rate)
    x, w = x[:e], w[:e]
    nfft = 1 << int(np.ceil(np.log2(len(x) + 8192)))
    ramp_w = 2 * np.pi * np.arange(nfft // 2 + 1) / nfft
    c0 = np.array(fit["corner_hz"], dtype=float)
    phi0 = np.radians(fit.get("phi_deg", 0.0))
    d0 = float(fit.get("delay", 0.0))
    lim = np.log(rate * 0.49)

    def unpack(p):
        if a.fix_corners:
            return c0, p[0], p[1]
        return np.exp(np.clip(p[:len(c0)], -0.5, lim)), p[-2], p[-1]

    def resid(p):
        corners, phi, delay = unpack(p)
        y = render(x, rate, nfft, ramp_w, corners, phi, delay)
        return (y[s:e] - w[s:e])

    p0 = np.array([phi0, d0]) if a.fix_corners else np.concatenate([np.log(c0), [phi0, d0]])
    best = None
    for phi_start in (phi0, phi0 + np.pi / 2, phi0 - np.pi / 2, phi0 + np.pi):
        q = p0.copy()
        q[-2] = phi_start
        r = least_squares(resid, q, method="trf", max_nfev=a.iters, x_scale="jac")
        if best is None or r.cost < best.cost:
            best = r
    corners, phi, delay = unpack(best.x)
    ref = np.sqrt(np.mean(w[s:e] ** 2))
    err = np.sqrt(2 * best.cost / (e - s))
    print("corner Hz: " + ", ".join(f"{v:.3f}" for v in np.sort(corners)))
    print(f"phi {np.degrees(phi) % 360:.3f} deg  delay {delay:.4f} samples  relative error {20 * np.log10(err / ref + 1e-12):.2f} dB")
    with open(a.out, "w") as fh:
        json.dump({"corner_hz": [float(v) for v in np.sort(corners)], "delay": float(delay), "phi_deg": float(np.degrees(phi) % 360), "rel_err_db": float(20 * np.log10(err / ref + 1e-12))}, fh)
    return 0


if __name__ == "__main__":
    sys.exit(main())
