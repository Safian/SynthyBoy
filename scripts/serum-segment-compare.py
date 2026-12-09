#!/usr/bin/env python3
# SynthyBoy - compare segments of one capture (or segments of two captures) sample by sample: is a later note a repeat of an earlier one.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-segment-compare.py A.wav START_S LEN_S OTHER_START_S [OTHER_START_S ...] [--other B.wav] [--max-shift-ms 2]

Cuts LEN_S seconds from A.wav at START_S and from A.wav (or --other B.wav) at every OTHER_START_S and prints, per channel, the rms of the difference relative to the rms of the first segment (dB)
for the best integer shift within +-max-shift-ms. 0 dB or more: the segments are unrelated; below -30 dB: the same signal. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4.0:
        d = d / 32768.0
    return rate, d


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("wav")
    ap.add_argument("start", type=float)
    ap.add_argument("length", type=float)
    ap.add_argument("others", type=float, nargs="+")
    ap.add_argument("--other", default="")
    ap.add_argument("--max-shift-ms", type=float, default=2.0)
    a = ap.parse_args()
    try:
        rate, x = load(a.wav)
        _, y = load(a.other) if a.other else (rate, x)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = int(a.length * rate)
    s0 = int(a.start * rate)
    ref = x[s0:s0 + n]
    maxs = int(a.max_shift_ms * 0.001 * rate)
    for o in a.others:
        res = []
        for ch in range(ref.shape[1]):
            best = None
            for sh in range(-maxs, maxs + 1):
                seg = y[int(o * rate) + sh:int(o * rate) + sh + n, ch]
                if len(seg) < n:
                    continue
                e = np.sqrt(np.mean((seg - ref[:, ch]) ** 2)) / max(np.sqrt(np.mean(ref[:, ch] ** 2)), 1e-12)
                if best is None or e < best[0]:
                    best = (e, sh)
            res.append(f"ch{ch} {20 * np.log10(max(best[0], 1e-9)):+7.2f} dB (shift {best[1]})" if best else f"ch{ch} n/a")
        print(f"{a.start:g} vs {o:g}: " + "  ".join(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
