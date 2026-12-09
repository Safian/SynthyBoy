#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a peak limiter followed by a soft saturator to the harmonics of a rising level sine (the CSV of scripts/serum-dist-sine.sh).

Usage: scripts/serum-dist-model-fit.py CSV [CSV ...] [--f0 110.001] [--start s,L,n,T,rate] [--fix rate=26] [--harmonics 9] [--show]
  Model: e = peak follower of |x| (instant attack, release RATE dB per second), g = min(1, T / e), z = g x, y = sat(z) with
  sat(z) = S z / (1 + (|S z| / L)^N)^(1 / N). x = A cos(2 pi f0 t) is simulated 4 times oversampled over four cycles; the harmonics of the last cycle are compared with the CSV (re part, k = 1 .. --harmonics).
  The least squares fit (Nelder-Mead) minimises the sum over levels and harmonics of (model - data)^2 / (0.02 + |data|). Prints one line per CSV: the parameters, the rms error and the
  fundamental and third harmonic error in dB at the loudest level; --show lists model against data per level. --fix NAME=V keeps a parameter. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.optimize import minimize

NAMES = ["S", "L", "N", "T", "rate"]
FS = 192000.0


def harmonics(p, A, f0, nh, model="limsat"):
    S, L, N, T, rate = p
    n = int(round(FS / f0))
    t = np.arange(4 * n) / FS
    x = A * np.cos(2 * np.pi * f0 * t)
    d = 10 ** (-rate / 20.0 / FS)
    idx = np.arange(len(x))
    lg = np.log(np.maximum(np.abs(x), 1e-9)) - idx * np.log(d)
    e = np.exp(np.maximum.accumulate(lg) + idx * np.log(d))
    g = np.minimum(1.0, T / np.maximum(e, 1e-9))
    z = S * g * x
    y = L * np.sin(z) if model == "sine" else z / (1.0 + (np.abs(z) / L) ** N) ** (1.0 / N)
    seg = y[3 * n:4 * n]
    th = 2 * np.pi * np.arange(n) / n
    return np.array([2.0 * np.mean(seg * np.cos(k * th)) for k in range(1, nh + 1)])


def load(path, nh):
    d = np.genfromtxt(path, delimiter=",", names=True)
    out = {}
    for t, A, k, re in zip(d["t"], d["A"], d["k"].astype(int), d["re"]):
        if k <= nh:
            out.setdefault(round(float(A), 5), {}).setdefault(k, []).append(re)
    return {A: np.array([np.mean(v[k]) for k in range(1, nh + 1)]) for A, v in out.items()}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv", nargs="+")
    ap.add_argument("--f0", type=float, default=110.001)
    ap.add_argument("--start", default="3.5,1.6,2,0.65,26")
    ap.add_argument("--fix", action="append", default=[])
    ap.add_argument("--harmonics", type=int, default=9)
    ap.add_argument("--show", action="store_true")
    ap.add_argument("--model", default="limsat", help="limsat (limiter and soft saturator) or sine (y = L sin (S g x), N unused)")
    a = ap.parse_args()
    fixed = {k: float(v) for k, v in (s.split("=") for s in a.fix)}
    for path in a.csv:
        try:
            data = load(path, a.harmonics)
        except Exception as e:  # noqa: BLE001
            print(f"cannot read {path}: {e}", file=sys.stderr)
            return 1
        start = [float(v) for v in a.start.split(",")]
        free = [i for i, nme in enumerate(NAMES) if nme not in fixed]
        for nme, v in fixed.items():
            start[NAMES.index(nme)] = v

        def full(q):
            p = list(start)
            for i, v in zip(free, q):
                p[i] = abs(v) if NAMES[i] != "T" else abs(v)
            return p

        def cost(q):
            p = full(q)
            tot = 0.0
            for A, dk in data.items():
                m = harmonics(p, A, a.f0, a.harmonics, a.model)
                tot += float(np.sum((m - dk) ** 2 / (0.02 + np.abs(dk))))
            return tot

        best = None
        for scale in (1.0, 0.7, 1.4):
            q0 = [start[i] * (scale if NAMES[i] in ("T", "L") else 1.0) for i in free]
            r = minimize(cost, q0, method="Nelder-Mead", options={"xatol": 1e-4, "fatol": 1e-9, "maxiter": 1500})
            if best is None or r.fun < best.fun:
                best = r
        p = full(best.x)
        A1 = max(data)
        m = harmonics(p, A1, a.f0, a.harmonics)
        dk = data[A1]
        db = lambda u, v: 20 * np.log10(max(abs(u), 1e-6) / max(abs(v), 1e-6))
        print(f"{path.split('/')[-1]}: " + " ".join(f"{n}={v:.4f}" for n, v in zip(NAMES, p)) + f" cost={best.fun:.5f} loudest A={A1:.3f}: k1 {db(m[0], dk[0]):+.2f} dB k3 {db(m[2], dk[2]):+.2f} dB")
        if a.show:
            for A, dk in sorted(data.items()):
                m = harmonics(p, A, a.f0, a.harmonics, a.model)
                print(f"  A={A:.4f} " + " ".join(f"k{k}:{dk[k - 1]:+.4f}/{m[k - 1]:+.4f}" for k in (1, 3, 5, 7)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
