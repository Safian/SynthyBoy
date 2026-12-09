#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a free second order section (five coefficients) to the complex gain table of a held-note capture and print its poles and zeros.

Usage: scripts/serum-fit-biquad-free.py TABLE|--synth TAU,LOSS [--sr 48000] [--fmin HZ] [--fmax HZ] [--order N] [--starts N] [--delay SAMPLES]
  TABLE has the lines `f Hz  gain dB  phase deg` (serum-harmonic-gain.py output). The model is H(z) = (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2)
  (--order 2) or the same with a first order section more (--order 3: three coefficients each, a third order section); the residual is the complex
  logarithm of model over measurement (dB and radians). --delay D multiplies the model by z^-D (a fractional sample delay, default 0). Prints the
  pole and zero pairs as `frequency Hz, radius, Q` (Q = 1 / (2 (1 - r)) of the pair, valid near the unit circle), the rms of the dB error and the worst. Exit 0 / 1.
"""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares


def read(path, fmin, fmax):
    rows = []
    for line in open(path):
        p = line.split()
        if len(p) >= 3:
            try:
                rows.append((float(p[0]), float(p[1]), float(p[2])))
            except ValueError:
                pass
    rows = [r for r in rows if fmin <= r[0] <= fmax and abs(r[1]) > 1e-6]
    f = np.array([r[0] for r in rows])
    h = 10 ** (np.array([r[1] for r in rows]) / 20) * np.exp(1j * np.radians([r[2] for r in rows]))
    return f, h


def model(x, w, order, delay):
    n = order
    b = x[:n + 1]
    a = np.concatenate([[1.0], x[n + 1:]])
    z1 = np.exp(-1j * w)
    num = sum(b[k] * z1 ** k for k in range(n + 1))
    den = sum(a[k] * z1 ** k for k in range(n + 1))
    return num / den * z1 ** delay


def describe(x, order, sr):
    n = order
    b = x[:n + 1]
    a = np.concatenate([[1.0], x[n + 1:]])
    out = []
    for name, c in (("zeros", b), ("poles", a)):
        for r in np.roots(c):
            ang, rad = np.angle(r), abs(r)
            if ang < -1e-9:
                continue
            q = 1.0 / (2.0 * max(1e-9, 1.0 - rad)) if abs(ang) > 1e-6 else float("nan")
            out.append(f"  {name[:-1]:5s} f {ang / (2 * np.pi) * sr:9.1f} Hz  radius {rad:.4f}  Q {q:7.2f}" + ("  (real axis)" if abs(ang) < 1e-6 else ""))
    return "\n".join(out)


UNSTABLE_OK = False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("table", nargs="?")
    ap.add_argument("--synth", help="TAU,LOSS: ignore TABLE and fit the target exp (-j w tau) (1 - loss (w / pi)^2) on 200 frequencies up to 21.5 kHz")
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--fmin", type=float, default=0.0)
    ap.add_argument("--fmax", type=float, default=1e9)
    ap.add_argument("--order", type=int, default=2)
    ap.add_argument("--starts", type=int, default=60)
    ap.add_argument("--delay", type=float, default=0.0)
    ap.add_argument("--unstable", action="store_true", help="also accept fits with poles outside the unit circle (reported)")
    ap.add_argument("--fir", type=int, default=0, help="solve a plain FIR of this order (linear least squares on the complex response) instead of the rational fit")
    a = ap.parse_args()
    global UNSTABLE_OK
    UNSTABLE_OK = a.unstable
    if a.synth:
        tau, loss = (float(v) for v in a.synth.split(","))
        f = np.linspace(100.0, 21500.0, 200)
        h = np.exp(-1j * 2 * np.pi * f / a.sr * tau) * (1.0 - loss * (2 * f / a.sr) ** 2 * 1.0)
    else:
        f, h = read(a.table, a.fmin, a.fmax)
    if len(f) < 12:
        print("fewer than twelve rows", file=sys.stderr)
        return 1
    w = 2 * np.pi * f / a.sr
    n = a.order
    if a.fir:
        m = np.exp(-1j * np.outer(w, np.arange(a.fir + 1)))
        mm = np.vstack([m.real, m.imag])
        taps = np.linalg.lstsq(mm, np.concatenate([h.real, h.imag]), rcond=None)[0]
        e = 20 * np.log10(np.abs(m @ taps) / np.abs(h))
        print(f"fir {a.fir + 1} taps {np.round(taps, 5).tolist()}  rms {np.sqrt(np.mean(e ** 2)):.3f} dB  worst {np.max(np.abs(e)):.3f} dB  phase worst {np.degrees(np.max(np.abs(np.angle(m @ taps / h)))):.2f} deg")
        return 0
    rng = np.random.default_rng(1)

    def resid(x):
        m = model(x, w, n, a.delay)
        e = np.log(m / h)
        e = e.real + 1j * ((e.imag + np.pi) % (2 * np.pi) - np.pi)
        return np.concatenate([e.real, e.imag])
    best = None
    for _ in range(a.starts):
        x0 = np.concatenate([rng.normal(0.5, 0.5, n + 1), rng.uniform(-1, 1, n) * 0.5])
        try:
            r = least_squares(resid, x0, max_nfev=400)
        except Exception as exc:
            print(f"start failed: {exc}", file=sys.stderr)
            continue
        den_roots = np.roots(np.concatenate([[1.0], r.x[n + 1:]]))
        if np.any(np.abs(den_roots) >= 1.0) and not UNSTABLE_OK:
            continue
        if best is None or r.cost < best.cost:
            best = r
    if best is None:
        print("no stable fit", file=sys.stderr)
        return 1
    m = model(best.x, w, n, a.delay)
    e = 20 * np.log10(np.abs(m) / np.abs(h))
    print(f"rms {np.sqrt(np.mean(e ** 2)):.2f} dB  worst {np.max(np.abs(e)):.2f} dB  ({len(f)} rows)  b {np.round(best.x[:n + 1], 5).tolist()} a {np.round(best.x[n + 1:], 5).tolist()}")
    print(describe(best.x, n, a.sr))
    return 0


if __name__ == "__main__":
    sys.exit(main())
