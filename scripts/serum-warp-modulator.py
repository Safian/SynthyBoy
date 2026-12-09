#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Read the modulator signal a cross-modulating warp (AM, RM, PD, FM) used, from the cycle of an unwarped capture and the warped one.

Usage: scripts/serum-warp-modulator.py CARRIER_WAV WARPED_WAV --f0 HZ [--mode am|rm] [--bins 32] [--start 0.3] [--length 0.6] [--channel mid|left|right]
  CARRIER_WAV is the same preset at warp amount 0, WARPED_WAV the warped capture, one unison voice, a held note whose period is f0 (the modulator at the same pitch, so the
  output is periodic). Both are folded onto one cycle (scripts/serum-wave-phase-map.py cycle()), the warped cycle is rotated onto the carrier by the best circular shift (the
  carrier is not moved by an AM / RM), and per bin of the cycle the ratio r = y / c is printed (AM: 1 + k m, RM: (1 - a) + k m), only where |c| exceeds 5 percent of its peak.
  Prints `bin c y r` (--fit: one line, mean / amplitude / phase of the first harmonic of r). Exit 0; 1 on a missing file.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

_spec = importlib.util.spec_from_file_location("serum_wave_phase_map", Path(__file__).resolve().parent / "serum-wave-phase-map.py")
_pm = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_pm)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("carrier", type=Path)
    ap.add_argument("warped", type=Path)
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--mode", default="am", choices=["am", "rm"])
    ap.add_argument("--bins", type=int, default=32)
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--length", type=float, default=0.6)
    ap.add_argument("--channel", default="mid", choices=["mid", "left", "right"])
    ap.add_argument("--fit", action="store_true", help="print only one line: mean, amplitude and phase (cycles) of the first harmonic of r over the reliable bins")
    a = ap.parse_args()
    for p in (a.carrier, a.warped):
        if not p.exists():
            print(f"missing {p}", file=sys.stderr)
            return 1
    c, _ = _pm.cycle(a.carrier, a.f0, a.start, a.length, a.bins, a.channel)
    y, _ = _pm.cycle(a.warped, a.f0, a.start, a.length, a.bins, a.channel)
    best, shift = -1e9, 0
    for s in range(a.bins):
        v = float(np.dot(np.roll(y, s), c))
        if v > best:
            best, shift = v, s
    y = np.roll(y, shift)
    peak = np.abs(c).max()
    if a.fit:
        ok = np.abs(c) > 0.05 * peak
        ph = 2 * np.pi * (np.arange(a.bins) + 0.5) / a.bins
        rr = np.where(ok, y / np.where(ok, c, 1.0), 0.0)
        M = np.stack([np.ones(a.bins), np.cos(ph), np.sin(ph)], axis=1)[ok]
        sol = np.linalg.lstsq(M, rr[ok], rcond=None)[0]
        print(f"mean {sol[0]:+.3f} amp {np.hypot(sol[1], sol[2]):.3f} phase {np.arctan2(-sol[2], sol[1]) / (2 * np.pi):+.3f} cycles")
        return 0
    for b in range(a.bins):
        r = y[b] / c[b] if abs(c[b]) > 0.05 * peak else float("nan")
        print(f"{b:3d} {c[b]:+8.4f} {y[b]:+8.4f} {r:+8.3f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
