#!/usr/bin/env python3
# SynthyBoy - fit the in-phase path of the imported Bode (a delay and first-order real-pole allpass sections) to the measured phase of the source shifter at shift 0.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-bode-inphase-fit.py SOURCE.tf.csv [--n 18] [--lo 30] [--hi 18000] [--rate 48000] [--delay 6.265] [--free-delay] [--iters 6] [--floor 15] [--min-corner 0] [--cpp] [--profile]

SOURCE.tf.csv is the output of scripts/serum-tf-table.py --csv (noise through the source Bode at Shift 0, Wet 100, columns f_hz,gain_db,phase_deg,coherence). The phase of delay + N first-order
allpass sections (a + z^-1) / (1 + a z^-1) is fitted to the measured phase on --lo .. --hi (minimax by reweighting; every pole real and stable, no corner above 0.49 x rate). The start corners come from
the in-phase array of core/fx-extra-b/bode_classic.h (--n larger than the header adds log-spaced corners). Prints the phase error (degrees, rms and max) and with --cpp the corner array and the delay.
Exit 0; 1 on a bad input."""
import argparse
import re
import sys
from pathlib import Path

import numpy as np
from scipy.optimize import least_squares


def coef(fc, rate):
    t = np.tan(np.pi * np.asarray(fc, dtype=float) / rate)
    return (t - 1.0) / (t + 1.0)


def corner(a, rate):
    return rate / np.pi * np.arctan((1.0 + a) / (1.0 - a))


A_MAX = float(coef(0.49 * 48000.0, 48000.0))
A_MIN = -1.0   # lowest coefficient (corner floor of --min-corner)


def to_a(u):
    return A_MIN + (A_MAX - A_MIN) / (1.0 + np.exp(-np.asarray(u)))


def to_u(a):
    s = np.clip((np.asarray(a) - A_MIN) / (A_MAX - A_MIN), 1e-9, 1.0 - 1e-9)
    return np.log(s / (1.0 - s))


def cascade_phase(f, rate, a):
    z1 = np.exp(-2j * np.pi * f / rate)
    h = np.ones_like(f, dtype=complex)
    for ai in a:
        h *= (ai + z1) / (1.0 + ai * z1)
    return np.unwrap(np.angle(h))


def delay_phase(f, d, rate):
    """Phase of the delay of the module: the integer part is a ring, the fraction a first-order allpass (Thiran, as core/fx-extra-b/bode_classic.h)."""
    n0 = int(np.floor(d))
    frac = float(np.clip(d - n0, 0.0, 0.999))
    c = (1.0 - frac) / (1.0 + frac)
    z1 = np.exp(-2j * np.pi * f / rate)
    return -2.0 * np.pi * f * n0 / rate + np.unwrap(np.angle((c + z1) / (1.0 + c * z1)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--header", default="core/fx-extra-b/bode_classic.h")
    ap.add_argument("--n", type=int, default=18)
    ap.add_argument("--lo", type=float, default=30.0)
    ap.add_argument("--hi", type=float, default=18000.0)
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--delay", type=float, default=0.0)
    ap.add_argument("--free-delay", action="store_true")
    ap.add_argument("--iters", type=int, default=6)
    ap.add_argument("--cpp", action="store_true")
    ap.add_argument("--start", default="", help="comma list of start corners (Hz) instead of the header array")
    ap.add_argument("--hp", type=float, default=0.0, help="corner (Hz) of a one-pole high pass in front of the cascade (the source passes DC out: -0.33 dB at 29 Hz)")
    ap.add_argument("--floor", type=float, default=15.0, help="lowest frequency (Hz) of the measured phase used as the target (the phase below --lo only shapes the low-frequency tail)")
    ap.add_argument("--min-corner", type=float, default=0.0, help="no section corner below this frequency (Hz): a corner near 0.5 Hz rings for seconds, the source tail ends within about 0.6 s")
    ap.add_argument("--sigma", type=float, default=0.08, help="size of the random restart perturbation")
    ap.add_argument("--profile", action="store_true", help="print the phase error per octave band")
    a = ap.parse_args()
    global A_MIN
    if a.min_corner > 0:
        A_MIN = float(coef(a.min_corner, a.rate))
    try:
        text = Path(a.header).read_text()
        m = re.search(r"kInPhaseCorners\[[^\]]*\]\s*=\s*\{([^}]*)\}", text)
        ci = np.array([float(v) for v in re.findall(r"[-+0-9.eE]+", m.group(1)) if re.search(r"\d", v)])
        d0 = a.delay or float(re.search(r"kInputDelay\s*=\s*([-+0-9.eE]+)", text).group(1))
        rows = np.loadtxt(a.csv, delimiter=",", skiprows=1)
    except (OSError, AttributeError, ValueError) as e:
        print(f"bad input: {e}", file=sys.stderr)
        return 1
    ok = (rows[:, 0] >= a.floor) & (rows[:, 0] <= 0.49 * a.rate) & (rows[:, 3] > 0.9)
    fs, ps = rows[ok, 0], np.unwrap(np.radians(rows[ok, 2]))
    f = np.geomspace(a.floor, 0.49 * a.rate, 1500)
    tgt = np.interp(f, fs, ps)
    inb = (f >= a.lo) & (f <= a.hi)
    base = np.where(inb, 1.0, 0.1)
    if a.start:
        ci = np.array([float(v) for v in a.start.split(",")])
    start = np.sort(ci)[:a.n] if a.n <= len(ci) else np.sort(np.concatenate([ci, np.geomspace(60.0, 15000.0, a.n - len(ci))]))
    u0 = to_u(coef(start, a.rate))
    x0 = np.concatenate([u0, [d0]]) if a.free_delay else u0
    wt = {"w": base.copy()}

    def model(x):
        d = x[-1] if a.free_delay else d0
        u = x[:-1] if a.free_delay else x
        ph = cascade_phase(f, a.rate, to_a(u)) + delay_phase(f, d, a.rate)
        if a.hp > 0:
            t = np.tan(np.pi * a.hp / a.rate)
            z1 = np.exp(-2j * np.pi * f / a.rate)
            ph = ph + np.unwrap(np.angle((1.0 - z1) / (1.0 - (1.0 - t) / (1.0 + t) * z1)))
        k = int(np.argmin(np.abs(f - 100.0)))
        return ph - 2.0 * np.pi * np.round((ph[k] - tgt[k]) / (2.0 * np.pi))

    def residual(x):
        return wt["w"] * (model(x) - tgt)

    best = None
    rng = np.random.default_rng(1)
    for k in range(a.iters + 1):
        x = x0 + (rng.normal(0.0, a.sigma, size=x0.shape) if k else 0.0)
        wt["w"] = base.copy()
        for _ in range(8):
            x = least_squares(residual, x, method="lm", max_nfev=3000).x
            e = model(x) - tgt
            mx = float(np.max(np.abs(e[inb])))
            if best is None or mx < best[0]:
                best = (mx, float(np.sqrt(np.mean(e[inb] ** 2))), x.copy())
            ae = np.abs(e)
            w = wt["w"] * np.where(inb, np.sqrt(ae / (ae[inb].mean() + 1e-30)), 1.0)
            wt["w"] = np.where(inb, w / w[inb].mean(), base)
    mx, rms, x = best
    print(f"{a.n} sections{' + free delay' if a.free_delay else ''}: in-phase phase error against the source on {a.lo:.0f} .. {a.hi:.0f} Hz rms {np.degrees(rms):.3f} deg max {np.degrees(mx):.3f} deg")
    e0 = np.degrees(model(x) - tgt)
    if a.profile:
        for fq in (20, 25, 30, 35, 40, 50, 60, 80, 100):
            print(f"  err at {fq} Hz {e0[int(np.argmin(np.abs(f - fq)))]:.2f} deg")
        e = np.degrees(model(x) - tgt)
        for lo in [15 * 2 ** k for k in range(11)]:
            sel = (f >= lo) & (f < lo * 2)
            if sel.any():
                print(f"  {lo:7.0f} .. {lo * 2:7.0f} Hz  max {np.max(np.abs(e[sel])):6.3f} deg")
    if a.cpp:
        u = x[:-1] if a.free_delay else x
        print("corners:\n    " + ", ".join(f"{v:.17g}" for v in np.sort(corner(to_a(u), a.rate))))
        print(f"delay: {(x[-1] if a.free_delay else d0):.12g}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
