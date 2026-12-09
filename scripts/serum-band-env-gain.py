#!/usr/bin/env python3
# SynthyBoy - gain of a stage per frequency band over time from zero-phase band-pass envelopes (short windows, no FFT window leakage).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-band-env-gain.py IN.wav OUT.wav [OUT2.wav ...] [--bands 40:160,160:640,640:2560,2560:10240] [--win-ms 20] [--start 0] [--end 0] [--rms-db] [--power]

The mid channel of the input and of every output is split into the bands with zero-phase Butterworth band-passes (order 4 twice), the rms of every window of --win-ms is taken, and per window
and band the input level (dB) and, per output, output minus input (dB) are printed. Windows with an input band level below -90 dB print a dash. --power prints the level of the output
instead of the difference. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt


def load_mid(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4.0:
        d = d / 32768.0
    return rate, (0.5 * (d[:, 0] + d[:, 1]) if d.ndim > 1 else d)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inp")
    ap.add_argument("outs", nargs="+")
    ap.add_argument("--bands", default="40:160,160:640,640:2560,2560:10240")
    ap.add_argument("--win-ms", type=float, default=20.0)
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--power", action="store_true")
    a = ap.parse_args()
    try:
        rate, x = load_mid(a.inp)
        ys = [load_mid(p)[1] for p in a.outs]
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    bands = [tuple(float(v) for v in b.split(":")) for b in a.bands.split(",")]
    n = max(int(a.win_ms * 0.001 * rate), 1)
    end = min(int((a.end if a.end > 0 else len(x) / rate) * rate), len(x), *[len(y) for y in ys])
    first = int(a.start * rate)
    sos = [butter(4, [lo, min(hi, rate * 0.49)], btype="band", fs=rate, output="sos") for lo, hi in bands]
    sigs = [[sosfiltfilt(s, v[:end]) for s in sos] for v in [x] + ys]
    print("t      " + " | ".join(f"{int(lo)}-{int(hi)} in  " + " ".join(f"o{k + 1:<5d}" for k in range(len(ys))) for lo, hi in bands))
    for i in range(first, end - n, n):
        cells = []
        for b in range(len(bands)):
            lv = [10 * np.log10(max(np.mean(s[b][i:i + n] ** 2), 1e-20)) for s in sigs]
            if lv[0] < -90:
                cells.append("   -   " + " ".join("  -   " for _ in ys))
            elif a.power:
                cells.append(" ".join(f"{v:+6.1f}" for v in lv))
            else:
                cells.append(f"{lv[0]:+6.1f} " + " ".join(f"{v - lv[0]:+6.2f}" for v in lv[1:]))
        print(f"{i / rate:5.3f}  " + " | ".join(cells))
    return 0


if __name__ == "__main__":
    sys.exit(main())
