#!/usr/bin/env python3
# SynthyBoy - onset of the gain reduction of a dynamics stage on a held note: time to 50 / 63 / 90 percent of the settled reduction, source and ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-gr-onset.py IN.wav OUT.wav [OUT2.wav ...] [--win-ms 4] [--settle FROM:TO] [--search S]

IN is the input of the stage (same note, stage inactive), every OUT the output of a stage run. The gain out - in is taken per window (RMS, dB); the onset is the first
window whose input is above -60 dB, the settled reduction is the mean gain between the --settle seconds (default 1.0:1.8). Prints per OUT: the settled gain and the time
(ms after the onset) at which 50 / 63.2 / 90 percent of it is reached within the first --search seconds (default 0.6). Exit 0; 1 on a bad file."""
import argparse
import os
import sys

import numpy as np
from scipy.io import wavfile


def mono(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    return rate, 0.5 * (x[:, 0] + x[:, 1])


def levels(x, win):
    n = len(x) // win
    return 10 * np.log10(np.mean(x[:n * win].reshape(n, win) ** 2, axis=1) + 1e-24)


def main():
    ap = argparse.ArgumentParser(description="onset time of the gain reduction of a stage")
    ap.add_argument("inp")
    ap.add_argument("outs", nargs="+")
    ap.add_argument("--win-ms", type=float, default=4.0)
    ap.add_argument("--settle", default="1.0:1.8")
    ap.add_argument("--search", type=float, default=0.6)
    ap.add_argument("--ref", help="a source capture of the same stage: every line then also gives its settled gain, the difference and the rms difference of the gain curve within --search")
    a = ap.parse_args()
    try:
        rate, xin = mono(a.inp)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    win = int(rate * a.win_ms / 1000)
    lin = levels(xin, win)
    onset = int(np.argmax(lin > -60.0))
    s0, s1 = (int(float(v) * rate / win) for v in a.settle.split(":"))
    for path in a.outs:
        try:
            _, y = mono(path)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        gain = levels(y, win) - lin
        settled = float(np.mean(gain[s0:s1]))
        end = onset + int(a.search * rate / win)
        cells = []
        for frac in (0.5, 0.632, 0.9):
            hit = np.nonzero(gain[onset:end] <= frac * settled)[0] if settled < 0 else np.nonzero(gain[onset:end] >= frac * settled)[0]
            cells.append(f"{frac * 100:4.1f}% {(hit[0] * a.win_ms if len(hit) else float('nan')):6.1f} ms")
        extra = ""
        if a.ref:
            try:
                _, yr = mono(a.ref)
            except (OSError, ValueError) as e:
                print(e, file=sys.stderr)
                return 1
            gr = levels(yr, win) - lin
            sr = float(np.mean(gr[s0:s1]))
            extra = f"  | ref {sr:7.2f} dB  settled diff {settled - sr:+6.2f} dB  curve rms {float(np.sqrt(np.mean((gain[onset:end] - gr[onset:end]) ** 2))):5.2f} dB"
        print(f"{os.path.splitext(os.path.basename(path))[0]:14s} settled {settled:7.2f} dB  " + "  ".join(cells) + extra)
    return 0


if __name__ == "__main__":
    sys.exit(main())
