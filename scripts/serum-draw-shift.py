#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Position of one note's unison start draws inside the shared stream of another capture: the shift in stream values.

Usage: scripts/serum-draw-shift.py REF.json OTHER.json --unison U [--note N] [--ref-note N] [--tol T] [--min-hits H]
  The two files are `--json` outputs of scripts/serum-lane-draws.py (one row per note, cells like `L-7`). The lanes of one note are consecutive values of the shared
  PRNG stream in rank order (rank 0 = lowest detune lane, the centre lane after the pairs below it, then the lanes above); this prints, for every shift D, how many
  lanes of OTHER (rank r) equal the lane of REF at rank r + D within T turns (default 400, the extraction error): OTHER starts D values after REF when D > 0.
  Prints the shifts with at least --min-hits (default 3) matching lanes. Exit 0; 1 when none.
"""
import argparse
import json
import sys


def rank_of(m, unison):
    pairs = unison // 2
    odd = unison & 1
    if m == 0:
        return pairs
    return pairs + m if m < 0 else pairs + odd + m - 1


def ranks(row, unison):
    out = {}
    for name, v in row["cells"].items():
        m = int(name[1:])
        out.setdefault(rank_of(m, unison), []).append(v)
    return out


def near(x, y, tol):
    d = abs(x - y) % 65536
    return min(d, 65536 - d) <= tol


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref")
    ap.add_argument("other")
    ap.add_argument("--unison", type=int, required=True)
    ap.add_argument("--note", type=int, default=0)
    ap.add_argument("--ref-note", type=int, default=None)
    ap.add_argument("--tol", type=int, default=400)
    ap.add_argument("--min-hits", type=int, default=3)
    a = ap.parse_args()
    ref = ranks(json.load(open(a.ref))[a.note if a.ref_note is None else a.ref_note], a.unison)
    oth = ranks(json.load(open(a.other))[a.note], a.unison)
    found = False
    for d in range(-a.unison - 16, a.unison + 17):
        hits = [r for r, vs in oth.items() if any(near(v, w, a.tol) for v in vs for w in ref.get(r + d, []))]
        if len(hits) >= a.min_hits:
            found = True
            print(f"shift {d:+d}: {len(hits)} lanes {sorted(hits)}")
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main())
