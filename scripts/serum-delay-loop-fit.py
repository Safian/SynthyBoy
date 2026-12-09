#!/usr/bin/env python3
# SynthyBoy - fit the loop band of an imported delay (two bilinear one poles around the centre) to the echo-to-echo response of a source capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-delay-loop-fit.py WET.wav [WET2.wav ...] --freq HZ [--t0 1.0] [--period 0.5] [--len 0.12] [--echo 1] [--lo 300] [--hi 16000] [--sr 48000]

WET is the capture of a short burst through a feedback delay (as for scripts/serum-delay-loop-response.py): the energy of echo k + 1 over echo k per third-octave band between --lo and
--hi is the loop response of one pass in dB. The model is the imported loop band of the engine (LoopBand::setImported): the signal times a gain goes through a bilinear one pole low pass at
centre * 2^radius, the output is that signal minus the same signal through a bilinear one pole low pass at centre * 2^-radius, with centre = 1.06 x --freq. Free are the radius (octaves) and a
level offset (dB); the printed values are the best radius, the offset, the largest band error and the error per band. Several files give one fit each. Exit 0; 1 on a bad file."""
import argparse
import importlib.util
import os
import sys

import numpy as np
from scipy.optimize import least_squares

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("dlr", os.path.join(HERE, "serum-delay-loop-response.py"))
dlr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dlr)


def one_pole(f, hz, sr):
    g = np.tan(np.minimum(np.pi * hz / sr, 1.5533))
    G = g / (1.0 + g)
    z = np.exp(-2j * np.pi * f / sr)
    # y = lp + v, s' = lp + v with v = (x - s) G: transfer function of the trapezoidal one pole
    return G * (1.0 + z) / (1.0 - (1.0 - 2.0 * G) * z)


def band_response_db(f, centre, radius, offset_db, sr):
    hi = one_pole(f, centre * 2.0 ** radius, sr)
    lo = one_pole(f, centre * 2.0 ** -radius, sr)
    gain = centre * 2.0 ** -radius / (centre * 2.0 ** radius) + 1.0
    h = gain * hi * (1.0 - lo)
    return 20.0 * np.log10(np.abs(h) + 1e-30) + offset_db


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("wet", nargs="+")
    ap.add_argument("--freq", type=float, required=True)
    ap.add_argument("--t0", type=float, default=1.0)
    ap.add_argument("--period", type=float, default=0.5)
    ap.add_argument("--len", type=float, default=0.12)
    ap.add_argument("--echo", type=int, default=1)
    ap.add_argument("--lo", type=float, default=300.0)
    ap.add_argument("--hi", type=float, default=16000.0)
    ap.add_argument("--channel", default="left")
    a = ap.parse_args()
    for path in a.wet:
        try:
            rate, x = dlr.load(path)
        except Exception as e:
            print(e)
            return 1
        x = x[:, 0 if a.channel == "left" else 1] if x.ndim == 2 else x
        edges = []
        lo = a.lo
        while lo * 2 ** (1 / 3) <= a.hi:
            edges.append((lo, lo * 2 ** (1 / 3)))
            lo *= 2 ** (1 / 3)
        prev = dlr.band_energy(x, rate, a.t0 + (a.echo - 1) * a.period, a.len, edges)
        cur = dlr.band_energy(x, rate, a.t0 + a.echo * a.period, a.len, edges)
        meas = 10.0 * np.log10(cur / prev)
        fc = np.array([np.sqrt(e[0] * e[1]) for e in edges])
        centre = a.freq * 1.06

        def residual(p):
            return band_response_db(fc, centre, p[0], p[1], rate) - meas

        best = None
        for r0 in (0.8, 2.0, 3.5, 5.0, 7.0):
            sol = least_squares(residual, [r0, float(np.max(meas))], bounds=([0.3, -40.0], [12.0, 10.0]))
            if best is None or sol.cost < best.cost:
                best = sol
        err = residual(best.x)
        print(f"{os.path.basename(path)}: radius {best.x[0]:.3f} octaves  offset {best.x[1]:+.3f} dB  max band error {np.max(np.abs(err)):.2f} dB  rms {np.sqrt(np.mean(err ** 2)):.2f} dB")
        print("   " + " ".join(f"{f:.0f}:{e:+.2f}" for f, e in zip(fc, err)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
