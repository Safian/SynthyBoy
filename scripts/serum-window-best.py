#!/usr/bin/env python3
# SynthyBoy - per time window, the replay of a parameter grid whose level (or a band level) is nearest to the source output: shows how a routed parameter moved in the source.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-window-best.py SOURCE.wav LABEL=REPLAY.wav [LABEL=REPLAY.wav ...] [--win 0.25] [--start 0] [--end 0] [--band LO:HI] [--min-db -80]

For every window of --win seconds (mid channel, optionally band limited by --band in Hz) the level of SOURCE.wav and of every replay is printed in dB, then the LABEL (a number) at which the
replay level crosses the source level (linear interpolation between the neighbouring labels; `<` / `>` when the source is outside the labels). Windows with a source level below --min-db are
left out. Used to read the effective value of a routed effect parameter (for example the Wet of a chorus whose Wet comes from a velocity route) from identical-input replays at constant values.
Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    return rate, (0.5 * (x[:, 0] + x[:, 1]) if x.ndim == 2 else x)


def band(x, rate, lo, hi):
    n = len(x)
    f = np.fft.rfft(x)
    fr = np.fft.rfftfreq(n, 1.0 / rate)
    f[(fr < lo) | (fr > hi)] = 0.0
    return np.fft.irfft(f, n)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source")
    ap.add_argument("replays", nargs="+")
    ap.add_argument("--win", type=float, default=0.25)
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--band", default="")
    ap.add_argument("--min-db", type=float, default=-80.0)
    a = ap.parse_args()
    try:
        rate, src = load(a.source)
        reps = []
        for r in a.replays:
            label, path = r.split("=", 1)
            reps.append((float(label), load(path)[1]))
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    reps.sort(key=lambda v: v[0])
    n = min([len(src)] + [len(v[1]) for v in reps])
    sigs = [src[:n]] + [v[1][:n] for v in reps]
    if a.band:
        lo, hi = (float(v) for v in a.band.split(":"))
        sigs = [band(s, rate, lo, hi) for s in sigs]
    w = int(a.win * rate)
    end = int((a.end if a.end > 0 else n / rate) * rate)
    print("t       source  " + "  ".join(f"{v[0]:6g}" for v in reps) + "   best")
    for s in range(int(a.start * rate), end - w + 1, w):
        lv = [10.0 * np.log10(float(np.mean(x[s:s + w] ** 2)) + 1e-20) for x in sigs]
        if lv[0] < a.min_db:
            continue
        labels = [v[0] for v in reps]
        target = lv[0]
        rl = lv[1:]
        best = "?"
        if target <= min(rl):
            best = "<" + f"{labels[int(np.argmin(rl))]:g}"
        elif target >= max(rl):
            best = ">" + f"{labels[int(np.argmax(rl))]:g}"
        else:
            for i in range(len(rl) - 1):
                if (rl[i] - target) * (rl[i + 1] - target) <= 0 and rl[i] != rl[i + 1]:
                    best = f"{labels[i] + (labels[i + 1] - labels[i]) * (target - rl[i]) / (rl[i + 1] - rl[i]):.1f}"
                    break
        print(f"{s / rate:6.2f} {lv[0]:7.1f} " + "  ".join(f"{x:6.1f}" for x in lv[1:]) + f"   {best}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
