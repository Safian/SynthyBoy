#!/usr/bin/env python3
# SynthyBoy - run a WAV through a fitted allpass cascade (scripts/serum-allpass-fit.py --json) and write the result.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-allpass-apply.py FIT.json IN.wav OUT.wav [--z2] [--mix 1.0]

The model of the fit file: e^{j c} z^-D prod_i (a_i + z^-1) / (1 + a_i z^-1) with a_i = (tan(pi fc_i / rate) - 1) / (1 + tan(pi fc_i / rate)); the output is the
real part of the signal through the sections (double precision, one section after the other, every channel alike), then the fractional delay D by
a frequency-domain phase ramp. The constant phase c is not applied (it belongs to the I / Q rotation of a shifter, not to the real signal path).
--mix m writes m * wet + (1 - m) * dry; --rotate DEG rotates every positive frequency by DEG degrees (an ideal Hilbert rotation, DC and Nyquist keep their phase). Exit 0; 1 on a bad file."""
import argparse
import json
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import lfilter


def main():
    ap = argparse.ArgumentParser(description="run a WAV through a fitted allpass cascade")
    ap.add_argument("fit")
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--z2", action="store_true")
    ap.add_argument("--mix", type=float, default=1.0)
    ap.add_argument("--rotate", type=float, default=0.0, help="rotate the phase of every frequency by this many degrees (ideal Hilbert: Re[analytic e^{j phi}]) after the cascade")
    a = ap.parse_args()
    try:
        fit = json.load(open(a.fit))
        rate, x = wavfile.read(a.inp)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    x = x.astype(np.float64) / (float(np.iinfo(x.dtype).max + 1) if x.dtype.kind == "i" else 1.0)
    if x.ndim == 1:
        x = x.reshape(-1, 1)
    y = x.copy()
    for fc in fit["corner_hz"]:
        t = np.tan(np.pi * fc / rate)
        c = (t - 1) / (1 + t)
        b, den = np.array([c, 1.0]), np.array([1.0, c])
        if a.z2:
            b, den = np.array([c, 0.0, 1.0]), np.array([1.0, 0.0, c])
        y = lfilter(b, den, y, axis=0)
    n = y.shape[0]
    if a.rotate:
        spec = np.fft.rfft(y, axis=0)
        spec = spec * np.exp(1j * np.radians(a.rotate))
        spec[0] = spec[0].real * np.cos(np.radians(a.rotate)) if False else spec[0]
        y = np.fft.irfft(spec, n, axis=0)
    nf = 1 << int(np.ceil(np.log2(n + 4096)))
    ramp = np.exp(-2j * np.pi * np.arange(nf // 2 + 1) / nf * fit["delay"])
    y = np.fft.irfft(np.fft.rfft(y, nf, axis=0) * ramp[:, None], nf, axis=0)[:n]
    y = a.mix * y + (1 - a.mix) * x
    wavfile.write(a.out, rate, y.astype(np.float32))
    return 0


if __name__ == "__main__":
    sys.exit(main())
