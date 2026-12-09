#!/usr/bin/env python3
# SynthyBoy - the -3 dB frequency of a filter from noise captures: output spectrum over input spectrum, per capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-filter-3db.py IN.wav OUT.wav [OUT.wav ...] [--type hp|lp] [--freqs 20,50,100] [--start 1.5] [--length 3] [--pass-lo 2000] [--pass-hi 8000]

IN.wav is the noise capture without the filter, every OUT.wav the capture with it (same length). The Welch mid-channel power spectrum ratio OUT / IN of the window is
smoothed over 1/12-octave bands; the passband level is the median of the ratio between --pass-lo and --pass-hi (a high pass; for --type lp the median between 20 and 100 Hz).
Prints per OUT: the passband level in dB, the frequency where the response is 3 dB below it (the first crossing from the stop side: for hp the lowest frequency that reaches
passband - 3 dB, for lp the lowest above the passband region that falls below it) and the response in dB at 20 / 50 / 100 / 200 / 400 Hz. Exit 0; 1 on an unreadable file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares
from scipy.signal import welch


def mid(path, start, length):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    if x.ndim > 1:
        x = x.mean(axis=1)
    a, b = int(start * rate), int((start + length) * rate)
    return rate, x[a:b]


def response(inp, out, rate):
    nper = 1 << 16
    f, pi = welch(inp, rate, nperseg=nper)
    _, po = welch(out, rate, nperseg=nper)
    edges = 20.0 * 2.0 ** (np.arange(0, 12 * 10 + 1) / 12.0)
    centres, vals = [], []
    for lo, hi in zip(edges[:-1], edges[1:]):
        sel = (f >= lo) & (f < hi)
        if sel.any() and pi[sel].sum() > 0:
            centres.append(np.sqrt(lo * hi))
            vals.append(10 * np.log10(po[sel].sum() / pi[sel].sum() + 1e-30))
    return np.array(centres), np.array(vals)


def fit_hp2(c, v, hi):
    sel = (c >= 20.0) & (c <= hi)
    f, y = c[sel], v[sel]

    def model(p):
        g, f0, q = p
        s = 1j * f / f0
        return 20 * np.log10(np.abs(g * s * s / (s * s + s / q + 1.0)) + 1e-12)

    best = None
    for f0 in (60.0, 100.0, 150.0, 250.0, 400.0):
        for q in (0.6, 1.5, 4.0):
            r = least_squares(lambda p: model(p) - y, [0.5, f0, q], bounds=([1e-3, 10.0, 0.2], [10.0, 5000.0, 50.0]))
            if best is None or r.cost < best.cost:
                best = r
    g, f0, q = best.x
    rms = float(np.sqrt(np.mean((model(best.x) - y) ** 2)))
    return f"gain {20 * np.log10(g):+.2f} dB f0 {f0:.1f} Hz Q {q:.3f} rms {rms:.2f} dB"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inp")
    ap.add_argument("outs", nargs="+")
    ap.add_argument("--type", default="hp", choices=("hp", "lp"))
    ap.add_argument("--start", type=float, default=1.5)
    ap.add_argument("--length", type=float, default=3.0)
    ap.add_argument("--pass-lo", type=float, default=2000.0)
    ap.add_argument("--pass-hi", type=float, default=8000.0)
    ap.add_argument("--freqs", default="20,50,100,200,400", help="comma list of the frequencies (Hz) whose response is printed")
    ap.add_argument("--fit", default="", choices=("", "hp2"), help="hp2: also fit gain, corner and Q of an analogue second-order high pass g s^2 / (s^2 + w s / Q + w^2) to the response between 20 Hz and --fit-hi")
    ap.add_argument("--fit-hi", type=float, default=4000.0)
    a = ap.parse_args()
    freqs = [float(q) for q in a.freqs.split(",")]
    try:
        rate, inp = mid(a.inp, a.start, a.length)
        for path in a.outs:
            r2, out = mid(path, a.start, a.length)
            c, v = response(inp, out, rate)
            if a.type == "hp":
                sel = (c >= a.pass_lo) & (c <= a.pass_hi)
            else:
                sel = (c >= 20) & (c <= 100)
            pb = float(np.median(v[sel]))
            f3 = float("nan")
            if a.type == "hp":
                # the first band from which the response stays within 3 dB of the passband
                idx = None
                for i in range(len(v)):
                    if np.all(v[i:][c[i:] <= a.pass_hi] >= pb - 3.0):
                        idx = i
                        break
                if idx is not None and idx > 0:
                    x0, x1, y0, y1 = c[idx - 1], c[idx], v[idx - 1], v[idx]
                    t = (pb - 3.0 - y0) / (y1 - y0) if y1 != y0 else 0.0
                    f3 = float(np.exp(np.log(x0) + t * (np.log(x1) - np.log(x0))))
            else:
                for i in range(len(v)):
                    if c[i] > 100 and v[i] < pb - 3.0:
                        if i > 0:
                            x0, x1, y0, y1 = c[i - 1], c[i], v[i - 1], v[i]
                            t = (pb - 3.0 - y0) / (y1 - y0) if y1 != y0 else 0.0
                            f3 = float(np.exp(np.log(x0) + t * (np.log(x1) - np.log(x0))))
                        break
            at = [float(np.interp(np.log(q), np.log(c), v)) for q in freqs]
            name = path.rsplit("/", 1)[-1].replace(".wav", "")
            print(f"{name} pass {pb:+.2f} f3 {f3:.1f} Hz  at " + "/".join(f"{q:g}" for q in freqs) + ": " + " ".join(f"{q:+.1f}" for q in at))
            if a.fit == "hp2":
                print(f"{name} fit {fit_hp2(c, v, a.fit_hi)}")
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
