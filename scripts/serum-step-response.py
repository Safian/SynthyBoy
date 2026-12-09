#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Step responses of a sampled source series (scripts/serum-lfo-level-probe.py writes `time value` files): the time a rising and a falling step takes to go 10 -> 90 % and 63 %.

Usage: scripts/serum-step-response.py SERIES.txt [SERIES.txt ...] [--min-step 0.15] [--step-period 0.5]
  A step is a jump of at least --min-step between two successive points of a hold in the plain (unsmoothed) source; the series given here are the SMOOTHED ones, so the steps are
  found as the places where the value starts to move after a flat stretch: the start is the last point of the flat stretch and the end the first point within 2 % of the final
  value. Prints per file and direction (up / down) the mean and the number of steps of: t10_90 (s) and t63 (s). Exit 0.
"""
import argparse
import sys

import numpy as np


def steps(t, v, min_step, flat=0.004):
    out = []
    i = 1
    n = len(v)
    while i < n - 3:
        if abs(v[i] - v[i - 1]) <= flat and abs(v[i + 1] - v[i]) > flat:
            # a move starts after a flat stretch
            j = i + 1
            while j < n - 1 and abs(v[j + 1] - v[j]) > flat:
                j += 1
            if abs(v[j] - v[i]) >= min_step:
                out.append((i, j))
            i = j
        i += 1
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("series", nargs="+")
    ap.add_argument("--min-step", type=float, default=0.15)
    a = ap.parse_args()
    for path in a.series:
        d = np.loadtxt(path)
        t, v = d[:, 0], d[:, 1]
        res = {"up": [], "down": []}
        for i, j in steps(t, v, a.min_step):
            lo, hi = v[i], v[j]
            span = hi - lo
            fr = (v[i:j + 1] - lo) / span
            tt = t[i:j + 1] - t[i]
            t10 = float(np.interp(0.1, fr, tt)) if fr[0] <= 0.1 <= fr[-1] else float("nan")
            t90 = float(np.interp(0.9, fr, tt)) if fr[0] <= 0.9 <= fr[-1] else float("nan")
            t63 = float(np.interp(0.63, fr, tt)) if fr[0] <= 0.63 <= fr[-1] else float("nan")
            res["up" if span > 0 else "down"].append((t90 - t10, t63))
        line = [path.rsplit("/", 1)[-1]]
        for k in ("up", "down"):
            r = np.array(res[k]) if res[k] else np.zeros((0, 2))
            if len(r):
                line.append(f"{k}: n={len(r)} t10_90={np.nanmean(r[:, 0]):.3f} t63={np.nanmean(r[:, 1]):.3f}")
            else:
                line.append(f"{k}: n=0")
        print("  ".join(line))
    return 0


if __name__ == "__main__":
    sys.exit(main())
