#!/usr/bin/env python3
# SynthyBoy - refit the quadrature allpass cascade of the imported Bode so that its phase is the in-phase phase minus 90 degrees to a given image rejection.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-bode-quadrature-fit.py [--header core/fx-extra-b/bode_classic.h] [--n N] [--lo HZ] [--hi HZ] [--rate 48000] [--iters K] [--rounds R] [--seed S] [--joint L] [--min-corner HZ] [--min-corner-quad HZ] [--cpp]

Reads the corners of the in-phase cascade (kInPhaseCorners) and the quadrature cascade (kQuadratureCorners) from the header. The quadrature cascade of N first-order allpass
sections (default: the number in the header; a larger N adds log-spaced start corners) is fitted so that its phase equals the phase of the in-phase cascade minus 90 degrees on a log
grid of 5 Hz .. 0.49 x rate, with the weight 1 on --lo .. --hi (default 30 .. 18000 Hz) and 0.05 outside. The section coefficient a = -1 + (a_max + 1) sigmoid (u) is the free variable, so every pole stays
real and stable and no corner is above 0.49 x rate (the clamp of the module). --rounds reweighting rounds (default 10) move the weight to the worst frequencies (minimax), --iters random restarts (default 4) perturb the start. Prints the start
error and the best error (degrees, rms and max on the band) with the image rejection 20 log10 (|1 - e^{j max}| / 2), and with --cpp the corner array (Hz at the given rate) for the
header. Exit 0; 1 on a bad header."""
import argparse
import re
import sys
from pathlib import Path

import numpy as np
from scipy.optimize import least_squares


def read_corners(text, name):
    m = re.search(name + r"\[[^\]]*\]\s*=\s*\{([^}]*)\}", text)
    return np.array([float(v) for v in re.findall(r"[-+0-9.eE]+", m.group(1)) if re.search(r"\d", v)])


def coef(fc, rate):
    t = np.tan(np.pi * np.asarray(fc, dtype=float) / rate)
    return (t - 1.0) / (t + 1.0)


def corner(a, rate):
    return rate / np.pi * np.arctan((1.0 + a) / (1.0 - a))


A_MAX = float(coef(0.49 * 48000.0, 48000.0))   # the module clamps every corner at 0.49 x rate
A_MIN = -1.0   # lowest coefficient of the quadrature cascade (--min-corner-quad)
A_MIN_IN = -1.0   # the same for the in-phase cascade (--min-corner)


def to_a(u):
    return A_MIN + (A_MAX - A_MIN) / (1.0 + np.exp(-np.asarray(u)))


def to_a_in(u):
    return A_MIN_IN + (A_MAX - A_MIN_IN) / (1.0 + np.exp(-np.asarray(u)))


def to_u_in(a):
    s = np.clip((np.asarray(a) - A_MIN_IN) / (A_MAX - A_MIN_IN), 1e-9, 1.0 - 1e-9)
    return np.log(s / (1.0 - s))


def to_u(a):
    s = np.clip((np.asarray(a) - A_MIN) / (A_MAX - A_MIN), 1e-9, 1.0 - 1e-9)
    return np.log(s / (1.0 - s))


def phase(f, rate, a):
    z1 = np.exp(-2j * np.pi * f / rate)
    h = np.ones_like(f, dtype=complex)
    for ai in a:
        h *= (ai + z1) / (1.0 + ai * z1)
    return np.unwrap(np.angle(h))


def main():
    ap = argparse.ArgumentParser(description="refit the quadrature allpass cascade of the imported Bode")
    ap.add_argument("--header", default="core/fx-extra-b/bode_classic.h")
    ap.add_argument("--n", type=int, default=0)
    ap.add_argument("--lo", type=float, default=30.0)
    ap.add_argument("--hi", type=float, default=18000.0)
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--iters", type=int, default=4)
    ap.add_argument("--rounds", type=int, default=10)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--joint", type=float, default=0.0, help="free the in-phase corners as well; weight of the in-phase phase staying at the header values (try 0.05)")
    ap.add_argument("--min-corner", type=float, default=0.0, help="no in-phase corner below this frequency (Hz): the lowest corners ring for seconds, and the in-phase path is the only one at shift 0")
    ap.add_argument("--min-corner-quad", type=float, default=0.0, help="the same for the quadrature cascade (its tail only shows with a shift)")
    ap.add_argument("--cpp", action="store_true")
    ap.add_argument("--source-csv", default="", help="TF csv of the source in-phase path (scripts/serum-tf-table.py --csv, noise through the shifter at shift 0): the in-phase target is its phase (the module delay kInputDelay is removed) instead of the header phase; with --joint the in-phase cascade is fitted to it")
    ap.add_argument("--quadrature", default="", help="comma list of start corners (Hz) for the quadrature cascade, e.g. the --cpp output of a run with fixed in-phase corners")
    ap.add_argument("--inphase", default="", help="comma list of in-phase corners (Hz) replacing the header array, e.g. the --cpp output of scripts/serum-bode-inphase-fit.py")
    a = ap.parse_args()
    global A_MIN, A_MIN_IN
    if a.min_corner > 0:
        A_MIN_IN = float(coef(a.min_corner, a.rate))
    if a.min_corner_quad > 0:
        A_MIN = float(coef(a.min_corner_quad, a.rate))
    try:
        text = Path(a.header).read_text()
        ci, cq = read_corners(text, "kInPhaseCorners"), read_corners(text, "kQuadratureCorners")
    except (OSError, AttributeError) as e:
        print(f"bad header: {e}", file=sys.stderr)
        return 1
    if a.inphase:
        ci = np.array([float(v) for v in a.inphase.split(",")])
    if a.quadrature:
        cq = np.array([float(v) for v in a.quadrature.split(",")])
    n = a.n or len(cq)
    f = np.geomspace(5.0, 0.49 * a.rate, 1600)
    inb = (f >= a.lo) & (f <= a.hi)
    base = np.where(inb, 1.0, 0.05)
    start = np.sort(cq)[:n] if n <= len(cq) else np.sort(np.concatenate([cq, np.geomspace(60.0, 15000.0, n - len(cq))]))
    u_start = to_u(coef(start, a.rate))
    wt = {"w": base.copy()}
    u_i0 = to_u_in(coef(ci, a.rate))
    ph_i0 = phase(f, a.rate, to_a_in(u_i0))
    if a.source_csv:
        rows = np.loadtxt(a.source_csv, delimiter=",", skiprows=1)
        ok = (rows[:, 0] >= 15.0) & (rows[:, 0] <= 0.49 * a.rate) & (rows[:, 3] > 0.9)
        d = float(re.search(r"kInputDelay\s*=\s*([-+0-9.eE]+)", text).group(1))
        n0 = int(np.floor(d))
        c = (1.0 - (d - n0)) / (1.0 + (d - n0))
        z1 = np.exp(-2j * np.pi * f / a.rate)
        dly = -2.0 * np.pi * f * n0 / a.rate + np.unwrap(np.angle((c + z1) / (1.0 + c * z1)))
        tgt = np.interp(f, rows[ok, 0], np.unwrap(np.radians(rows[ok, 2]))) - dly
        k = int(np.argmin(np.abs(f - 100.0)))
        ph_i0 = tgt - 2.0 * np.pi * np.round((tgt[k] - ph_i0[k]) / (2.0 * np.pi))
    nq = len(u_start)
    joint = a.joint > 0

    def split(u):
        return (u[:len(u_i0)], u[len(u_i0):]) if joint else (u_i0, u)

    def residual(u):
        ui, uq = split(u)
        pi = phase(f, a.rate, to_a_in(ui))
        r = wt["w"] * (phase(f, a.rate, to_a(uq)) - pi + 0.5 * np.pi)
        if joint:
            r = np.concatenate([r, a.joint * np.where(inb, 1.0, 0.1) * (pi - ph_i0)])
        return r

    def err_of(u):
        ui, uq = split(u)
        e = phase(f, a.rate, to_a(uq)) - phase(f, a.rate, to_a_in(ui)) + 0.5 * np.pi
        return e, float(np.sqrt(np.mean(e[inb] ** 2))), float(np.max(np.abs(e[inb])))

    x_start = np.concatenate([u_i0, u_start]) if joint else u_start
    _, s_rms, s_mx = err_of(x_start)
    print(f"start (header corners): rms {np.degrees(s_rms):.4f} deg max {np.degrees(s_mx):.4f} deg")
    rng = np.random.default_rng(a.seed)
    best = None
    for k in range(a.iters + 1):
        u = x_start + (rng.normal(0.0, 0.05, size=x_start.shape) if k else 0.0)
        wt["w"] = base.copy()
        for _ in range(a.rounds + 1):
            r = least_squares(residual, u, method="lm", max_nfev=3000)
            u = r.x
            e, rms, mx = err_of(u)
            if best is None or mx < best[1]:
                best = (rms, mx, u.copy())
            ae = np.abs(e)
            w = wt["w"] * np.where(inb, np.sqrt(ae / (ae[inb].mean() + 1e-30)), 1.0)
            wt["w"] = np.where(inb, w / w[inb].mean(), base)
    rms, mx, u = best
    ui, uq = split(u)
    if joint:
        dphi = np.degrees(np.abs(phase(f, a.rate, to_a_in(ui)) - ph_i0)[inb]).max()
        print(f"in-phase phase moved by at most {dphi:.3f} deg on the band")
    print(f"{n} sections: phase error on {a.lo:.0f} .. {a.hi:.0f} Hz rms {np.degrees(rms):.4f} deg max {np.degrees(mx):.4f} deg, image rejection {20 * np.log10(max(abs(1 - np.exp(1j * mx)) / 2, 1e-12)):.1f} dB (worst point)")
    if a.cpp:
        if joint:
            print("in-phase:\n    " + ", ".join(f"{v:.17g}" for v in np.sort(corner(to_a_in(ui), a.rate))))
        print("quadrature:\n    " + ", ".join(f"{v:.17g}" for v in np.sort(corner(to_a(uq), a.rate))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
