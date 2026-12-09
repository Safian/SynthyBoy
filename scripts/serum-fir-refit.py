#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Refit a FIR tap array to a target magnitude, keeping the phase of the old taps (least squares on a dense frequency grid).

Usage: scripts/serum-fir-refit.py HEADER ARRAY [--target-db FILE | --flat] [--taps N] [--grid 4096] [--phase-until HZ] [--rate 48000]
  The old taps' response is H0 (magnitude M0, phase P0). The target is magnitude 1 (--flat) or the dB table of FILE (`kHz dB` per line, linear interpolation) times
  M0, with the phase of the old taps up to --phase-until (default: the whole band; above it the phase is left free by giving that part zero weight on the phase error:
  only the magnitude is fitted there). Solves for N taps (default: the length of ARRAY, the same group delay: the taps are fitted with the same index origin) the
  least squares of the complex error, with a weight 1 below --phase-until and a magnitude only fit above. Prints the new taps as C++ floats and the magnitude / phase delay
  error table and the first samples of the step response, old against new. Exit 0 / 1.
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np
from scipy.optimize import least_squares


def taps(path: Path, name: str) -> np.ndarray:
    text = path.read_text()
    m = re.search(r"\b" + re.escape(name) + r"\[\]\s*=\s*\{([^}]*)\}", text)
    if not m:
        raise SystemExit(f"array {name} not found in {path}")
    return np.array([float(v) for v in re.findall(r"[-+]?\d*\.\d+(?:[eE][-+]?\d+)?", m.group(1))])


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("header", type=Path)
    ap.add_argument("array")
    ap.add_argument("--flat", action="store_true")
    ap.add_argument("--target-db", type=Path)
    ap.add_argument("--taps", type=int, default=0)
    ap.add_argument("--grid", type=int, default=4096)
    ap.add_argument("--phase-until", type=float, default=24000.0)
    ap.add_argument("--rate", type=float, default=48000.0)
    a = ap.parse_args()
    h0 = taps(a.header, a.array)
    n = a.taps or len(h0)
    w = np.linspace(0, np.pi, a.grid)
    f = w * a.rate / (2 * np.pi)
    e0 = np.exp(-1j * np.outer(w, np.arange(len(h0))))
    H0 = e0 @ h0
    if a.target_db:
        t = np.loadtxt(a.target_db)
        mag = 10 ** (np.interp(f / 1000.0, t[:, 0], t[:, 1]) / 20) * np.abs(H0)
    else:
        mag = np.ones_like(f)
    ph = np.unwrap(np.angle(H0))
    target = mag * np.exp(1j * ph)
    en = np.exp(-1j * np.outer(w, np.arange(n)))
    phase_w = (f <= a.phase_until).astype(float)

    def resid(x):
        H = en @ x
        mag_err = np.abs(H) - mag
        ph_err = np.abs(H - target) * phase_w
        return np.concatenate([mag_err, ph_err * 0.5])

    sol = least_squares(resid, np.pad(h0, (0, max(0, n - len(h0))))[:n], method="lm", xtol=1e-14, ftol=1e-14, max_nfev=20000)
    h = sol.x
    H = en @ h
    print("taps = " + ", ".join(f"{v:.9f}f" for v in h))
    print(f"dc gain {h.sum():.6f} (old {h0.sum():.6f})")
    for k in range(0, 25):
        i = int(np.argmin(np.abs(f - k * 1000)))
        d_old = -ph[i] / w[i] if w[i] > 0 else float("nan")
        d_new = -np.unwrap(np.angle(H))[i] / w[i] if w[i] > 0 else float("nan")
        print(f"  {k:2d} kHz  old {20 * np.log10(abs(H0[i])):7.2f} dB  new {20 * np.log10(abs(H[i])):7.2f} dB  target {20 * np.log10(mag[i]):7.2f}  phase err {np.degrees(np.angle(H[i] / target[i])):7.2f} deg")
    print("step old: " + " ".join(f"{v:.4f}" for v in np.cumsum(h0)[:26]))
    print("step new: " + " ".join(f"{v:.4f}" for v in np.cumsum(h)[:26]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
