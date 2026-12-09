#!/usr/bin/env python3
# SynthyBoy - gain of a stage per frequency band over time: output band energy minus input band energy in windows, for several outputs.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-band-gain-series.py IN.wav OUT.wav [OUT2.wav ...] [--bands 40:160,160:640,640:2560,2560:10240] [--win 0.25] [--start 0] [--end 0]

For every window of --win seconds (mid channel) and every band the level of the input and, for each output, output minus input in dB (one column per output after the input level).
Windows with a band level below -90 dB are marked with a dash. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load_mid(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.dtype != np.float64 or np.abs(d).max() > 4.0:
        d = d / 32768.0
    return rate, (0.5 * (d[:, 0] + d[:, 1]) if d.ndim > 1 else d)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inp")
    ap.add_argument("outs", nargs="+")
    ap.add_argument("--bands", default="40:160,160:640,640:2560,2560:10240")
    ap.add_argument("--win", type=float, default=0.25)
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    a = ap.parse_args()
    try:
        rate, x = load_mid(a.inp)
        ys = [load_mid(p)[1] for p in a.outs]
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    bands = [tuple(float(v) for v in b.split(":")) for b in a.bands.split(",")]
    n = int(a.win * rate)
    end = int((a.end if a.end > 0 else len(x) / rate) * rate)
    freqs = np.fft.rfftfreq(n, 1.0 / rate)
    win = np.hanning(n)

    def band_db(sig, i):
        spec = np.abs(np.fft.rfft(sig[i:i + n] * win)) ** 2
        return [10 * np.log10(max(spec[(freqs >= lo) & (freqs < hi)].sum(), 1e-20)) - 20 * np.log10(n / 2) for lo, hi in bands]

    print("t      " + " | ".join(f"{int(lo)}-{int(hi)} in  " + " ".join(f"o{k + 1:<5d}" for k in range(len(ys))) for lo, hi in bands))
    for i in range(int(a.start * rate), min(end, len(x)) - n, n):
        base = band_db(x, i)
        outs = [band_db(y, i) for y in ys if len(y) >= i + n]
        cells = []
        for b in range(len(bands)):
            if base[b] < -90:
                cells.append("   -   " + " ".join("  -   " for _ in outs))
            else:
                cells.append(f"{base[b]:+6.1f} " + " ".join(f"{o[b] - base[b]:+6.2f}" for o in outs))
        print(f"{i / rate:5.2f}  " + " | ".join(cells))
    return 0


if __name__ == "__main__":
    sys.exit(main())
