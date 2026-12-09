#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Side and mid level per band, reference against native.

Usage: scripts/serum-sidemid-bands.py CASE_DIR [--from SEC] [--to SEC] [--start-ms 100] [--edges 100,200,400,800,1600,3200,6400,12800,20000]
  CASE_DIR holds reference.wav and native.wav (stereo). Between --from and --to (seconds after the start; the render carries --start-ms of preroll) both are
  transformed (Hann window); per band between the edges (Hz) the mid (L + R) / 2 and side (L - R) / 2 energy is summed. Prints per band the side / mid ratio (dB)
  of the reference and of the native render, their difference, and the mid level difference. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np

def load_wav(path: Path):
    from scipy.io import wavfile
    sr, y = wavfile.read(str(path))
    if y.dtype.kind == "i":
        y = y.astype(np.float64) / np.iinfo(y.dtype).max
    return y.astype(np.float64), sr


def bands(path: Path, i0: int, i1: int, edges):
    y, sr = load_wav(path)
    if y.ndim < 2 or y.shape[1] < 2:
        raise SystemExit(f"{path} is not stereo")
    w = np.hanning(i1 - i0)
    left = np.fft.rfft(y[i0:i1, 0] * w)
    right = np.fft.rfft(y[i0:i1, 1] * w)
    mid, side = 0.5 * (left + right), 0.5 * (left - right)
    f = np.fft.rfftfreq(i1 - i0, 1.0 / sr)
    out = []
    for lo, hi in zip(edges[:-1], edges[1:]):
        m = (f >= lo) & (f < hi)
        out.append((float(np.sum(np.abs(mid[m]) ** 2)), float(np.sum(np.abs(side[m]) ** 2))))
    return out, sr


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.3)
    ap.add_argument("--to", dest="t1", type=float, default=1.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--edges", default="100,200,400,800,1600,3200,6400,12800,20000")
    a = ap.parse_args()
    edges = [float(v) for v in a.edges.split(",")]
    sr = 48000
    i0 = int((a.start_ms * 0.001 + a.t0) * sr)
    i1 = int((a.start_ms * 0.001 + a.t1) * sr)
    br, _ = bands(a.case_dir / "reference.wav", i0, i1, edges)
    bn, _ = bands(a.case_dir / "native.wav", i0, i1, edges)
    for (lo, hi), (mr, sr_), (mn, sn) in zip(zip(edges[:-1], edges[1:]), br, bn):
        db = lambda x: 10 * np.log10(x + 1e-30)
        print(f"{lo:7.0f} .. {hi:7.0f} Hz  side/mid ref {db(sr_) - db(mr):+7.2f}  nat {db(sn) - db(mn):+7.2f}  diff {db(sn) - db(mn) - db(sr_) + db(mr):+6.2f} dB   mid diff {db(mn) - db(mr):+6.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
