#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Level series (dB per window) of a reference and a native render, their difference and the lag that fits best.

Usage: scripts/serum-level-series.py CASE_DIR [--from 0.3] [--to 0.7] [--window-ms 5] [--start-ms 100] [--max-lag-ms 10] [--lag-step-ms 0.5] [--table]
  CASE_DIR holds reference.wav and native.wav (one case directory of a serum-parity.py run). Both are cut at --start-ms (the parity renders
  carry a 100 ms preroll), the mono mix is measured as RMS in dB per --window-ms between --from and --to (seconds after the start).
  Prints the mean and the largest absolute difference (native minus reference), then the lag (ms, positive = native late) that minimises the
  rms difference and that rms; --table prints every window. Quiet otherwise. Exit 0 / 1.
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


def series(y: np.ndarray, sr: int, start_ms: float, t0: float, t1: float, win_ms: float, lag_samples: int = 0) -> np.ndarray:
    first = int(start_ms * sr / 1000) + int(t0 * sr) + lag_samples
    win = max(int(win_ms * sr / 1000), 1)
    count = int((t1 - t0) * sr) // win
    frames = np.stack([y[first + i * win:first + (i + 1) * win] for i in range(count)])
    return 20 * np.log10(np.sqrt((frames ** 2).mean(axis=1)) + 1e-9)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.3)
    ap.add_argument("--to", dest="t1", type=float, default=0.7)
    ap.add_argument("--window-ms", type=float, default=5.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--max-lag-ms", type=float, default=10.0)
    ap.add_argument("--lag-step-ms", type=float, default=0.5)
    ap.add_argument("--table", action="store_true")
    a = ap.parse_args()
    ref, sr = load_wav(a.case_dir / "reference.wav")
    nat, _ = load_wav(a.case_dir / "native.wav")
    r = series(ref, sr, a.start_ms, a.t0, a.t1, a.window_ms)
    n = series(nat, sr, a.start_ms, a.t0, a.t1, a.window_ms)
    d = n - r
    print(f"mean {d.mean():+.2f} dB, largest {np.abs(d).max():.2f} dB, rms {np.sqrt((d ** 2).mean()):.2f} dB")
    best = None
    step = max(int(sr * a.lag_step_ms / 1000), 1)
    for lag in range(-int(a.max_lag_ms * sr / 1000), int(a.max_lag_ms * sr / 1000) + 1, step):
        m = series(nat, sr, a.start_ms, a.t0, a.t1, a.window_ms, lag)
        rms = float(np.sqrt(((m - r) ** 2).mean()))
        if best is None or rms < best[1]:
            best = (lag, rms)
    print(f"best lag {best[0] * 1000.0 / sr:+.1f} ms (native late when positive), rms {best[1]:.2f} dB")
    if a.table:
        for i, (x, y) in enumerate(zip(r, n)):
            print(f"{a.t0 + i * a.window_ms / 1000:7.3f} {x:8.2f} {y:8.2f} {y - x:+6.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
