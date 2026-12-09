#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Spectral peak pitch (octaves above a reference frequency) per frame of a reference and a native render, side by side.

Usage: scripts/serum-pitch-series.py CASE_DIR [--from 0.3] [--to 1.3] [--hop-ms 10] [--start-ms 100] [--base-hz 130.8128] [--fmin 60] [--fmax 1500]
  CASE_DIR holds reference.wav and native.wav (one case directory of a serum-parity.py run). Frames of 4096 samples every --hop-ms between
  --from and --to (seconds after the 100 ms preroll). Prints one line per frame: time, reference octaves, native octaves, difference; and the
  share of frames whose rounded octave differs. Exit 0 / 1.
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


def peak_hz(y: np.ndarray, sr: int, i: int, fmin: float, fmax: float) -> float:
    n, pad = 4096, 4
    sp = np.abs(np.fft.rfft(y[i:i + n] * np.hanning(n), n * pad))
    lo, hi = int(fmin * n * pad / sr), int(fmax * n * pad / sr)
    k = lo + int(np.argmax(sp[lo:hi]))
    a, b, c = np.log(sp[k - 1] + 1e-12), np.log(sp[k] + 1e-12), np.log(sp[k + 1] + 1e-12)
    return (k + 0.5 * (a - c) / (a - 2 * b + c)) * sr / (n * pad)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.3)
    ap.add_argument("--to", dest="t1", type=float, default=1.3)
    ap.add_argument("--hop-ms", type=float, default=10.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--base-hz", type=float, default=130.8128)
    ap.add_argument("--fmin", type=float, default=60.0)
    ap.add_argument("--fmax", type=float, default=1500.0)
    a = ap.parse_args()
    ref, sr = load_wav(a.case_dir / "reference.wav")
    nat, _ = load_wav(a.case_dir / "native.wav")
    hop = int(a.hop_ms * sr / 1000)
    first = int(a.start_ms * sr / 1000) + int(a.t0 * sr)
    count = int((a.t1 - a.t0) * sr) // hop
    differ = 0
    for k in range(count):
        i = first + k * hop
        r = np.log2(peak_hz(ref, sr, i, a.fmin, a.fmax) / a.base_hz)
        n = np.log2(peak_hz(nat, sr, i, a.fmin, a.fmax) / a.base_hz)
        if not (np.isfinite (r) and np.isfinite (n)):
            print(f"{a.t0 + k * a.hop_ms / 1000:7.3f}   (no peak)")
            continue
        differ += int(round(r) != round(n))
        print(f"{a.t0 + k * a.hop_ms / 1000:7.3f} {r:+7.3f} {n:+7.3f} {n - r:+6.3f}")
    print(f"frames with a different rounded octave: {differ} of {count}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
