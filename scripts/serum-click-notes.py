#!/usr/bin/env python3
# SynthyBoy - the note list of a regular click train for scripts/serum-fx-probe.py capture --notes.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-click-notes.py FIRST PERIOD COUNT [--note 60] [--velocity 100] [--hold 0.002]

Prints `note:velocity:start:hold,...` for COUNT clicks, the first at FIRST seconds, then every PERIOD seconds (default hold 2 ms: a click on the probe oscillator). Exit 0 / 1."""
import argparse
import sys


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("first", type=float)
    ap.add_argument("period", type=float)
    ap.add_argument("count", type=int)
    ap.add_argument("--note", type=int, default=60)
    ap.add_argument("--velocity", type=int, default=100)
    ap.add_argument("--hold", type=float, default=0.002)
    a = ap.parse_args()
    if a.count < 1 or a.period <= 0:
        print("count must be at least 1 and the period positive", file=sys.stderr)
        return 1
    print(",".join(f"{a.note}:{a.velocity}:{a.first + i * a.period:.4f}:{a.hold}" for i in range(a.count)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
