#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Peak, rms and mean of chosen frames of a wavetable file (the `clm ` frame size read from the file, default 2048).

Usage: scripts/serum-table-stats.py TABLE.wav [--frames 0,5,6,100] [--every N] [--global]
  With --global: one line (frames, peak of the whole table, median and smallest frame peak). One line per frame: index, peak, rms, mean, rms / peak. Without --frames every --every-th frame (default: 16 lines at most). Exit 0 / 1 (unreadable file).
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def frame_size(path: Path) -> int:
    raw = path.read_bytes()
    m = re.search(rb"clm .{4}<!>(\d+) ", raw)
    return int(m.group(1)) if m else 2048


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("table", type=Path)
    ap.add_argument("--frames", default="")
    ap.add_argument("--every", type=int, default=0)
    ap.add_argument("--global", dest="whole", action="store_true", help="one line: frame count, the peak of the whole table, the median and the smallest frame peak")
    a = ap.parse_args()
    try:
        _, d = wavfile.read(a.table)
    except Exception as e:  # noqa: BLE001
        print(f"serum-table-stats: {e}", file=sys.stderr)
        return 1
    d = d.astype(np.float64)
    if d.ndim > 1:
        d = d[:, 0]
    if np.abs(d).max() > 4:
        d /= 32768.0
    n = frame_size(a.table)
    count = len(d) // n
    if a.whole:
        pk = np.abs(d[:count * n]).reshape(count, n).max(axis=1)
        print(f"{a.table.name}: frames {count} peak {pk.max():.4f} median-frame-peak {np.median(pk):.4f} min-frame-peak {pk.min():.4f}")
        return 0
    idx = [int(v) for v in a.frames.split(",")] if a.frames else list(range(0, count, a.every or max(1, count // 16)))
    for i in idx:
        f = d[i * n:(i + 1) * n]
        pk, rms = float(np.abs(f).max()), float(np.sqrt(np.mean(f * f)))
        print(f"frame {i:4d}  peak {pk:.4f}  rms {rms:.4f}  mean {f.mean():+.4f}  rms/peak {rms / pk if pk else 0:.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
