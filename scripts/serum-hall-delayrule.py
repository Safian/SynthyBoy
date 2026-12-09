#!/usr/bin/env python3
# SynthyBoy - measured Hall tap delay minus nominal, per Size and tap.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-hall-delayrule.py STATIC.txt [STATIC2.txt ...] [--sr 48000]

Reads the output of the static Hall tap measurement (lines "SIZE TAP DELAY SPREAD", see
serum-hall-modtrack.py --static) and prints, per Size and tap, the measured delay minus the
nominal delay (kHallApL / kHallApR times sr times 2^(5 Size/100)), in samples.
"""
import argparse, sys

L = [0.013620, 0.017160, 0.021621]
R = [0.012134, 0.015288, 0.019262]

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--sr", type=float, default=48000.0)
    a = ap.parse_args()
    rows = {}
    fr = {}
    for fn in a.files:
        for ln in open(fn):
            p = ln.split()
            if len(p) < 3 or p[1][0] not in "LR":
                continue
            s = float(p[0]); k = int(p[1][1]) - 1
            nom = (L if p[1][0] == "L" else R)[k] * a.sr * 2 ** (5 * s / 100.0)
            rows.setdefault(s, {})[p[1]] = float(p[2]) - nom
            fr.setdefault(s, {})[p[1]] = nom % 1.0
    for s in sorted(rows):
        r = rows[s]
        print(f"{s:6.1f} " + " ".join(f"{t}{r[t]:+8.2f}" for t in ("L1", "L2", "L3", "R1", "R2", "R3") if t in r) + "   frac " + " ".join(f"{fr[s][t]:.2f}" for t in ("L1", "L2", "L3", "R1", "R2", "R3") if t in r))
    return 0

if __name__ == "__main__":
    sys.exit(main())
