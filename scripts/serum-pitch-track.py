#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Pitch track of single-cycle-per-period captures (saw, sine) by rising zero crossings, reference against native.

Usage: scripts/serum-pitch-track.py CASE_DIR [--start-ms 100] [--from 0] [--to 1.0] [--step 0.02] [--times t1,t2,..] [--base-hz HZ] [--octaves-per-unit 1]
  CASE_DIR holds reference.wav and native.wav (one case directory of a serum-parity.py run). Prints, every --step seconds of the note
  (time 0 = --start-ms of the capture), the pitch of both captures as a modulation value E = log2 (f / base) / octaves-per-unit,
  with base = the median pitch of the first 20 ms when --base-hz is not given. The envelope to pitch route of the probes uses an octave
  at E = 1, so E is the envelope value itself.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("f0track", HERE / "serum-f0-track.py")
f0track = importlib.util.module_from_spec(spec)
spec.loader.exec_module(f0track)


def crossings(y: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    """Times (s) and instantaneous frequencies (Hz) at the rising zero crossings (linear interpolation)."""
    idx = np.where((y[:-1] < 0) & (y[1:] >= 0))[0]
    t = (idx + (-y[idx]) / (y[idx + 1] - y[idx])) / sr
    return (t[1:] + t[:-1]) * 0.5, 1.0 / np.diff(t)


def track(path: Path, start_ms: float, times: np.ndarray) -> np.ndarray:
    y, sr = f0track.load(path)
    tc, fc = crossings(y, sr)
    return np.interp(times + start_ms / 1000.0, tc, fc, left=np.nan, right=np.nan)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--from", dest="t0", type=float, default=0.0)
    ap.add_argument("--to", type=float, default=1.0)
    ap.add_argument("--step", type=float, default=0.02)
    ap.add_argument("--times", default="", help="comma list of times (s) instead of --from/--to/--step")
    ap.add_argument("--base-hz", type=float, default=0.0)
    ap.add_argument("--octaves-per-unit", type=float, default=1.0)
    a = ap.parse_args()
    times = np.array([float(v) for v in a.times.split(",")]) if a.times else np.arange(a.t0, a.to, a.step)
    ref = track(a.case_dir / "reference.wav", a.start_ms, times)
    nat = track(a.case_dir / "native.wav", a.start_ms, times)
    base_r = a.base_hz or float(np.nanmedian(ref[:2]))
    base_n = a.base_hz or float(np.nanmedian(nat[:2]))
    print(f"base ref {base_r:.2f} Hz native {base_n:.2f} Hz")
    print("   time   E_ref  E_native   diff")
    for t, r, n in zip(times, ref, nat):
        er = np.log2(r / base_r) / a.octaves_per_unit
        en = np.log2(n / base_n) / a.octaves_per_unit
        print(f"{t:7.3f} {er:7.3f} {en:8.3f} {en - er:+7.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
