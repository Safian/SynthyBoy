#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Times of the sudden level rises of WAV files (the restarts of a modulation that falls slowly and jumps back).

Usage: scripts/serum-env-jumps.py FILE.wav... [--start S] [--end S] [--window MS] [--min-db DB]
  The mono mix is cut into windows of --window ms (default 10); a window that is more than --min-db (default 6) louder than the one before is reported with its
  start time in seconds. One line per file: `name: t1 t2 ...`. Exit 0; 1 on an unreadable file.
"""
import argparse
import sys

import numpy as np
import soundfile as sf


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--end", type=float, default=1e9)
    ap.add_argument("--window", type=float, default=10.0)
    ap.add_argument("--min-db", type=float, default=6.0)
    a = ap.parse_args()
    for path in a.files:
        try:
            x, sr = sf.read(path)
        except Exception as e:  # noqa: BLE001
            print(f"{path}: {e}", file=sys.stderr)
            return 1
        x = x.mean(axis=1) if x.ndim > 1 else x
        n = max(1, int(sr * a.window / 1000.0))
        i0, i1 = int(a.start * sr), min(len(x), int(a.end * sr))
        rows = (i1 - i0) // n
        db = 10 * np.log10(np.maximum(np.mean(x[i0:i0 + rows * n].reshape(rows, n) ** 2, axis=1), 1e-20))
        hits = [f"{a.start + k * n / sr:.3f}" for k in range(1, rows) if db[k] - db[k - 1] > a.min_db]
        print(f"{path.split('/')[-2]}/{path.split('/')[-1]}: {' '.join(hits)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
