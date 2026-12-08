#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit a phaser transfer function to the gain responses of a sine-sweep filter probe.

Usage: scripts/serum-fit-phaser.py CSV [--stages 8] [--sign -1] [--col ref|native] [--fc-lo 20 --fc-hi 20000] [--form 1|2] [--case ID]
  CSV rows `case,key,hz,ref_db,native_db`. The model is H = 0.5 (1 + sign A / (1 - k A)) (form 1) or 0.5 (1 + sign A) / (1 - k A) (form 2), A the product of
  `stages` first order all-pass sections of the cutoff fc (exact bilinear pre-warp). For every case the cutoff fc, the feedback k and the gain g are fitted on the
  dB curve (grid search, then refinement); prints fc, k, g and the rms error in dB. Exit 0."""
import argparse
import csv
from collections import defaultdict

import numpy as np

SR = 48000.0


def allpass(hz, fc, stages):
    w = np.tan(np.pi * hz / SR) / np.tan(np.pi * fc / SR)
    return ((1.0 - 1j * w) / (1.0 + 1j * w)) ** stages


def model(hz, fc, k, stages, sign, form):
    a = allpass(hz, fc, stages)
    if form == 1:
        h = 0.5 * (1.0 + sign * a / (1.0 - k * a))
    else:
        h = 0.5 * (1.0 + sign * a) / (1.0 - k * a)
    return 20 * np.log10(np.abs(h) + 1e-9)


def err(m, db):
    g = np.median(db - m)
    return np.sqrt(np.mean((np.clip(m + g, -40, None) - np.clip(db, -40, None)) ** 2)), g


def fit(hz, db, stages, sign, form, fc_lo, fc_hi, ks):
    best = (1e9, 0.0, 0.0, 0.0)
    for fc in np.geomspace(fc_lo, fc_hi, 400):
        for k in ks:
            e, g = err(model(hz, fc, k, stages, sign, form), db)
            if e < best[0]:
                best = (e, fc, k, g)
    e, fc, k, g = best
    for _ in range(3):
        for fc2 in np.linspace(fc * 0.9, fc * 1.1, 81):
            for k2 in np.linspace(k - 0.05, k + 0.05, 21):
                e2, g2 = err(model(hz, fc2, k2, stages, sign, form), db)
                if e2 < e:
                    e, fc, k, g = e2, fc2, k2, g2
    return e, fc, k, g


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("csv")
    ap.add_argument("--stages", type=int, default=8)
    ap.add_argument("--sign", type=float, default=-1.0)
    ap.add_argument("--col", default="ref", choices=["ref", "native"])
    ap.add_argument("--fc-lo", type=float, default=20.0)
    ap.add_argument("--fc-hi", type=float, default=20000.0)
    ap.add_argument("--form", type=int, default=1)
    ap.add_argument("--case")
    a = ap.parse_args()
    cases = defaultdict(list)
    with open(a.csv) as fh:
        for r in csv.reader(fh):
            if len(r) == 5 and (a.case is None or r[0] == a.case):
                cases[r[0]].append((float(r[2]), float(r[3] if a.col == "ref" else r[4])))
    ks = np.linspace(-0.99, 0.99, 34)
    for cid, rows in cases.items():
        hz = np.array([r[0] for r in rows])
        db = np.array([r[1] for r in rows])
        e, fc, k, g = fit(hz, db, a.stages, a.sign, a.form, a.fc_lo, a.fc_hi, ks)
        print(f"{cid:18s} fc {fc:9.2f} Hz  k {k:+.3f}  gain {g:+.2f} dB  rms {e:.2f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
