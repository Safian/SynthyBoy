#!/usr/bin/env python3
# SynthyBoy - the two chorus taps of clicks at given times (Wiener deconvolution per click), for one or several captures side by side.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-chorus-clicks.py DRY.wav WET.wav [WET2.wav ...] --times 0.05,0.3,0.55 [--win 0.06] [--max-ms 75] [--channel left|right]

DRY is the capture of the clicks with the stage off, every WET the same clicks through the chorus. For every click time (seconds) the two delayed taps with the
largest gain (as scripts/serum-chorus-track.py click_taps) are printed per capture as `D1 D2` in ms (D1 < D2), the centre of the pair last. Used where the click
spacing is not regular (pause rule of the sweep). Exit 0; 1 on a bad file."""
import argparse
import importlib.util
import os
import sys

import numpy as np

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("chtrack", os.path.join(here, "serum-chorus-track.py"))
chtrack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(chtrack)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wets", nargs="+")
    ap.add_argument("--times", required=True)
    ap.add_argument("--win", type=float, default=0.06)
    ap.add_argument("--max-ms", type=float, default=75.0)
    ap.add_argument("--channel", default="left", choices=["left", "right"])
    ap.add_argument("--score", action="store_true", help="print only the rms and the mean of OTHER - first WET of D1 and D2 over the clicks where every capture has two taps, the first click excluded")
    a = ap.parse_args()
    try:
        rate, x = chtrack.load(a.dry)
        wets = [chtrack.load(p)[1] for p in a.wets]
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ch = 0 if a.channel == "left" else 1
    w, hi = int(a.win * rate), int(a.max_ms * 0.001 * rate)
    rows = []
    for t in [float(v) for v in a.times.split(",")]:
        s = int(t * rate)
        cells = []
        pair = []
        for y in wets:
            taps = chtrack.click_taps(x[s:s + w, ch], y[s:s + w, ch], rate, hi)
            if len(taps) >= 2:
                d = sorted(v[0] for v in taps[:2])
                pair.append(d)
                cells.append(f"{d[0]:7.2f} {d[1]:7.2f} c {0.5 * (d[0] + d[1]):7.2f}")
            else:
                cells.append("   -       -       c    -   ")
        if len(pair) == len(wets) and t > float (a.times.split (",")[0]) and len(wets) > 1:
            rows.append([[p[0] - pair[0][0], p[1] - pair[0][1]] for p in pair[1:]])
        if not a.score:
            print(f"t {t:6.2f}  " + "  |  ".join(cells))
    if a.score and rows:
        arr = np.array(rows)
        for k in range(arr.shape[1]):
            d = arr[:, k, :]
            print(f"{a.wets[k + 1]}: D1 mean {d[:, 0].mean():+.2f} rms {np.sqrt(np.mean(d[:, 0] ** 2)):.2f}  D2 mean {d[:, 1].mean():+.2f} rms {np.sqrt(np.mean(d[:, 1] ** 2)):.2f} ms over {len(d)} clicks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
