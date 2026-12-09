#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Looks for a run of start draws inside the output of standard generators over a range of seeds.

Usage: scripts/serum-prng-scan.py V1 V2 V3 V4 ... [--tol N] [--seeds N] [--outputs N] [--kind mt|glibc|all]
  The values are consecutive 16-bit draws (Q0.16 turns). For every seed 0 .. SEEDS-1 the first OUTPUTS outputs of the Mersenne Twister (32-bit, mapped by the
  top 16 bits; numpy's RandomState seeding is the reference init_genrand) and of the glibc random() generator (31-bit, top 16 of 31 bits) are searched for the run
  within +-TOL (default 2). Prints seed, kind and offset of a match. Exit 0 when found; 1 otherwise.
"""
import argparse
import sys

import numpy as np


def glibc_outputs(seed, n):
    r = [0] * (34 + n + 344)
    seed = seed or 1
    r[0] = seed
    for i in range(1, 31):
        hi, lo = divmod(r[i - 1], 127773)
        w = 16807 * lo - 2836 * hi
        r[i] = w + 2147483647 if w < 0 else w
    for i in range(31, 34):
        r[i] = r[i - 31]
    for i in range(34, 344):
        r[i] = (r[i - 31] + r[i - 3]) & 0xFFFFFFFF
    out = []
    for i in range(344, 344 + n):
        r[i] = (r[i - 31] + r[i - 3]) & 0xFFFFFFFF
        out.append(r[i] >> 1)
    return np.array(out, dtype=np.uint64)


def find(seq, vals, tol):
    n = len(vals)
    ok = np.ones(len(seq) - n + 1, dtype=bool)
    for i, v in enumerate(vals):
        d = np.abs(seq[i:len(seq) - n + 1 + i].astype(np.int64) - v)
        d = np.minimum(d, 65536 - d)
        ok &= d <= tol
    return np.nonzero(ok)[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("values", nargs="+", type=int)
    ap.add_argument("--tol", type=int, default=2)
    ap.add_argument("--seeds", type=int, default=5000)
    ap.add_argument("--outputs", type=int, default=4000)
    ap.add_argument("--kind", default="all", choices=["mt", "glibc", "all"])
    a = ap.parse_args()
    found = False
    for seed in range(a.seeds):
        if a.kind in ("mt", "all"):
            out = np.random.RandomState(seed).randint(0, 2 ** 32, size=a.outputs, dtype=np.uint64) >> np.uint64(16)
            for off in find(out, a.values, a.tol):
                print(f"mt19937 seed {seed} offset {off}")
                found = True
        if a.kind in ("glibc", "all"):
            out = glibc_outputs(seed, a.outputs) >> np.uint64(15)
            for off in find(out, a.values, a.tol):
                print(f"glibc seed {seed} offset {off}")
                found = True
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main())
