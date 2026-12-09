#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Source against ours per level: the harmonics of the two CSV files of scripts/serum-dist-sine.sh.

Usage: scripts/serum-sine-compare.py REF.csv OURS.csv [--harmonics 1,3,5] [--all]
  Per level (the mean over the windows of the file) prints the peak A and, per harmonic, source / ours in dB re the source fundamental of the same level and the difference ours - source
  (only harmonics above -70 dB of the fundamental count). The last line is the largest and the mean absolute difference of the fundamental level (dB) and of the harmonics. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np


def load(path):
    d = np.genfromtxt(path, delimiter=",", names=True)
    out = {}
    for A, k, re in zip(d["A"], d["k"].astype(int), d["re"]):
        out.setdefault(round(float(A), 4), {}).setdefault(int(k), []).append(re)
    return {A: {k: float(np.mean(v)) for k, v in ks.items()} for A, ks in out.items()}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--harmonics", default="3,5")
    ap.add_argument("--all", action="store_true", help="print every level (default: about eight)")
    a = ap.parse_args()
    try:
        r, o = load(a.ref), load(a.ours)
    except Exception as e:  # noqa: BLE001
        print(f"cannot read: {e}", file=sys.stderr)
        return 1
    ks = [int(v) for v in a.harmonics.split(",")]
    levels = sorted(set(r) & set(o))
    step = 1 if a.all else max(1, len(levels) // 8)
    fund, harm = [], []
    for i, A in enumerate(levels):
        f1 = 20 * np.log10(max(abs(o[A][1]), 1e-9) / max(abs(r[A][1]), 1e-9))
        fund.append(abs(f1))
        cells = []
        for k in ks:
            rr, oo = r[A].get(k, 0.0), o[A].get(k, 0.0)
            if abs(rr) / max(abs(r[A][1]), 1e-9) > 10 ** (-70 / 20) or abs(oo) / max(abs(o[A][1]), 1e-9) > 10 ** (-70 / 20):
                d = 20 * np.log10(max(abs(oo), 1e-9) / max(abs(rr), 1e-9))
                harm.append(abs(d))
                cells.append(f"k{k} {20 * np.log10(max(abs(rr) / abs(r[A][1]), 1e-9)):+.1f}/{20 * np.log10(max(abs(oo) / abs(o[A][1]), 1e-9)):+.1f} ({d:+.1f})")
        if i % step == 0 or i == len(levels) - 1:
            print(f"A={A:.4f} fund {f1:+.2f} dB " + " ".join(cells))
    print(f"fundamental |dB| max {max(fund):.2f} mean {np.mean(fund):.2f}; harmonics |dB| max {max(harm) if harm else 0:.2f} mean {np.mean(harm) if harm else 0:.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
