#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Per note, how far the native start phase is from the reference one (the RandomPhase draw error).

Usage: scripts/serum-phase-compare.py REFERENCE.wav NATIVE.wav NOTES [--octave N] [--shift S] [--skip N]
  NOTES is the note list (key:velocity:start:length,...); --shift adds seconds to every start (3 for the takes with a lead-in, whose capture still holds the
  lead-in), --skip leaves out the first N notes of the list (the lead-in notes). The fundamental of every note is demodulated over start + 0.04 s to
  start + min (0.30, length - 0.05) in both channels. Prints per note `key  dL turns  dR turns  level ratio L  R` (turns of native minus reference, Q0.16 / 65536
  folded to -0.5 .. 0.5). Exit 0.
"""
import argparse
import sys

import numpy as np
import soundfile as sf


def demod(x, sr, f0, a, b):
    a, b = int(a * sr), int(b * sr)
    t = np.arange(b - a) / sr
    e = np.exp(-2j * np.pi * f0 * t)
    return np.mean(x[a:b, 0] * e), np.mean(x[a:b, 1] * e)


def fold(v):
    return (v + 0.5) % 1.0 - 0.5


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("reference")
    ap.add_argument("native")
    ap.add_argument("notes")
    ap.add_argument("--octave", type=int, default=0)
    ap.add_argument("--shift", type=float, default=0.0)
    ap.add_argument("--skip", type=int, default=0)
    a = ap.parse_args()
    xr, sr = sf.read(a.reference)
    xn, _ = sf.read(a.native)
    for item in a.notes.split(",")[a.skip:]:
        key, _, ts, ln = item.split(":")
        key, ts, ln = int(key), float(ts) + a.shift, float(ln)
        f0 = 440.0 * 2.0 ** ((key - 69.0 + 12.0 * a.octave) / 12.0)
        lo, hi = ts + 0.04, ts + min(0.30, ln - 0.05)
        rl, rr = demod(xr, sr, f0, lo, hi)
        nl, nr = demod(xn, sr, f0, lo, hi)
        dl = fold(np.angle(nl / rl) / (2 * np.pi))
        dr = fold(np.angle(nr / rr) / (2 * np.pi))
        print(f"{key:3d}  {dl:+.3f}  {dr:+.3f}   {abs(nl) / abs(rl):.2f}  {abs(nr) / abs(rr):.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
