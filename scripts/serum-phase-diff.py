#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Phase difference of two harmonic gain tables (reference against native) and the pure delay that explains it.

Usage: scripts/serum-phase-diff.py REFERENCE.txt NATIVE.txt [--rate 48000] [--lo HZ] [--hi HZ] [--floor DB] [--print]
  Tables are the `f Hz  gain dB  phase deg` files of scripts/serum-filter-response.py. Rows whose reference gain is below --floor (default -30 dB)
  or outside --lo / --hi are skipped. The delay (native later than the reference is positive, in samples at --rate) is the least squares fit of the
  wrapped phase difference native - reference = -360 f delay / rate, searched on a grid of -6 .. +6 samples; prints delay, rms residual in degrees
  and the mean gain difference. --print lists the per row difference. Exit 0 / 1.
"""
import argparse
import sys

import numpy as np


def load(path):
    rows = [list(map(float, l.split()[:3])) for l in open(path) if l.strip()]
    return np.array(rows)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("reference")
    ap.add_argument("native")
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--lo", type=float, default=0.0)
    ap.add_argument("--hi", type=float, default=1e9)
    ap.add_argument("--floor", type=float, default=-30.0)
    ap.add_argument("--print", dest="pr", action="store_true")
    a = ap.parse_args()
    r, n = load(a.reference), load(a.native)
    m = min(len(r), len(n))
    r, n = r[:m], n[:m]
    keep = (r[:, 1] > a.floor) & (r[:, 0] >= a.lo) & (r[:, 0] <= a.hi) & (np.abs(r[:, 0] - n[:, 0]) < 1.0)
    if keep.sum() < 3:
        print("too few rows", file=sys.stderr)
        return 1
    f = r[keep, 0]
    d = np.deg2rad(n[keep, 2] - r[keep, 2])
    best = None
    for dl in np.linspace(-6.0, 6.0, 2401):
        res = np.angle(np.exp(1j * (d + 2 * np.pi * f * dl / a.rate)))
        e = float(np.sqrt(np.mean(res ** 2)))
        if best is None or e < best[0]:
            best = (e, dl)
    print(f"delay {best[1]:+.3f} samples  rms {np.degrees(best[0]):.2f} deg  gain {float(np.mean(n[keep, 1] - r[keep, 1])):+.3f} dB  rows {int(keep.sum())}")
    if a.pr:
        for fi, di, gi in zip(f, np.degrees(np.angle(np.exp(1j * d))), n[keep, 1] - r[keep, 1]):
            print(f"{fi:9.1f} {di:+8.2f} {gi:+6.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
