#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Find a measured sequence of values (0 .. 1) inside a stream of integers n (value = n / DIV) of a C++ header array.

Usage: scripts/serum-sequence-in-stream.py HEADER ARRAY_NAME VALUES [--div 1024] [--tol 0.012] [--strides 1,2,3,4,5,6,7,8] [--min-run 4]
  HEADER is a C++ header, ARRAY_NAME the identifier of one `name[...] = { ... }` array in it, VALUES a comma separated list of measured values (0 .. 1). For every stride the
  stream is searched for runs of at least --min-run consecutive matches (stream[i + k * stride] within --tol of VALUES[k]) from the start of VALUES; prints start, stride, run length.
  Exit 0 (also without a match).
"""
import argparse
import re
import sys
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("header")
    ap.add_argument("array")
    ap.add_argument("values")
    ap.add_argument("--div", type=float, default=1024.0)
    ap.add_argument("--tol", type=float, default=0.012)
    ap.add_argument("--strides", default="1,2,3,4,5,6,7,8")
    ap.add_argument("--min-run", type=int, default=4)
    a = ap.parse_args()
    text = Path(a.header).read_text()
    m = re.search(re.escape(a.array) + r"\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}", text)
    if not m:
        print("array not found", file=sys.stderr)
        return 1
    s = [int(x) / a.div for x in re.findall(r"-?\d+", m.group(1))]
    v = [float(x) for x in a.values.split(",")]
    for stride in [int(x) for x in a.strides.split(",")]:
        for i in range(len(s)):
            run = 0
            while run < len(v) and i + run * stride < len(s) and abs(s[i + run * stride] - v[run]) <= a.tol:
                run += 1
            if run >= a.min_run:
                print(f"start {i} stride {stride} run {run}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
