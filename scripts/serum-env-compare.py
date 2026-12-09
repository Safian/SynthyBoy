#!/usr/bin/env python3
# SynthyBoy - per window level (dB) of several captures and their difference to the first one (where an envelope error comes from).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-env-compare.py REF.wav OTHER.wav... [--win 0.2] [--start 0] [--end 0] [--min-db -90] [--band LO:HI]

One row per window: the start time, the rms level (dB, both channels) of REF, then for every OTHER its level minus the level of REF. Windows where REF is below --min-db are printed with `.`.
The last line gives the mean absolute difference over the windows within 60 dB of the REF peak window, per OTHER. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt


def load(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4.0:
        d /= 32768.0
    return rate, (d if d.ndim == 2 else np.stack([d, d], 1))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ref")
    ap.add_argument("others", nargs="+")
    ap.add_argument("--win", type=float, default=0.2)
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--min-db", type=float, default=-90.0)
    ap.add_argument("--band", default="", help="LO:HI Hz, a zero-phase band-pass on every capture first")
    a = ap.parse_args()
    rate, r = load(a.ref)
    others = [load(p)[1] for p in a.others]
    if a.band:
        lo, hi = (float(v) for v in a.band.split(":"))
        sos = butter(2, [lo, hi], btype="band", fs=rate, output="sos")
        r = sosfiltfilt(sos, r, axis=0)
        others = [sosfiltfilt(sos, o, axis=0) for o in others]
    n = min([len(r)] + [len(o) for o in others])
    end = int((a.end or n / rate) * rate)
    w = int(a.win * rate)

    def level(x, s):
        return 10 * np.log10(max(np.mean(x[s:s + w] ** 2), 1e-24))

    rows = []
    for s in range(int(a.start * rate), min(end, n) - w + 1, w):
        lr = level(r, s)
        rows.append((s / rate, lr, [level(o, s) - lr for o in others]))
    peak = max(x[1] for x in rows)
    for t, lr, ds in rows:
        cells = "  ".join((f"{d:+7.2f}" if lr >= a.min_db else "      .") for d in ds)
        print(f"{t:6.2f}  {lr:7.2f}  {cells}")
    sel = [x for x in rows if x[1] >= peak - 60.0]
    means = [np.mean([abs(x[2][i]) for x in sel]) for i in range(len(others))]
    print("mean abs difference within 60 dB of the peak: " + "  ".join(f"{m:.3f}" for m in means))
    return 0


if __name__ == "__main__":
    sys.exit(main())
