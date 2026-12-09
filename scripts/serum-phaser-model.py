#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Frequency domain model of the imported phaser against a measured gain table (`f Hz  gain dB  phase deg`).

Usage: scripts/serum-phaser-model.py TABLE.txt --cutoff HZ --reso PERCENT [--stages N] [--rate R] [--loop-stages M] [--loop-delay D] [--dry s|x] [--positive] [--sr HZ]
  N bilinear one pole all-pass sections of cutoff HZ at R times --sr (rate R = 2: 96 kHz); output 0.5 (dry -/+ P s) / (1 + k) with k = reso / 100 and the loop node
  s = x / (1 -/+ k A^M e^{-j w D / sr}) (M = --loop-stages, default N; D the loop delay in samples of --sr). --dry s: the dry part of the output is read from s, x: from the input. n: the dry part is x / (1 + k) and the wet part P s is not divided (the measured source form).
  Prints the rms of model against table in dB (gain) and degrees (phase) over the rows below 0.45 sr, and with --rows the per frequency values (every 12th row). Exit 0.
"""
import argparse

import numpy as np


def read(path):
    d = {}
    for l in open(path):
        p = l.split()
        if len(p) >= 3:
            d.setdefault(round(float(p[0]), 1), []).append(10 ** (float(p[1]) / 20) * np.exp(1j * np.radians(float(p[2]))))
    f = np.array(sorted(d))
    return f, np.array([np.mean(d[x]) for x in f])


def stage(f, fc, sr):
    g = np.tan(np.pi * fc / sr)
    c = (1 - g) / (1 + g)
    zi = np.exp(-1j * 2 * np.pi * f / sr)
    return (zi - c) / (1 - c * zi)


def model(f, a, sr):
    s2 = sr * a.rate
    A = stage(f, a.cutoff, s2)
    n = a.stages
    m = a.loop_stages if a.loop_stages is not None else n
    k = a.reso / 100.0
    sgn = 1.0 if a.positive else -1.0
    P = A ** n
    loop = k * A ** m * np.exp(-1j * 2 * np.pi * f * a.loop_delay / sr)
    s = 1 / (1 - sgn * loop)
    if a.dry == "n":
        return 0.5 * (1.0 / (1 + k) + sgn * P * s)
    dry = s if a.dry == "s" else 1.0
    return 0.5 * (dry + sgn * P * s) / (1 + k)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("table")
    ap.add_argument("--cutoff", type=float, required=True)
    ap.add_argument("--reso", type=float, required=True)
    ap.add_argument("--stages", type=int, default=8)
    ap.add_argument("--rate", type=float, default=2.0)
    ap.add_argument("--loop-stages", type=int)
    ap.add_argument("--loop-delay", type=float, default=0.0)
    ap.add_argument("--dry", choices=("s", "x", "n"), default="s")
    ap.add_argument("--positive", action="store_true")
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--rows", action="store_true")
    ap.add_argument("--fit-cutoff", action="store_true", help="fit the cutoff (the --cutoff value is the start) over the complex table with the dry mode n and the loop delay 0.5")
    ap.add_argument("--search", action="store_true", help="scan dry, loop stages, loop delay and feedback sign; best five by complex error with a free real output gain")
    a = ap.parse_args()
    f, h = read(a.table)
    sel = f < 0.45 * a.sr
    f, h = f[sel], h[sel]
    if a.fit_cutoff:
        from scipy.optimize import least_squares

        a.dry, a.loop_delay = "n", 0.5

        def resid(p):
            a.cutoff = p[0]
            m = model(f, a, a.sr)
            e = np.log(np.abs(m) / np.abs(h)) + 0
            return np.r_[e, np.angle(m / h)]

        best = min((least_squares(resid, [c0], bounds=(1.0, 30000.0)) for c0 in np.geomspace(30.0, 20000.0, 160)), key=lambda r: r.cost)
        print(f"fitted cutoff {best.x[0]:.2f} Hz  rms {np.sqrt(2 * best.cost / (2 * len(f))):.3f}")
        return 0
    if a.search:
        out = []
        for dry in ("s", "x"):
            for pos in (True, False):
                for m in range(0, a.stages + 1):
                    for d in np.arange(0.0, 2.01, 0.125):
                        a.dry, a.positive, a.loop_stages, a.loop_delay = dry, pos, m, d
                        mm = model(f, a, a.sr)
                        gdb = np.mean(20 * np.log10(np.abs(h) / np.abs(mm)))
                        g = 10 ** (gdb / 20)
                        e = np.sqrt(np.mean(np.abs(g * mm - h) ** 2 / np.abs(h) ** 2))
                        out.append((e, dry, pos, m, d, g))
        for e, dry, pos, m, d, g in sorted(out)[:5]:
            print(f"rel err {e:.3f}  dry {dry}  sign {'+' if pos else '-'}  loop stages {m}  delay {d:.3f}  output gain {g:.3f}")
        return 0
    m = model(f, a, a.sr)
    db = 20 * np.log10(np.abs(m) / np.abs(h))
    deg = np.degrees(np.angle(m / h))
    print(f"rows {len(f)}  rms {np.sqrt(np.mean(db ** 2)):.2f} dB  {np.sqrt(np.mean(deg ** 2)):.1f} deg")
    if a.rows:
        for i in range(0, len(f), 12):
            print(f"{f[i]:9.1f}  ref {20 * np.log10(abs(h[i])):+7.2f} {np.degrees(np.angle(h[i])):+7.1f}   model {20 * np.log10(abs(m[i])):+7.2f} {np.degrees(np.angle(m[i])):+7.1f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
