#!/usr/bin/env python3
# SynthyBoy - waveform fit of the voice delay triangles of a Hyper stage on a continuous white-noise capture (start phase and rate per voice, common maximum delay).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-hyper-voice-fit.py DRY.wav WET.wav --phases L0,L1,..:R0,R1,.. --rates BASE_HZ --mults L0,..:R0,.. --dmax-ms 13.35 [--wet-mix 0.79745] [--seconds 2] [--channel left|right] [--fit] [--start-sample N]

DRY is the noise capture with the stage off, WET the same noise through the Hyper voices alone (Dimension off). The model of one channel is the engine path: voice v reads the input delayed by
Dmax * tri(phase0_v + rate_v * t) with linear interpolation (t counted from the first non-zero input sample), the sum goes through a 2-pole 240 Hz Butterworth high-pass and the output is
a * dry + b * high-passed sum (a and b solved by least squares). Without --fit the residual of the given parameters (relative to the WET rms, dB) is printed; with --fit the phases, the rates
(per voice) and the maximum delay are refined by non-linear least squares on the first --seconds of audio and printed with the residual before and after. --mults gives the per-voice rate
multipliers (rate_v = BASE * mult_v). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares
from scipy.signal import butter, lfilter


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    return rate, x


def tri(ph):
    ph = ph - np.floor(ph)
    return 1.0 - np.abs(2.0 * ph - 1.0)


def model(x, n0, n, rate, dmax_ms, phases, rates, hp, extra=0.0):
    """Voice sum (high-passed) over samples n0 .. n0 + n and the dry input of the same range."""
    idx = np.arange(n0, n0 + n)
    t = (idx - n0) / rate
    total = np.zeros(n)
    for ph0, f in zip(phases, rates):
        d = dmax_ms * 0.001 * rate * tri(ph0 + f * t) + extra
        pos = idx - d
        i0 = np.floor(pos).astype(int)
        frac = pos - i0
        lo = np.where(i0 >= 0, x[np.clip(i0, 0, len(x) - 1)], 0.0)
        hi = np.where(i0 + 1 >= 0, x[np.clip(i0 + 1, 0, len(x) - 1)], 0.0)
        total += lo * (1.0 - frac) + hi * frac
    return lfilter(hp[0], hp[1], total), x[n0:n0 + n]


def residual(theta, x, y, n0, n, rate, hp, nv):
    dmax = theta[0]
    phases, rates = theta[1:1 + nv], theta[1 + nv:1 + 2 * nv]
    v, d = model(x, n0, n, rate, dmax, phases, rates, hp, theta[1 + 2 * nv])
    a = np.stack([d, v], axis=1)
    coef, *_ = np.linalg.lstsq(a, y[n0:n0 + n], rcond=None)
    return y[n0:n0 + n] - a @ coef


def db(res, y, n0, n):
    return 20 * np.log10(np.sqrt(np.mean(res ** 2)) / np.sqrt(np.mean(y[n0:n0 + n] ** 2)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--phases", required=True)
    ap.add_argument("--rates", type=float, required=True)
    ap.add_argument("--mults", required=True)
    ap.add_argument("--dmax-ms", type=float, required=True)
    ap.add_argument("--seconds", default="2.0")
    ap.add_argument("--channel", default="left", choices=["left", "right"])
    ap.add_argument("--fit", action="store_true")
    ap.add_argument("--fix-extra", action="store_true", help="keep the extra delay at --extra while fitting")
    ap.add_argument("--geometry", action="store_true", help="fit only the maximum delay and the extra delay (phases and rates stay)")
    ap.add_argument("--fix-dmax", action="store_true", help="keep the maximum delay at --dmax-ms while fitting")
    ap.add_argument("--extra", type=float, default=0.0, help="extra delay of every voice in samples (model convention offset)")
    ap.add_argument("--start-sample", type=int, default=-1)
    a = ap.parse_args()
    try:
        rate, dry = load(a.dry)
        _, wet = load(a.wet)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ch = 0 if a.channel == "left" else 1
    side = 0 if ch == 0 else 1
    phases = np.array([float(s) for s in a.phases.split(":")[side].split(",")])
    mults = np.array([float(s) for s in a.mults.split(":")[side].split(",")])
    nv = len(phases)
    x, y = dry[:, ch], wet[:, ch]
    nz = np.nonzero(x)[0]
    n0 = a.start_sample if a.start_sample >= 0 else int(nz[0])
    b, aa = butter(2, 240.0 / (rate / 2), btype="high")
    theta = np.concatenate([[a.dmax_ms], phases, a.rates * mults, [a.extra]])
    theta0 = theta.copy()
    for seconds in [float(s) for s in a.seconds.split(",")]:
        n = min(int(seconds * rate), len(x) - n0)
        print("start sample %d, %d samples, residual of the current parameters %.2f dB" % (n0, n, db(residual(theta, x, y, n0, n, rate, (b, aa), nv), y, n0, n)))
        if not a.fit:
            continue
        free = np.ones(len(theta), dtype=bool)
        if a.fix_extra:
            free[-1] = False
        if a.fix_dmax:
            free[0] = False
        if a.geometry:
            free[1:-1] = False
        scale = np.concatenate([[0.05], np.full(nv, 0.01), np.full(nv, 0.002), [0.05]])

        def sub(p, base=theta.copy(), free=free, n=n):
            full = base.copy()
            full[free] = p
            return residual(full, x, y, n0, n, rate, (b, aa), nv)

        sol = least_squares(sub, theta[free], x_scale=scale[free], method="lm")
        theta[free] = sol.x
        print("fitted over %.1f s: residual %.2f dB, Dmax %.4f ms, extra delay %.4f samples" % (seconds, db(residual(theta, x, y, n0, n, rate, (b, aa), nv), y, n0, n), theta[0], theta[-1]))
    if a.fit:
        for v in range(nv):
            print("  voice %d: phase0 %.5f (was %.5f)  rate %.5f Hz (was %.5f, mult %.4f)" % (v, theta[1 + v], phases[v], theta[1 + nv + v], theta0[1 + nv + v], theta[1 + nv + v] / a.rates))
    return 0


if __name__ == "__main__":
    sys.exit(main())
