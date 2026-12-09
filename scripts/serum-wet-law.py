#!/usr/bin/env python3
# SynthyBoy - dry and wet gain of an effect's mix knob, by least squares on captures of the source and of ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-wet-law.py DIR WET1,WET2,... WETFULL [--window S0:S1]

DIR is an output directory of scripts/serum-fx-wet-scan.sh (ref/wetW.wav source output, ref/wetW-in.wav the unit's input, ours/wetW.wav our replay of that input). For every W the
output is modelled as y_W = d x + g y_WETFULL (x the input, y_WETFULL the output at the full-wet capture W = WETFULL): d, g by least squares over the window (both channels), for the
source and for ours. One line per W: `W  src d g (dB)  ours d g (dB)  residual dB of each model`. A residual far above -30 dB means the wet signal is not the same signal at that mix (a mix-dependent
effect state); d and g are then only indicative. Exit 0; 1 on a missing file."""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def load(path, a, b):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (float(np.iinfo(x.dtype).max + 1) if x.dtype.kind == "i" else 1.0)
    x = x.reshape(-1, 1) if x.ndim == 1 else x
    return x[int(a * rate):int(b * rate)]


def fit(x, full, y):
    m = np.stack([x.ravel(), full.ravel()], axis=1)
    sol = np.linalg.lstsq(m, y.ravel(), rcond=None)[0]
    res = y.ravel() - m @ sol
    return sol, 10 * np.log10(np.sum(res ** 2) / max(np.sum(y ** 2), 1e-30) + 1e-30)


def db(v):
    return 20 * np.log10(max(abs(v), 1e-9)) * (1 if v >= 0 else -1)


def main():
    ap = argparse.ArgumentParser(description="dry and wet gain of a mix knob by least squares")
    ap.add_argument("dir")
    ap.add_argument("wets")
    ap.add_argument("full")
    ap.add_argument("--window", default="1.0:2.5")
    args = ap.parse_args()
    a, b = (float(v) for v in args.window.split(":"))
    d = Path(args.dir)
    try:
        src_full = load(d / "ref" / f"wet{args.full}.wav", a, b)
        ours_full = load(d / "ours" / f"wet{args.full}.wav", a, b)
        for w in args.wets.split(","):
            x = load(d / "ref" / f"wet{w}-in.wav", a, b)
            ys = load(d / "ref" / f"wet{w}.wav", a, b)
            yo = load(d / "ours" / f"wet{w}.wav", a, b)
            n = min(len(x), len(ys), len(yo), len(src_full), len(ours_full))
            ss, rs = fit(x[:n], src_full[:n], ys[:n])
            so, ro = fit(x[:n], ours_full[:n], yo[:n])
            print(f"W {w:>5}  src d {ss[0]:+.4f} g {ss[1]:+.4f} ({db(ss[0]):+6.2f} {db(ss[1]):+6.2f} dB res {rs:6.1f})  ours d {so[0]:+.4f} g {so[1]:+.4f} ({db(so[0]):+6.2f} {db(so[1]):+6.2f} dB res {ro:6.1f})")
    except FileNotFoundError as exc:
        print(f"missing {exc}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
