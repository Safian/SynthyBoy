#!/usr/bin/env python3
# SynthyBoy - fit a cascade of first-order allpass sections (and a delay and a constant phase) to a measured phase response.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-allpass-fit.py TF.csv [--n 8] [--rate 48000] [--fmin 5] [--fmax 20000] [--delay] [--const] [--fix-poles F1,F2,...] [--start-lo HZ] [--start-hi HZ] [--json FILE]

TF.csv has the columns f_hz, gain_db, phase_deg, coherence (scripts/serum-tf-table.py --csv). The measured phase is unwrapped over the bins whose coherence is
above 0.9 and resampled on a log grid between --fmin and --fmax. The model is
H(f) = e^{j c} z^-D prod_i (a_i + z^-1) / (1 + a_i z^-1)   (z = e^{j 2 pi f / rate}, a_i = (tan(pi fc_i / rate) - 1) / (1 + tan(pi fc_i / rate)), the pole at (1 - tan) / (1 + tan));
its unwrapped phase is fitted by least squares (an equal weight for every octave). --n sections start log-spaced between --start-lo and --start-hi (Hz),
--delay adds a fitted delay D (samples), --const a fitted constant phase c. With --fix-poles the corner frequencies (Hz) are given and kept.
Prints the corner frequencies sorted, the delay, the constant phase and the rms and maximum phase error in degrees; --json writes them. Exit 0; 1 on a bad file."""
import argparse
import json
import sys

import numpy as np
from scipy.optimize import least_squares, nnls


def section_phase(f, rate, fc, z2=False):
    t = np.tan(np.pi * fc / rate)
    a = (t - 1) / (1 + t)
    z1 = np.exp(-2j * np.pi * f * (2 if z2 else 1) / rate)
    return np.unwrap(np.angle((a + z1) / (1 + a * z1)))


def model_phase(f, rate, fcs, delay, const, z2=False):
    ph = const - 2 * np.pi * f / rate * delay
    for fc in fcs:
        ph = ph + section_phase(f, rate, fc, z2)
    return ph


def main():
    ap = argparse.ArgumentParser(description="fit first-order allpass sections to a phase response")
    ap.add_argument("csv", help="TF.csv, or any name with --target-json")
    ap.add_argument("--target-json", default="", help="fit the phase of the cascade of this fit file plus --offset-deg instead of a measured csv (the quadrature partner of an allpass chain)")
    ap.add_argument("--offset-deg", type=float, default=-90.0)
    ap.add_argument("--n", type=int, default=8)
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--fmin", type=float, default=5.0)
    ap.add_argument("--fmax", type=float, default=20000.0)
    ap.add_argument("--delay", action="store_true")
    ap.add_argument("--const", action="store_true")
    ap.add_argument("--fix-poles", default="")
    ap.add_argument("--start-lo", type=float, default=8.0)
    ap.add_argument("--start-hi", type=float, default=8000.0)
    ap.add_argument("--json", default="")
    ap.add_argument("--dump", action="store_true", help="print the measured and the fitted phase every 35th grid point")
    ap.add_argument("--geom", action="store_true", help="start from corners in a geometric series (fitted first)")
    ap.add_argument("--z2", action="store_true", help="sections in z^-2: (c + z^-2) / (1 + c z^-2), the corner is that of the first-order section at twice the frequency")
    ap.add_argument("--nnls", action="store_true", help="decompose the group delay into sections on a dense corner grid (non-negative least squares) and print the weights")
    ap.add_argument("--nnls-lo", type=float, default=2.0)
    ap.add_argument("--nnls-grid", type=int, default=300)
    ap.add_argument("--show", action="store_true", help="print the unwrapped measured phase on the grid and stop")
    a = ap.parse_args()
    if a.target_json:
        ref = json.load(open(a.target_json))
        grid = np.geomspace(a.fmin, a.fmax, 700)
        meas = model_phase(grid, a.rate, ref["corner_hz"], 0.0, 0.0, False) + np.radians(a.offset_deg)
    else:
        try:
            d = np.genfromtxt(a.csv, delimiter=",", names=True)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        good = d["coherence"] > 0.9
        f0, ph0 = d["f_hz"][good], np.unwrap(np.radians(d["phase_deg"][good]))
        grid = np.geomspace(a.fmin, a.fmax, 700)
        meas = np.interp(grid, f0, ph0)
    if a.show:
        for g, m in zip(grid[::35], meas[::35]):
            print(f"{g:9.2f} Hz  {np.degrees(m):10.1f} deg")
        return 0
    if a.nnls:
        # non-negative decomposition of the group delay (samples) into sections on a dense corner grid plus a free delay
        w_rad = 2 * np.pi * grid / a.rate
        gd = -np.gradient(meas, w_rad)
        corners = np.geomspace(a.nnls_lo, a.rate * 0.49, a.nnls_grid)
        cols = []
        for fc in corners:
            t = np.tan(np.pi * fc / a.rate)
            aa = (t - 1) / (1 + t)
            k = 2.0 if a.z2 else 1.0
            cols.append(k * (1 - aa * aa) / (1 + 2 * aa * np.cos(k * w_rad) + aa * aa))
        cols = np.array(cols).T
        cols = np.hstack([cols, np.ones((len(grid), 1)), np.zeros((len(grid), 1))])
        wt = 1.0 / (np.abs(gd) + 2.0)
        sol, _ = nnls(cols * wt[:, None], gd * wt)
        net = sol[-2] - sol[-1]
        print(f"delay {net:.4f} samples; sections (corner Hz, weight):")
        for fc, wgt in zip(corners, sol[:-2]):
            if wgt > 0.05:
                print(f"  {fc:10.2f}  {wgt:6.3f}")
        print(f"sum of weights {sol[:-2].sum():.3f}")
        return 0
    fixed = [float(x) for x in a.fix_poles.split(",") if x]
    n = len(fixed) if fixed else a.n

    def unpack(p):
        fc = np.array(fixed) if fixed else np.exp(np.clip(p[:n], 0.0, np.log(a.rate * 0.49)))
        i = 0 if fixed else n
        delay = p[i] if a.delay else 0.0
        const = p[i + (1 if a.delay else 0)] if a.const else 0.0
        return fc, delay, const

    def resid(p):
        fc, delay, const = unpack(p)
        return model_phase(grid, a.rate, fc, delay, const, a.z2) - meas

    p0 = [] if fixed else list(np.log(np.geomspace(a.start_lo, a.start_hi, n)))
    if a.delay:
        p0.append(0.0)
    if a.const:
        p0.append(float(meas[0] - 0.0))
    if not fixed and a.geom:
        # geometric start: corners f_lo r^i, fitted first with only (f_lo, r, delay, const) free
        def geo_unpack(q):
            fcg = np.exp(q[0]) * np.exp(q[1]) ** np.arange(n)
            return np.clip(fcg, 0.5, a.rate * 0.49), q[2], q[3]

        def geo_resid(q):
            fcg, dl, cs = geo_unpack(q)
            return model_phase(grid, a.rate, fcg, dl, cs, a.z2) - meas

        best = None
        for lo in (3.0, 5.0, 8.0):
            for ratio in (1.6, 1.8, 2.0):
                g = least_squares(geo_resid, [np.log(lo), np.log(ratio), 0.0, float(meas[0])], method="trf", max_nfev=400)
                if best is None or g.cost < best.cost:
                    best = g
        fcg, dl, cs = geo_unpack(best.x)
        p0 = list(np.log(fcg)) + ([dl] if a.delay else []) + ([cs] if a.const else [])
        print(f"geometric start: f_lo {fcg[0]:.3f} Hz, ratio {np.exp(best.x[1]):.4f}, delay {dl:.3f}, rms {np.degrees(np.sqrt(2 * best.cost / len(grid))):.2f} deg")
    r = least_squares(resid, np.array(p0), method="trf", max_nfev=5000)
    fc, delay, const = unpack(r.x)
    # the constant phase of an unwrapped fit is ambiguous by 2 pi; report it modulo a turn
    err = np.degrees(model_phase(grid, a.rate, fc, delay, const, a.z2) - meas)
    err -= np.mean(err) if not a.const else 0.0
    if a.dump:
        mp = model_phase(grid, a.rate, fc, delay, const, a.z2)
        for g, m, q in zip(grid[::35], meas[::35], mp[::35]):
            print(f"{g:9.2f} Hz  meas {np.degrees(m):9.1f}  model {np.degrees(q):9.1f}")
    order = np.argsort(fc)
    print("corner Hz: " + ", ".join(f"{x:.3f}" for x in fc[order]))
    print(f"delay {delay:.4f} samples  const {np.degrees(const) % 360:.3f} deg  rms {np.sqrt(np.mean(err ** 2)):.3f} deg  max {np.abs(err).max():.3f} deg  ({len(grid)} grid points)")
    if a.json:
        with open(a.json, "w") as fh:
            json.dump({"corner_hz": [float(x) for x in fc[order]], "delay": float(delay), "const_deg": float(np.degrees(const) % 360), "rms_deg": float(np.sqrt(np.mean(err ** 2)))}, fh)
    return 0


if __name__ == "__main__":
    sys.exit(main())
