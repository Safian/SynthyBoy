#!/usr/bin/env python3
# SynthyBoy - fit the corner frequency of a Butterworth high-pass or low-pass of a given order to a measured complex transfer function.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-butter-fit.py TF.csv --kind highpass|lowpass [--orders 1,2,3,4] [--fmin HZ] [--fmax HZ] [--rate 48000] [--const-delay]

TF.csv comes from scripts/serum-tf-table.py --csv (columns f_hz, gain_db, phase_deg, coherence; bins with a coherence below 0.9 are dropped). For every order the corner
frequency of the digital (bilinear) Butterworth filter is fitted by least squares on the complex error between --fmin and --fmax (a gain factor and, with --const-delay, a
delay in samples are fitted as well). Prints per order: corner Hz, gain, delay, rms complex error in dB and the worst gain error in dB. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares
from scipy.signal import butter, freqz


def main():
    ap = argparse.ArgumentParser(description="fit a Butterworth corner to a measured transfer function")
    ap.add_argument("csv")
    ap.add_argument("--kind", required=True, choices=["highpass", "lowpass"])
    ap.add_argument("--orders", default="1,2,3,4")
    ap.add_argument("--fmin", type=float, default=2.0)
    ap.add_argument("--fmax", type=float, default=400.0)
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--const-delay", action="store_true")
    a = ap.parse_args()
    try:
        d = np.genfromtxt(a.csv, delimiter=",", names=True)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    m = (d["coherence"] > 0.9) & (d["f_hz"] >= a.fmin) & (d["f_hz"] <= a.fmax)
    f = d["f_hz"][m]
    meas = 10 ** (d["gain_db"][m] / 20) * np.exp(1j * np.radians(d["phase_deg"][m]))
    for order in [int(x) for x in a.orders.split(",")]:
        def model(p):
            fc = np.exp(p[0])
            b, den = butter(order, fc / (a.rate / 2), btype="high" if a.kind == "highpass" else "low")
            _, h = freqz(b, den, worN=f, fs=a.rate)
            return h * p[1] * np.exp(-2j * np.pi * f / a.rate * (p[2] if a.const_delay else 0.0))

        def resid(p):
            e = model(p) - meas
            return np.concatenate([e.real, e.imag])

        best = None
        for fc0 in (1.5, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0):
            r = least_squares(resid, [np.log(fc0), 1.0, 0.0], method="lm", max_nfev=400)
            if best is None or r.cost < best.cost:
                best = r
        h = model(best.x)
        err = np.sqrt(np.mean(np.abs(h - meas) ** 2))
        print(f"order {order}: corner {np.exp(best.x[0]):.3f} Hz  gain {best.x[1]:.4f}  delay {best.x[2] if a.const_delay else 0:.3f}  rms error {20 * np.log10(err + 1e-12):.1f} dB  worst gain error {np.abs(20 * np.log10(np.abs(h / meas))).max():.3f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
