#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Notches (local minima) of the gain responses written by a sine-sweep filter probe.

Usage: scripts/serum-response-notches.py CSV [--depth -4] [--case ID]
  CSV rows are `case,key,hz,ref_db,native_db`. For every case the local minima of the reference and of the native column below --depth dB are listed
  (key, Hz, dB) together with the first and last key whose gain is within 3 dB of the maximum, and the gain at the last key. Exit 0."""
import argparse
import csv
from collections import defaultdict


def minima(rows, col, depth):
    out = []
    for i in range(1, len(rows) - 1):
        v = rows[i][col]
        if v < depth and v <= rows[i - 1][col] and v <= rows[i + 1][col]:
            out.append(f"{rows[i][1]:.0f}Hz:{v:.1f}")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("csv")
    ap.add_argument("--depth", type=float, default=-4.0)
    ap.add_argument("--case")
    a = ap.parse_args()
    cases = defaultdict(list)
    with open(a.csv) as fh:
        for r in csv.reader(fh):
            if len(r) == 5 and (a.case is None or r[0] == a.case):
                cases[r[0]].append((int(r[1]), float(r[2]), float(r[3]), float(r[4])))
    for cid, rows in cases.items():
        rows.sort()
        r = [(k, hz, ref, nat) for k, hz, ref, nat in rows]
        print(f"{cid}")
        print("  ref    " + " ".join(minima([(k, hz, ref, nat) for k, hz, ref, nat in r], 2, a.depth)) + f"  | at {r[-1][1]:.0f}Hz {r[-1][2]:.1f}")
        print("  native " + " ".join(minima(r, 3, a.depth)) + f"  | at {r[-1][1]:.0f}Hz {r[-1][3]:.1f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
