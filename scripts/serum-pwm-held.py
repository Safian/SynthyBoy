#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The wave and the held value of a classic PWM warp, reference against native, fitted to a table frame.

Usage: scripts/serum-pwm-held.py CASE_DIR --table WAV --frame K (fractional = linear morph to the next frame) --warp A --hz F [--frame-size 2048] [--from 0.2] [--to 1.2] [--bins 512]
  CASE_DIR holds reference.wav and native.wav (serum-parity.py case directory). The mono mix is folded at the period 1/F; the model
  g * T (min (u / (1 - A), 1)) over the phase u after the best start s (grid over s, linear fit of g and of a free held value h for the
  part after the step) is fitted per side. T is frame K of the table (linear interpolation, periodic). Prints per side: s, g, held value h,
  h / g, the fit rms; then the candidates of the table frame (first sample, last sample, mean, value at the frame centre) so the rule
  that the reference holds shows. Exit 0 / 1.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def _loader():
    spec = importlib.util.spec_from_file_location("f0track", HERE / "serum-f0-track.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.load


def fold(y, sr, hz, bins):
    phase = (np.arange(len(y)) * hz / sr) % 1.0
    idx = (phase * bins).astype(int)
    return np.bincount(idx, weights=y, minlength=bins) / np.maximum(np.bincount(idx, minlength=bins), 1)


def fit_side(prof, frame, a, bins):
    n = len(frame)
    best = None
    phi = (np.arange(bins) + 0.5) / bins
    for k in range(bins * 2):
        s = k / (bins * 2)
        u = (phi - s) % 1.0
        comp = u < (1.0 - a)
        pos = np.minimum(u / (1.0 - a), 1.0) * n
        i0 = np.floor(pos).astype(int)
        t = pos - i0
        w = frame[i0 % n] * (1 - t) + frame[(i0 + 1) % n] * t
        m1 = np.where(comp, w, 0.0)
        m2 = np.where(comp, 0.0, 1.0)
        m3 = np.ones(bins)
        A = np.stack([m1, m2], axis=1)
        sol, *_ = np.linalg.lstsq(A, prof, rcond=None)
        r = float(np.sqrt(((A @ sol - prof) ** 2).mean()))
        if best is None or r < best[0]:
            best = (r, s, sol[0], sol[1])
    return best


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--table", type=Path, required=True)
    ap.add_argument("--frame", type=float, required=True)
    ap.add_argument("--warp", type=float, required=True)
    ap.add_argument("--hz", type=float, required=True)
    ap.add_argument("--frame-size", type=int, default=2048)
    ap.add_argument("--from", dest="t0", type=float, default=0.2)
    ap.add_argument("--to", dest="t1", type=float, default=1.2)
    ap.add_argument("--bins", type=int, default=512)
    ap.add_argument("--start-ms", type=float, default=100.0)
    a = ap.parse_args()
    load = _loader()
    tab, _ = load(a.table)
    k = int(a.frame)
    t = a.frame - k
    frame = tab[k * a.frame_size:(k + 1) * a.frame_size].astype(float)
    if t > 0:
        frame = frame * (1 - t) + tab[(k + 1) * a.frame_size:(k + 2) * a.frame_size].astype(float) * t
    ref, sr = load(a.case_dir / "reference.wav")
    nat, _ = load(a.case_dir / "native.wav")
    s0 = int(a.start_ms * sr / 1000)
    lo, hi = s0 + int(a.t0 * sr), s0 + int(a.t1 * sr)
    for name, y in (("reference", ref), ("native", nat)):
        prof = fold(y[lo:hi], sr, a.hz, a.bins)
        r, s, g, h = fit_side(prof, frame, a.warp, a.bins)
        print(f"{name:9s} s {s:.4f} g {g:+.5f} held {h:+.6f} held/g {h / g:+.5f} rms {r:.6f} (of {np.sqrt((prof ** 2).mean()):.5f})")
    print(f"table frame {k}: first {frame[0]:+.5f} last {frame[-1]:+.5f} mean {frame.mean():+.5f} centre {frame[len(frame) // 2]:+.5f} "
          f"first/last avg {(frame[0] + frame[-1]) / 2:+.5f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
