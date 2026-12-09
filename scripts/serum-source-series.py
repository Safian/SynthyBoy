#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Value of a modulation source over time, read from the played pitch of an oscillator in Ratio mode that the source drives (the reference capture of a case directory).

Usage: scripts/serum-source-series.py CASE_DIR [--ratio 3] [--span 0.65] [--f0 784.88] [--from 0.2] [--to 5] [--hop-ms 40] [--fmin 150] [--fmax 1500] [--column 1]
  CASE_DIR holds reference.wav (or native.wav with --column 2). The oscillator plays the ratio RATIO plus SPAN x source (65 ratio units x the slot amount), so the source is
  (RATIO x f / F0 - RATIO) / SPAN with f the spectral peak of each frame and F0 the unmodulated frequency. Prints `time source` per frame (time after the note on). Exit 0.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--ratio", type=float, default=3.0)
    ap.add_argument("--span", type=float, default=0.65)
    ap.add_argument("--f0", type=float, default=784.88)
    ap.add_argument("--from", dest="t0", type=float, default=0.2)
    ap.add_argument("--to", dest="t1", type=float, default=5.0)
    ap.add_argument("--hop-ms", type=float, default=40.0)
    ap.add_argument("--fmin", type=float, default=150.0)
    ap.add_argument("--fmax", type=float, default=1500.0)
    ap.add_argument("--column", type=int, default=1)
    a = ap.parse_args()
    spec = importlib.util.spec_from_file_location("ps", HERE / "serum-pitch-series.py")
    ps = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ps)
    name = "reference.wav" if a.column == 1 else "native.wav"
    y, sr = ps.load_wav(a.case_dir / name)
    hop = int(a.hop_ms * sr / 1000)
    first = int(0.1 * sr) + int(a.t0 * sr)
    for k in range(int((a.t1 - a.t0) * sr) // hop):
        f = ps.peak_hz(y, sr, first + k * hop, a.fmin, a.fmax)
        print(f"{a.t0 + k * a.hop_ms / 1000:7.3f} {a.ratio * (f / a.f0 - 1.0) / a.span:9.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
