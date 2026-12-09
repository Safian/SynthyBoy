#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Frequencies where a harmonic gain table (`f Hz  gain dB  phase deg`, scripts/serum-filter-response.py) crosses given levels, source against native.

Usage: scripts/serum-gain-crossing.py DIR NAME... [--levels -3,-6,-12,-24] [--passband-hz 150]
  DIR holds g_NAME_reference.txt and g_NAME_native.txt. The levels are relative to the gain of the lowest harmonic at or above --passband-hz of the same table
  (log-frequency interpolation on the first falling crossing). One line per NAME: for each level the reference and native frequency and their ratio in semitones. Exit 0 / 1.
"""
import argparse
import math
import sys
from pathlib import Path

import numpy as np


def load(path: Path):
    rows = [tuple(float(x) for x in line.split()[:2]) for line in path.read_text().splitlines() if line.strip()]
    rows.sort()
    f = np.array([r[0] for r in rows])
    g = np.array([r[1] for r in rows])
    return f, g


def crossing(f, g, level, pass_hz):
    i0 = int(np.searchsorted(f, pass_hz))
    base = g[min(i0, len(g) - 1)]
    for i in range(i0, len(f) - 1):
        if g[i] >= base + level > g[i + 1]:
            t = (base + level - g[i]) / (g[i + 1] - g[i])
            return math.exp(math.log(f[i]) + t * (math.log(f[i + 1]) - math.log(f[i])))
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dir", type=Path)
    ap.add_argument("names", nargs="+")
    ap.add_argument("--levels", default="-3,-6,-12,-24")
    ap.add_argument("--passband-hz", type=float, default=150.0)
    a = ap.parse_args()
    levels = [float(x) for x in a.levels.split(",")]
    for n in a.names:
        try:
            fr, gr = load(a.dir / f"g_{n}_reference.txt")
            fn, gn = load(a.dir / f"g_{n}_native.txt")
        except OSError as e:
            print(e, file=sys.stderr)
            return 1
        parts = []
        for lv in levels:
            cr, cn = crossing(fr, gr, lv, a.passband_hz), crossing(fn, gn, lv, a.passband_hz)
            if cr is None or cn is None:
                parts.append(f"{lv:+.0f}dB: -")
            else:
                parts.append(f"{lv:+.0f}dB: {cr:7.0f} {cn:7.0f} {12 * math.log2(cn / cr):+5.2f}st")
        print(n, " | ".join(parts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
