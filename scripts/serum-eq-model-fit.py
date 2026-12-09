#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit the band section of an imported equaliser gain table at the section rate: poles from (fc, Q), free numerator.

Usage: scripts/serum-eq-model-fit.py TABLE [--poles bilinear|matched] [--sr 96000] [--gain-db 19.0849] [--tau 0.231] [--loss 0.86] [--fix-q Q] [--fix-fc HZ] [--show]
  TABLE has the lines `f Hz  gain dB  phase deg` (serum-harmonic-gain.py output). The model is H = 1 + (A - 1) D S with D = exp (-j w tau) (1 - loss (w / pi)^2) and S
  a second order section with free numerator (b0, b1, b2) and the poles of an analog resonator at (fc, Q) mapped to the section rate by the bilinear transform with prewarping
  (cookbook) or by pole matching (z = exp (s T)). Prints fc, Q, the numerator, the DC gain of the denominator, w0 T, the rms and worst dB error of the gain and the phase rms. Exit 0.
"""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares
from scipy.signal import freqz


def read_table(path):
    rows = [l.split() for l in open(path) if len(l.split()) >= 3]
    return (np.array([float(r[0]) for r in rows]), np.array([float(r[1]) for r in rows]), np.array([float(r[2]) for r in rows]))


def denominator(poles, fc, q, sr, order1=False):
    if order1:
        return np.array([1.0, -np.exp(-2.0 * np.pi * fc / sr), 0.0])
    if poles == "matched":
        om = 2.0 * np.pi * fc
        sig = om / (2.0 * q)
        wd = om * np.sqrt(max(1.0 - 1.0 / (4.0 * q * q), 1e-9))
        r = np.exp(-sig / sr)
        return np.array([1.0, -2.0 * r * np.cos(wd / sr), r * r])
    w0 = 2.0 * np.pi * fc / sr
    al = np.sin(w0) / (2.0 * q)
    return np.array([1.0, -2.0 * np.cos(w0) / (1.0 + al), (1.0 - al) / (1.0 + al)])


def mzt_numerator(kind, den, w0t, zinf):
    dc = den.sum()
    if kind == "HP":
        return dc / (w0t * w0t) * np.array([1.0, -2.0, 1.0])
    if kind == "LP":
        p = np.polymul([1.0, -zinf], [1.0, -zinf])
        return dc * p / p.sum() if abs(p.sum()) > 1e-9 else dc * p
    p = np.polymul([1.0, -1.0], [1.0, -zinf])
    return dc / (w0t * (1.0 - zinf)) * p


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("table")
    ap.add_argument("--poles", choices=["bilinear", "matched"], default="bilinear")
    ap.add_argument("--sr", type=float, default=96000.0)
    ap.add_argument("--gain-db", type=float, default=19.0849)
    ap.add_argument("--tau", type=float, default=0.231)
    ap.add_argument("--loss", type=float, default=0.86)
    ap.add_argument("--fix-q", type=float)
    ap.add_argument("--fix-fc", type=float)
    ap.add_argument("--show", action="store_true")
    ap.add_argument("--mzt", choices=["HP", "LP", "BP"], help="numerator by the matched z rule instead of free: zeros at infinity at z = -1, finite zeros at z = 1, gain matched at low frequency (HP: dc / w0T^2, LP: dc / 4 (1 + z^-1)^2, BP: dc / (2 w0T) (1 - z^-2))")
    ap.add_argument("--zinf", type=float, default=-1.0, help="where the zeros at infinity go (default -1)")
    ap.add_argument("--shape", choices=["LP", "BP", "HP"], help="numerator with few free parameters: LP dc [b, 1 - 2b, b] (b), BP kappa dc / w0T (1 - z^-1)(1 + rho z^-1) (kappa, rho), HP eta dc / w0T^2 (1 - z^-1)^2 (eta)")
    ap.add_argument("--order1", action="store_true", help="first order section: den 1 - p z^-1 with p = exp (-w0 T), numerator (b0, b1) free")
    ap.add_argument("--free-d", action="store_true", help="tau and loss are free too (start at the given values)")
    a = ap.parse_args()
    hz, db, ph = read_table(a.table)
    w = 2.0 * np.pi * hz / a.sr
    d = np.exp(-1j * w * a.tau) * (1.0 - a.loss * (w / np.pi) ** 2)
    amp = 10.0 ** (a.gain_db / 20.0)
    nonlocal_d = [d]

    def unpack(x):
        p = list(x)
        if a.free_d:
            a.tau, a.loss = p.pop(0), p.pop(0)
            nonlocal_d[0] = np.exp(-1j * w * a.tau) * (1.0 - a.loss * (w / np.pi) ** 2)
        fc = a.fix_fc if a.fix_fc is not None else p.pop(0)
        q = a.fix_q if a.fix_q is not None else p.pop(0)
        return fc, q, np.array(p)

    def model(x):
        fc, q, num = unpack(x)
        den = denominator(a.poles, fc, q, a.sr, a.order1)
        if a.mzt:
            num = mzt_numerator(a.mzt, den, 2.0 * np.pi * fc / a.sr, a.zinf)
        if a.shape:
            dc, w0t = den.sum(), 2.0 * np.pi * fc / a.sr
            if a.shape == "LP":
                num = dc * np.array([num[0], 1.0 - 2.0 * num[0], num[0]])
            elif a.shape == "BP":
                num = num[0] * dc / w0t * np.array([1.0, num[1] - 1.0, -num[1]])
            else:
                num = num[0] * dc / (w0t * w0t) * np.array([1.0, -2.0, 1.0])
        if a.order1:
            num = np.array([num[0], num[1], 0.0])
        _, s = freqz(num, den, worN=w)
        return 1.0 + (amp - 1.0) * nonlocal_d[0] * s, fc, q, num, den

    def resid(x):
        h = model(x)[0]
        e = 20 * np.log10(np.maximum(np.abs(h), 1e-9)) - db
        pe = (np.degrees(np.angle(h)) - ph + 180.0) % 360.0 - 180.0
        return np.concatenate([e, 0.1 * pe])

    best = None
    for fc in (60.0, 300.0, 1000.0, 3000.0, 8000.0, 16000.0, 22000.0):
        for q in (1.5, 3.0, 5.0):
            for num0 in ([0.9, -1.8, 0.9], [0.07, 0.86, 0.07], [0.45, -0.3, -0.15]):
                x0, lo, hi = [], [], []
                if a.free_d:
                    x0 += [a.tau, a.loss]; lo += [-1.5, -2.0]; hi += [1.5, 3.0]
                if a.fix_fc is None:
                    x0.append(fc); lo.append(10.0); hi.append(0.49 * a.sr)
                if a.fix_q is None:
                    x0.append(q); lo.append(0.2); hi.append(40.0)
                dc0 = denominator(a.poles, fc if a.fix_fc is None else a.fix_fc, q if a.fix_q is None else a.fix_q, a.sr).sum()
                if a.mzt:
                    num0 = []
                if a.shape:
                    num0 = {"LP": [0.08], "BP": [0.75, 0.5], "HP": [1.0]}[a.shape]
                    dc0 = 1.0
                x0 += list(np.array(num0) * dc0); lo += [-2000.0] * len(num0); hi += [2000.0] * len(num0)
                try:
                    r = least_squares(resid, x0, bounds=(lo, hi))
                except ValueError:
                    continue
                if best is None or r.cost < best.cost:
                    best = r
    h, fc, q, num, den = model(best.x)
    dtxt = f"  tau {a.tau:.3f} loss {a.loss:.3f}" if a.free_d else ""
    e = 20 * np.log10(np.maximum(np.abs(h), 1e-9)) - db
    pe = (np.degrees(np.angle(h)) - ph + 180.0) % 360.0 - 180.0
    dc = den.sum()
    print(f"fc {fc:.1f} Hz  Q {q:.3f}  num [{num[0]:+.5f} {num[1]:+.5f} {num[2]:+.5f}]  dc {dc:.5f}  w0T {2 * np.pi * fc / a.sr:.4f}  rms {np.sqrt(np.mean(e ** 2)):.2f} dB  worst {np.max(np.abs(e)):.2f} dB  phase rms {np.sqrt(np.mean(pe ** 2)):.1f} deg{dtxt}")
    if a.show:
        for f, d0, p0, m in zip(hz, db, ph, h):
            print(f"{f:9.1f} {d0:+7.2f} {20 * np.log10(abs(m)):+7.2f}  {p0:+7.1f} {np.degrees(np.angle(m)):+7.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
