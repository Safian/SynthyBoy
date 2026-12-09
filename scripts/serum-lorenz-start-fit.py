#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fits the start of a Lorenz LFO (X and Y output series of the same run) to the Lorenz system: time scale, start delay and the affine maps of both outputs.

Usage: scripts/serum-lorenz-start-fit.py X_SERIES.txt Y_SERIES.txt|- [--t-max 1.5] [--tau-min 0.2] [--tau-max 6] [--tau-step 0.005] [--t0-min -0.1] [--t0-max 0.3] [--t0-step 0.005]
                                       [--start X,Y,Z] [--system lorenz|rossler] [--rossler 0.2,0.2,5.7] [--x-coord 0] [--y-coord 2] [--burn 0] [--t-min 0] [--fit-start --x-law 0.5,0.025 --y-law -0.0465,0.02] [--top 3] [--ignore-below 0.02]
  The series (scripts/serum-lfo-level-probe.py: `time value`, value in macro units) are the X and Y output of one free or retriggered LFO. The system dx = 10 (y - x),
  dy = x (28 - z) - y, dz = x y - 8/3 z is integrated once (RK4, 0.002 units) from --start; for every time scale tau (units per second) and start delay t0 (seconds after the
  start of the series time axis) X = ax + bx x(tau (t - t0)) and Y = ay + by z(tau (t - t0)) are fitted by least squares over t <= --t-max (Y samples below --ignore-below
  are skipped: they sit on the lower end of the readout table; Y_SERIES `-` fits X only). Prints the --top best (tau, t0) with both fits and the residuals. Exit 0.
