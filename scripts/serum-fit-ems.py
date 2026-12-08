#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit the 4-pole coupled ladder transfer of the source LadderEMS voice filter to sine-sweep gains.

Usage: scripts/serum-fit-ems.py CSV --reso CASE=RES[,CASE=RES...] [--floor -75] [--sr 48000] [--fix-poles] [--column ref|native] [--fmin HZ]
  CSV rows are `case,key,hz,ref_db,native_db` (the Sub plays an octave below the key: the swept frequency is hz/2).
  --reso gives the resonance knob fraction (0..1) of every case. Fits one cutoff per case, the four pole ratios,
  the feedback factor (k = kc * reso) and the passband gain to the reference gains above --floor dB, and prints them
  with the rms error of the fit and of the current native law passed as --native-law FC1,FC2.. (optional). Exit 0."""
import argparse
import math
from collections import defaultdict

import numpy as np
from scipy.optimize import least_squares


def response_db(f, fc, poles, k, g0_db, sr):
    u = 1j * np.tan(np.pi * f / sr)
    prod = np.ones_like(u)
    for p in poles:
        gi = math.tan(math.pi * min(fc * p, 0.49 * sr) / sr)
        prod = prod * (1.0 + u / gi)
    return g0_db + 20.0 * np.log10(np.abs((1.0 + k) / (prod + k)))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("csv")
    ap.add_argument("--reso", required=True)
    ap.add_argument("--floor", type=float, default=-75.0)
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--fix-poles", action="store_true")
    ap.add_argument("--fmin", type=float, default=0.0)
    ap.add_argument("--column", choices=("ref", "native"), default="ref")
    a = ap.parse_args()
    reso = {kv.split("=")[0]: float(kv.split("=")[1]) for kv in a.reso.split(",")}
    data = defaultdict(list)
    for line in open(a.csv):
        p = line.strip().split(",")
        if len(p) < 5 or p[0] not in reso:
            continue
        f = float(p[2]) / 2.0
        v = float(p[3] if a.column == "ref" else p[4])
        if v > a.floor and f >= a.fmin:
            data[p[0]].append((f, v))
    cases = sorted(data)
    poles0 = np.array([0.07016, 1.04656, 2.89665, 4.74896])
    fc0 = {c: 150.0 * (1 + i) for i, c in enumerate(cases)}

    def unpack(x):
        fcs = np.exp(x[:len(cases)])
        poles = poles0 if a.fix_poles else np.exp(x[len(cases):len(cases) + 4])
        kc, g0 = x[-2], x[-1]
        return fcs, poles, kc, g0

    def resid(x):
        fcs, poles, kc, g0 = unpack(x)
        out = []
        for i, c in enumerate(cases):
            f = np.array([d[0] for d in data[c]])
            r = np.array([d[1] for d in data[c]])
            out.append(response_db(f, fcs[i], poles, kc * reso[c], g0, a.sr) - r)
        return np.concatenate(out)

    x0 = np.concatenate([np.log([fc0[c] for c in cases]), np.log(poles0), [35.9, 1.0]])
    sol = least_squares(resid, x0, x_scale=0.1)
    fcs, poles, kc, g0 = unpack(sol.x)
    r = resid(sol.x)
    print(f"rms {math.sqrt(np.mean(r ** 2)):.3f} dB over {len(r)} points")
    print("poles", " ".join(f"{p:.5f}" for p in poles), f"kc {kc:.3f} g0 {g0:.3f} dB")
    for c, f in zip(cases, fcs):
        print(f"  {c}: fc {f:.2f} Hz")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
