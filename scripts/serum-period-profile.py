#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""One period of a held note, folded and averaged, of a reference and a native render (aligned by the best circular shift).

Usage: scripts/serum-period-profile.py CASE_DIR --hz F [--from 0.25] [--to 0.55] [--bins 64] [--start-ms 100]
  CASE_DIR holds reference.wav and native.wav (a serum-parity.py case directory). The mono mix between --from and --to (seconds after the
  100 ms preroll) is folded at the period 1/F into --bins bins and averaged; the native profile is rotated by the shift that gives the
  smallest rms difference. Prints the shift (in periods), both rms values, the DC of each and one line per bin: reference, native.
  Exit 0 / 1.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def load_wav(path: Path):
    spec = importlib.util.spec_from_file_location("f0track", HERE / "serum-f0-track.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.load(path)


def fold(y: np.ndarray, sr: int, hz: float, bins: int) -> np.ndarray:
    phase = (np.arange(len(y)) * hz / sr) % 1.0
    idx = (phase * bins).astype(int)
    total = np.bincount(idx, weights=y, minlength=bins)
    count = np.bincount(idx, minlength=bins)
    return total / np.maximum(count, 1)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--hz", type=float, required=True)
    ap.add_argument("--from", dest="t0", type=float, default=0.25)
    ap.add_argument("--to", dest="t1", type=float, default=0.55)
    ap.add_argument("--bins", type=int, default=64)
    ap.add_argument("--start-ms", type=float, default=100.0)
    a = ap.parse_args()
    ref, sr = load_wav(a.case_dir / "reference.wav")
    nat, _ = load_wav(a.case_dir / "native.wav")
    s = int(a.start_ms * sr / 1000)
    lo, hi = s + int(a.t0 * sr), s + int(a.t1 * sr)
    r = fold(ref[lo:hi], sr, a.hz, a.bins)
    n = fold(nat[lo:hi], sr, a.hz, a.bins)
    best = min(range(a.bins), key=lambda k: float(np.sqrt(((np.roll(n, k) - r) ** 2).mean())))
    n = np.roll(n, best)
    print(f"shift {best / a.bins:.3f} period; rms ref {np.sqrt((r ** 2).mean()):.5f} native {np.sqrt((n ** 2).mean()):.5f}; dc ref {r.mean():+.5f} native {n.mean():+.5f}")
    for i in range(a.bins):
        print(f"{i:3d} {r[i]:+.5f} {n[i]:+.5f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
