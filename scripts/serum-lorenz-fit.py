#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a gain series (scripts/serum-gain-series.py) of a Lorenz attractor LFO output to the coordinates of the Lorenz system.

Usage: scripts/serum-lorenz-fit.py SERIES.txt --column N [--tau-min 0.5] [--tau-max 3] [--tau-step 0.002] [--start 2.4,4.75,0.95] [--tau T] [--out coord]
  SERIES.txt holds the lines "time gain1 gain2 ..." of serum-gain-series.py. The system dx = 10 (y - x), dy = x (28 - z) - y, dz = x y - 8/3 z runs from --start at
  --tau time units per second. Without --tau the time scale is searched (--tau-min .. --tau-max) for the best linear fit gain = c0 + c1 x(t) of the column; with --tau the
  fit of the column against each coordinate x, y, z is printed (c0, c1, rms of the residual). Exit 0.
"""
import argparse
from pathlib import Path

import numpy as np


def lorenz(start, tau, times, h=0.002):
    f = lambda v: np.array([10 * (v[1] - v[0]), v[0] * (28 - v[2]) - v[1], v[0] * v[1] - 8.0 / 3.0 * v[2]])
    v = np.array(start, float)
    out, t_units, k = [], 0.0, 0
    for t in times:
        target = t * tau
        while t_units + h <= target:
            k1 = f(v); k2 = f(v + 0.5 * h * k1); k3 = f(v + 0.5 * h * k2); k4 = f(v + h * k3)
            v = v + h / 6 * (k1 + 2 * k2 + 2 * k3 + k4)
            t_units += h
        out.append(v.copy())
    return np.array(out)


def fit(y, x):
    a = np.vstack([np.ones_like(x), x]).T
    c, *_ = np.linalg.lstsq(a, y, rcond=None)
    return c, float(np.sqrt(np.mean((a @ c - y) ** 2)))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("series", type=Path)
    ap.add_argument("--column", type=int, default=1)
    ap.add_argument("--tau-min", type=float, default=0.5)
    ap.add_argument("--tau-max", type=float, default=3.0)
    ap.add_argument("--tau-step", type=float, default=0.002)
    ap.add_argument("--start", default="2.4,4.75,0.95")
    ap.add_argument("--tau", type=float)
    a = ap.parse_args()
    d = np.loadtxt(a.series)
    t, g = d[:, 0] - 0.0, d[:, a.column]
    start = [float(v) for v in a.start.split(",")]
    if a.tau is None:
        best = None
        for tau in np.arange(a.tau_min, a.tau_max, a.tau_step):
            c, r = fit(g, lorenz(start, tau, t)[:, 0])
            if best is None or r < best[0]:
                best = (r, tau, c)
        print(f"best tau {best[1]:.4f} units/s  gain = {best[2][0]:.4f} + {best[2][1]:.5f} x   rms {best[0]:.4f} (gain range {g.min():.3f} .. {g.max():.3f})")
    else:
        v = lorenz(start, a.tau, t)
        for i, n in enumerate("xyz"):
            c, r = fit(g, v[:, i])
            print(f"{n}: gain = {c[0]:.4f} + {c[1]:.5f} {n}   rms {r:.4f}")
        m = np.hstack([np.ones((len(g), 1)), v])
        cm, *_ = np.linalg.lstsq(m, g, rcond=None)
        print(f"x y z together: gain = {cm[0]:.4f} + {cm[1]:.5f} x + {cm[2]:.5f} y + {cm[3]:.5f} z   rms {float(np.sqrt(np.mean((m @ cm - g) ** 2))):.4f}")
    return 0


if __name__ == "__main__":
    main()
