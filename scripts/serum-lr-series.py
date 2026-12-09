#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Left and right rms (dB per window) of a reference and a native render, and their difference.

Usage: scripts/serum-lr-series.py CASE_DIR [--from 0.0] [--to 4.0] [--window-ms 100] [--start-ms 100] [--table]
  CASE_DIR holds reference.wav and native.wav (one case directory of a serum-parity.py run); both are cut at --start-ms (the parity renders carry a
  100 ms preroll). Prints the mean of (native - reference) for the left channel, the right channel and the window rms of the pan (L - R in dB), over
  the windows where the reference is above -70 dB; --table prints every window: time, ref L / R, native L / R, native - ref L / R. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def load(path, start_ms):
    rate, raw = wavfile.read(path)
    x = raw.astype(np.float64)
    if np.issubdtype(raw.dtype, np.integer):
        x /= np.iinfo(raw.dtype).max
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    return rate, x[int(rate * start_ms / 1000):]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.0)
    ap.add_argument("--to", dest="t1", type=float, default=4.0)
    ap.add_argument("--window-ms", type=float, default=100.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--table", action="store_true")
    a = ap.parse_args()
    try:
        rate, ref = load(a.case_dir / "reference.wav", a.start_ms)
        _, nat = load(a.case_dir / "native.wav", a.start_ms)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    w = int(rate * a.window_ms / 1000)
    rows = []
    t = a.t0
    while t + a.window_ms / 1000 <= a.t1:
        i = int(t * rate)
        seg_r, seg_n = ref[i:i + w], nat[i:i + w]
        if len(seg_r) < w or len(seg_n) < w:
            break
        db = lambda s: 20 * np.log10(np.sqrt(np.mean(s ** 2)) + 1e-12)  # noqa: E731
        rows.append((t, db(seg_r[:, 0]), db(seg_r[:, 1]), db(seg_n[:, 0]), db(seg_n[:, 1])))
        t += a.window_ms / 1000
    rows = [r for r in rows if max(r[1], r[2]) > -70]
    if not rows:
        print("no window above -70 dB", file=sys.stderr)
        return 1
    d = np.array(rows)
    if a.table:
        for r in rows:
            print(f"{r[0]:6.2f}  ref {r[1]:7.2f} {r[2]:7.2f}  nat {r[3]:7.2f} {r[4]:7.2f}  d {r[3] - r[1]:+6.2f} {r[4] - r[2]:+6.2f}")
    dl, dr = d[:, 3] - d[:, 1], d[:, 4] - d[:, 2]
    pan = (d[:, 3] - d[:, 4]) - (d[:, 1] - d[:, 2])
    print(f"windows {len(rows)}  mean(nat-ref) L {dl.mean():+.2f} R {dr.mean():+.2f}  pan(L-R) rms diff {np.sqrt(np.mean(pan ** 2)):.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
