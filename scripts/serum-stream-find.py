#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Look for the measured start draws (Q0.16 turns of classic_unison_opening.h) inside a measured stream of integer values.

Usage: scripts/serum-stream-find.py HEADER STREAM.txt --shift 6 [--tol 1] [--min-run 3] [--stride 1,2,3,4] [--complement]
  STREAM.txt holds one integer per line (the values of a sample and hold LFO as n = value * 1024). Every braced row of HEADER (serum-draw-generator.py extract) is
  reduced to a smaller integer by the right shift --shift; the rows are searched in the stream with a step of each --stride, every value within --tol, runs of at
  least --min-run values (--complement also tries 1 - x). Prints the matches and the number that chance gives. Exit 0.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("header", type=Path)
    ap.add_argument("stream", type=Path)
    ap.add_argument("--shift", type=int, default=6)
    ap.add_argument("--tol", type=int, default=1)
    ap.add_argument("--min-run", type=int, default=3)
    ap.add_argument("--stride", default="1,2,3,4")
    ap.add_argument("--complement", action="store_true")
    a = ap.parse_args()
    spec = importlib.util.spec_from_file_location("drawgen", HERE / "serum-draw-generator.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    seqs = mod.extract(str(a.header), [])
    s = np.loadtxt(a.stream).astype(int)
    size = 1 << (16 - a.shift)
    total = 0
    for name, vals in seqs.items():
        v = [x >> a.shift for x in vals]
        variants = [("", v)] + ([("~", [(size - 1 - x) for x in v])] if a.complement else [])
        for tag, w in variants:
            for stride in [int(x) for x in a.stride.split(",")]:
                for start in range(0, len(s) - stride * (len(w) - 1)):
                    run = 0
                    for k in range(len(w)):
                        if abs(int(s[start + k * stride]) - w[k]) <= a.tol:
                            run += 1
                        else:
                            break
                    if run >= a.min_run:
                        total += 1
                        print(f"{tag}{name} first {run} values at stream index {start} stride {stride}")
    n_cmp = sum(max(0, len(s) - 3 * (len(v) - 1)) * 4 for v in seqs.values())
    chance = n_cmp * ((2 * a.tol + 1) / size) ** a.min_run
    print(f"{total} matches; chance about {chance:.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
