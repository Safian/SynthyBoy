#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The steps of a sample and hold LFO routed to a wide, linear destination (oscillator Coarse): one pitch value per step, reference against native.

Usage: scripts/serum-sh-steps.py CASE_DIR --period SEC --origin SEC --from SEC --to SEC [--span-st 12.8] [--edge SEC] [--fit-edge] [--hop-ms 10] [--out FILE]
                                 [--base-hz 130.8128] [--fmin 60] [--fmax 1500] [--start-ms 100]
  CASE_DIR holds reference.wav and native.wav (a serum-parity.py case directory). The spectral peak pitch is read every --hop-ms (4096 sample frames);
  steps are cells of --period seconds starting at --origin + --edge (the time of the first step edge after the origin, the note start; --fit-edge searches it
  for the smallest spread inside the cells); the median over the frames that lie inside a cell (20 ms away from its edges) is the step value. Prints per
  step: index, start time, reference and native octaves above --base-hz, and the value in units of the LFO (octaves * 12 / --span-st: the slot depth in
  semitones at an LFO value of 1). Exit 0 / 1.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def _mod(name, file):
    spec = importlib.util.spec_from_file_location(name, HERE / file)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def series(path: Path, a, ps):
    y, sr = _mod("f0track", "serum-f0-track.py").load(path)
    hop = int(a.hop_ms * sr / 1000)
    s0 = int(a.start_ms * sr / 1000)
    lo, hi = int(a.t0 * sr), int(a.t1 * sr)
    times, octs = [], []
    for i in range(s0 + lo, s0 + hi - 4096, hop):
        times.append((i - s0) / sr)
        octs.append(np.log2(ps.peak_hz(y, sr, i, a.fmin, a.fmax) / a.base_hz))
    return np.array(times), np.array(octs)


def cells(t, o, edge0, period, t1, win, first=None):
    out = []
    if first is not None and edge0 > first:  # the value held from the origin to the first edge
        m = (t >= first + 0.02) & (t + win <= edge0 - 0.02)
        if m.any():
            out.append((first, float(np.median(o[m])), float(np.ptp(o[m]))))
    k = 0
    while True:
        e0 = edge0 + k * period
        if e0 + period > t1:
            break
        m = (t >= e0 + 0.02) & (t + win <= e0 + period - 0.02)
        out.append((e0, np.median(o[m]) if m.any() else float("nan"), float(np.ptp(o[m])) if m.any() else float("nan")))
        k += 1
    return out


def fit_edge(t, o, a, win):
    """The time of the first step edge after the origin: the middle of the plateau of edges that keep every frame inside its cell."""
    grid = np.arange(0.0, a.period, a.edge_step)
    spreads = []
    for e in grid:
        c = cells(t, o, a.origin + e, a.period, a.t1, win)
        spreads.append(np.nanmean([x[2] for x in c]) if c else float("inf"))
    spreads = np.array(spreads)
    good = spreads <= spreads.min() + 2e-4
    best_run, i = (0, 0), 0
    while i < len(good):
        if good[i]:
            j = i
            while j + 1 < len(good) and good[j + 1]:
                j += 1
            if j - i + 1 > best_run[0]:
                best_run = (j - i + 1, i)
            i = j + 1
        else:
            i += 1
    return float(grid[best_run[1]] + grid[best_run[1] + best_run[0] - 1]) / 2.0, best_run[0] * a.edge_step


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--period", type=float, required=True)
    ap.add_argument("--origin", type=float, required=True)
    ap.add_argument("--edge", type=float, default=0.0)
    ap.add_argument("--fit-edge", action="store_true")
    ap.add_argument("--edge-step", type=float, default=0.005, help="grid (s) of the edge search of --fit-edge")
    ap.add_argument("--from", dest="t0", type=float, required=True)
    ap.add_argument("--to", dest="t1", type=float, required=True)
    ap.add_argument("--span-st", type=float, default=12.8)
    ap.add_argument("--out", type=Path, help="write one line per step: reference value (octaves * 12 / span), native value")
    ap.add_argument("--hop-ms", type=float, default=10.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--base-hz", type=float, default=130.8128)
    ap.add_argument("--fmin", type=float, default=60.0)
    ap.add_argument("--fmax", type=float, default=1500.0)
    a = ap.parse_args()
    ps = _mod("pitchseries", "serum-pitch-series.py")
    tr, ref = series(a.case_dir / "reference.wav", a, ps)
    tn, nat = series(a.case_dir / "native.wav", a, ps)
    win = 4096 / 48000
    edge_r = edge_n = a.edge
    if a.fit_edge:
        edge_r, wr = fit_edge(tr, ref, a, win)
        edge_n, wn = fit_edge(tn, nat, a, win)
        print(f"edge after the origin: reference {edge_r:.4f} s, native {edge_n:.4f} s (plateau {wr:.3f} / {wn:.3f} s wide); native minus reference {edge_n - edge_r:+.4f} s")
    cr = cells(tr, ref, a.origin + edge_r, a.period, a.t1, win, a.origin)
    cn = cells(tn, nat, a.origin + edge_n, a.period, a.t1, win, a.origin)
    k = 12.0 / a.span_st
    if a.out:
        a.out.write_text("".join(f"{r[1] * 12.0 / a.span_st:.6f} {n[1] * 12.0 / a.span_st:.6f}\n" for r, n in zip(cr, cn)))
    for i, (r, n) in enumerate(zip(cr, cn)):
        print(f"{i:3d} {r[0]:8.3f} ref {r[1]:+.4f} nat {n[1]:+.4f}  value ref {r[1] * k:+.4f} nat {n[1] * k:+.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
