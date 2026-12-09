#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Tests whether consecutive start draws (Q0.16 turns, +-TOL extraction error) are the output of a small linear congruential generator.

Usage: scripts/serum-prng-identify.py V1 V2 V3 ... [--tol N] [--min-run N] [--selftest]
  For every candidate generator (32-bit and 31-bit LCGs with well known constants, every 16-bit output window) the states whose window is within TOL of V1
  are enumerated (the other bits of the state are unknown), the generator is stepped and the output compared with the next values; a state that reproduces
  the first --min-run values (default 6) is printed. --selftest replaces the values by 12 outputs of a known generator and expects a match.
  Exit 0 when something matches; 1 otherwise.
"""
import argparse
import sys

import numpy as np

LCG = {
    "numrec": (1664525, 1013904223),
    "msvc": (214013, 2531011),
    "ansic": (1103515245, 12345),
    "borland": (22695477, 1),
    "glibc-old": (69069, 1),
    "lehmer": (134775813, 1),
    "turbo": (0x08088405, 1),
    "cc65": (16843009, 826366247),
    "park": (16807, 0),
    "minstd2": (48271, 0),
    "randu": (65539, 0),
    "knuth32": (1812433253, 0),
    "pcg-mul32": (747796405, 2891336453),
}


def dist(out, v):
    d = (out.astype(np.int64) - int(v)) % 65536
    return np.minimum(d, 65536 - d)


def search(values, tol, min_run):
    hits = []
    for name, (mul, inc) in LCG.items():
        for mod_bits in (32, 31):
            mask = np.uint64((1 << mod_bits) - 1)
            for shift in range(0, mod_bits - 15):
                lo = np.arange(1 << shift, dtype=np.uint64)
                hi = np.arange(1 << (mod_bits - 16 - shift), dtype=np.uint64)
                wins = np.array([(values[0] + o) & 0xFFFF for o in range(-tol, tol + 1)], dtype=np.uint64)
                states = ((hi[:, None, None] << np.uint64(16 + shift)) | (wins[None, :, None] << np.uint64(shift)) | lo[None, None, :]).ravel() & mask
                cur = states
                for i in range(min_run):
                    out = (cur >> np.uint64(shift)) & np.uint64(0xFFFF)
                    ok = dist(out, values[i]) <= tol
                    cur, states = cur[ok], states[ok]
                    if len(cur) == 0:
                        break
                    cur = (cur * np.uint64(mul) + np.uint64(inc)) & mask
                for s in states[:3]:
                    hits.append((name, mod_bits, shift, int(s)))
    return hits


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("values", nargs="*", type=int)
    ap.add_argument("--tol", type=int, default=2)
    ap.add_argument("--min-run", type=int, default=6)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        s, a.values = 12345, []
        for _ in range(12):
            s = (s * 1664525 + 1013904223) & 0xFFFFFFFF
            a.values.append(s >> 16)
    hits = search(a.values, a.tol, a.min_run)
    for name, bits, shift, s in hits:
        print(f"{name} mod 2^{bits} window bits {shift}..{shift + 15}: first state {s}")
    return 0 if hits else 1


if __name__ == "__main__":
    sys.exit(main())
