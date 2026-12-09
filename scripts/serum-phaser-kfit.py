#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Joint fit of the stage spread of the imported phaser: stage j sits at s_j = s0 (1 + d2 K_j), s = tan (pi f / rate), over several Depth 2 values at once.

Usage: scripts/serum-phaser-kfit.py D2:CHAIN.csv [D2:CHAIN.csv ...] --init FIT.json --init-d2 D [--f0 HZ] [--rate R] [--fmin HZ] [--fmax HZ] [--json FILE]
  CHAIN.csv is a chain response table of scripts/serum-phaser-poles.sh (columns f_hz, gain_db, phase_deg, coherence; P = (H - 0.75) / 0.5), D2 the Depth 2 knob of that capture.
  The first order all-pass sections (2 per pole) are placed at s_j = s0 (1 + D2 K_j), s0 = tan (pi F0 / rate) with F0 = --f0 (the stage frequency of Depth 2 = 0 at Freq 600: 1129.2 Hz).
  --init FIT.json (scripts/serum-allpass-fit.py --json, corners of the capture with Depth 2 = --init-d2) gives the start of K. The phase error is the angle of P_measured / P_model
  (wrapped) on 700 log spaced frequencies between --fmin and --fmax (only bins with coherence above 0.9). Prints the K values sorted, and per capture the rms error in degrees.
  Exit 0; 1 on a bad file."""
import argparse
import json
import sys

import numpy as np
from scipy.optimize import least_squares


def chain_phase(f, rate, s):
    w = 2 * np.pi * f / rate
    z1 = np.exp(-1j * w)
    out = np.ones_like(f, dtype=complex)
    for sj in s:
        a = (sj - 1) / (1 + sj)
        out *= (a + z1) / (1 + a * z1)
    return out


def load(path, grid):
    d = np.genfromtxt(path, delimiter=",", names=True)
    good = d["coherence"] > 0.9
    f, g, p = d["f_hz"][good], d["gain_db"][good], np.radians(d["phase_deg"][good])
    h = 10 ** (g / 20) * np.exp(1j * p)
    return np.interp(grid, f, h.real) + 1j * np.interp(grid, f, h.imag)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("captures", nargs="+")
    ap.add_argument("--init", required=True)
    ap.add_argument("--init-d2", type=float, required=True)
    ap.add_argument("--f0", type=float, default=1129.2)
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--fmin", type=float, default=20.0)
    ap.add_argument("--fmax", type=float, default=18000.0)
    ap.add_argument("--json", default="")
    a = ap.parse_args()
    grid = np.geomspace(a.fmin, a.fmax, 700)
    caps = []
    for c in a.captures:
        d2, path = c.split(":", 1)
        caps.append((float(d2), load(path, grid)))
    s0 = np.tan(np.pi * a.f0 / a.rate)
    corners = np.array(sorted(json.load(open(a.init))["corner_hz"]))
    k0 = (np.tan(np.pi * corners / a.rate) / s0 - 1.0) / a.init_d2

    def resid(k):
        out = []
        for d2, meas in caps:
            s = np.maximum(s0 * (1.0 + d2 * k), 1e-4)
            m = chain_phase(grid, a.rate, s)
            out.append(np.angle(meas * np.conj(m)))
        return np.concatenate(out)

    r = least_squares(resid, k0, method="trf", max_nfev=4000)
    k = np.sort(r.x)
    print("K " + " ".join(f"{v:.4f}" for v in k))
    for d2, meas in caps:
        s = np.maximum(s0 * (1.0 + d2 * r.x), 1e-4)
        e = np.degrees(np.angle(meas * np.conj(chain_phase(grid, a.rate, s))))
        print(f"d2 {d2:g} rms {np.sqrt(np.mean(e ** 2)):.3f} deg max {np.max(np.abs(e)):.3f}")
    if a.json:
        json.dump({"K": [float(v) for v in k], "f0": a.f0}, open(a.json, "w"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