"""
import argparse
from pathlib import Path

import numpy as np


ROSSLER = (0.2, 0.2, 5.7)   # a, b, c of the Rossler system (--rossler)


def trajectory(start, units: float, h: float = 0.002, system: str = "lorenz", burn: float = 0.0) -> np.ndarray:
    if system == "rossler":
        f = lambda v: np.array([-v[1] - v[2], v[0] + ROSSLER[0] * v[1], ROSSLER[1] + v[2] * (v[0] - ROSSLER[2])])
    else:
        f = lambda v: np.array([10 * (v[1] - v[0]), v[0] * (28 - v[2]) - v[1], v[0] * v[1] - 8.0 / 3.0 * v[2]])
    v = np.array(start, float)
    for _ in range(int(burn / h)):
        k1 = f(v); k2 = f(v + 0.5 * h * k1); k3 = f(v + 0.5 * h * k2); k4 = f(v + h * k3)
        v = v + h / 6 * (k1 + 2 * k2 + 2 * k3 + k4)
    n = int(units / h) + 2
    out = np.empty((n, 3))
    for i in range(n):
        out[i] = v
        k1 = f(v); k2 = f(v + 0.5 * h * k1); k3 = f(v + 0.5 * h * k2); k4 = f(v + h * k3)
        v = v + h / 6 * (k1 + 2 * k2 + 2 * k3 + k4)
    return out


def fit(y, x):
    m = np.vstack([np.ones_like(x), x]).T
    c, *_ = np.linalg.lstsq(m, y, rcond=None)
    return c, float(np.sqrt(np.mean((m @ c - y) ** 2)))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("x_series", type=Path)
    ap.add_argument("y_series", type=Path)
    ap.add_argument("--t-max", type=float, default=1.5)
    ap.add_argument("--tau-min", type=float, default=0.2)
    ap.add_argument("--tau-max", type=float, default=6.0)
    ap.add_argument("--tau-step", type=float, default=0.005)
    ap.add_argument("--t0-min", type=float, default=-0.1)
    ap.add_argument("--t0-max", type=float, default=0.3)
    ap.add_argument("--t0-step", type=float, default=0.005)
    ap.add_argument("--start", default=None)
    ap.add_argument("--system", default="lorenz", choices=("lorenz", "rossler"))
    ap.add_argument("--x-coord", type=int, default=0, help="coordinate (0 x, 1 y, 2 z) the X series follows")
    ap.add_argument("--y-coord", type=int, default=2, help="coordinate the Y series follows")
    ap.add_argument("--burn", type=float, default=0.0, help="system units integrated before the trajectory starts (a limit cycle: only the phase t0 matters)")
    ap.add_argument("--t-min", type=float, default=0.0)
    ap.add_argument("--fit-start", action="store_true", help="fit the start state itself (Nelder-Mead) at the fixed tau (--tau-min) and start time (--t0-min) with the affine maps --x-law / --y-law fixed")
    ap.add_argument("--x-law", default="0.5,0.025", help="offset,scale of the X output: value = offset + scale x")
    ap.add_argument("--y-law", default="-0.0465,0.02", help="offset,scale of the Y output")
    ap.add_argument("--rossler", default="0.2,0.2,5.7", help="a,b,c of the Rossler system dx = -y - z, dy = x + a y, dz = b + z (x - c)")
    ap.add_argument("--top", type=int, default=3)
    ap.add_argument("--ignore-below", type=float, default=0.02)
    a = ap.parse_args()
    dx = np.loadtxt(a.x_series)
    dy = dx if str(a.y_series) == "-" else np.loadtxt(a.y_series)
    keep = (dx[:, 0] <= a.t_max) & (dx[:, 0] >= a.t_min)
    t, ox, oy = dx[keep, 0], dx[keep, 1], dy[keep, 1]
    good = oy > a.ignore_below
    if str(a.y_series) == "-":
        good = np.zeros_like(good)
    global ROSSLER
    ROSSLER = tuple(float(v) for v in a.rossler.split(","))
    start = [float(v) for v in (a.start or ("1,1,1" if a.system == "rossler" else "2.4,4.75,0.95")).split(",")]
    if a.fit_start:
        from scipy.optimize import minimize

        xa, xb = (float(v) for v in a.x_law.split(","))
        ya, yb = (float(v) for v in a.y_law.split(","))
        tau, t0 = a.tau_min, a.t0_min

        def cost(p):
            tr = trajectory(p, tau * (a.t_max - t0) + 0.5, h=0.004, system=a.system)
            uu = np.clip(tau * (t - t0), 0.0, None)
            xs = xa + xb * np.interp(uu, np.arange(len(tr)) * 0.004, tr[:, a.x_coord])
            ys = np.clip(ya + yb * np.interp(uu, np.arange(len(tr)) * 0.004, tr[:, a.y_coord]), 0.0, None)
            return float(np.mean((xs - ox) ** 2) + (np.mean((ys - oy) ** 2) if str(a.y_series) != "-" else 0.0))

        best = None
        for s0 in ([start] if a.start else [[0.5, 1.0, 0.0], [0.3, 0.3, 0.3], [1.0, 0.5, 1.0], [0.1, 0.1, 0.0]]):
            res = minimize(cost, s0, method="Nelder-Mead", options={"xatol": 1e-4, "fatol": 1e-10, "maxiter": 600})
            if best is None or res.fun < best.fun:
                best = res
        print(f"start {best.x[0]:.4f},{best.x[1]:.4f},{best.x[2]:.4f}  rms {np.sqrt(best.fun / 2):.5f}")
        return 0
    traj = trajectory(start, a.tau_max * (a.t_max - a.t0_min) + 1.0, system=a.system, burn=a.burn)
    u = np.arange(len(traj)) * 0.002
    rows = []
    for tau in np.arange(a.tau_min, a.tau_max, a.tau_step):
        for t0 in np.arange(a.t0_min, a.t0_max, a.t0_step):
            uu = np.clip(tau * (t - t0), 0.0, None)
            x = np.interp(uu, u, traj[:, a.x_coord])
            z = np.interp(uu, u, traj[:, a.y_coord])
            cx, rx = fit(ox, x)
            cy, ry = fit(oy[good], z[good]) if good.any() else (np.zeros(2), 0.0)
            rows.append((rx * rx + ry * ry, tau, t0, cx, rx, cy, ry))
    rows.sort()
    for cost, tau, t0, cx, rx, cy, ry in rows[:a.top]:
        print(f"tau {tau:.3f} t0 {t0:+.3f}  X = {cx[0]:.4f} + {cx[1]:.5f} x (rms {rx:.4f})   Y = {cy[0]:.4f} + {cy[1]:.5f} z (rms {ry:.4f})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
