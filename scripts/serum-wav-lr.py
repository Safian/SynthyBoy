#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Per channel rms of captures over a time window, in dB relative to the first file's mean of both channels.

Usage: scripts/serum-wav-lr.py FILE.wav [FILE.wav ...] [--from 0.5] [--to 1.0]
  Prints per file the left and right rms (linear) over the window, the left and right gain relative to the mean of both channels of the FIRST file (so a centred reference
  capture reads 1 / 1 and a panned one shows the pan law), and the side / mid rms ratio. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.5)
    ap.add_argument("--to", dest="t1", type=float, default=1.0)
    a = ap.parse_args()
    ref = None
    for path in a.files:
        rate, data = wavfile.read(path)
        data = data.astype(np.float64)
        if np.abs(data).max() > 4.0:
            data /= 32768.0
        seg = data[int(a.t0 * rate):int(a.t1 * rate)]
        if seg.ndim != 2 or seg.shape[1] < 2:
            print(f"{path}: not stereo", file=sys.stderr)
            return 1
        left, right = np.sqrt((seg[:, 0] ** 2).mean()), np.sqrt((seg[:, 1] ** 2).mean())
        mid, side = (seg[:, 0] + seg[:, 1]) / 2, (seg[:, 0] - seg[:, 1]) / 2
        if ref is None:
            ref = (left + right) / 2
        print(f"{path.parent.name:12s} L {left:.4f}  R {right:.4f}  L/ref {left / ref:.4f}  R/ref {right / ref:.4f}  side/mid {np.sqrt((side ** 2).mean()) / max(np.sqrt((mid ** 2).mean()), 1e-12):.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
