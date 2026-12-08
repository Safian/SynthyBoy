#!/usr/bin/env python3
# SynthyBoy - gain of a dynamics stage against the input level: source capture and our replay on the same input, per level bin.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-gain-curve.py IN.wav REF.wav OURS.wav [--win-ms N] [--bin-db N] [--from-s T] [--to-s T] [--series] [--ours-in OURS_IN.wav]

IN is the input of the stage, REF the source output and OURS our replay of the stage on IN. The three files are cut into windows of N ms (default 50);
the windows are grouped by the input level (dB RMS, bins of --bin-db, default 6) and for each bin the mean gain out - in of the source and of ours and their difference are printed
(windows with an input level below -120 dB are skipped). With --from-s / --to-s only that part of the files is used. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def read(path):
    rate, raw = wavfile.read(path)
    x = raw.astype(np.float64)
    if raw.dtype == np.int16:
        x /= 32768.0
    elif raw.dtype == np.int32:
        x /= 2147483648.0
    if x.ndim == 1:
        x = x[:, None]
    return rate, x


def main():
    ap = argparse.ArgumentParser(usage=__doc__.split("\n\n")[0].replace("Usage: ", ""), description=__doc__.split("\n")[0])
    ap.add_argument("inp")
    ap.add_argument("ref")
    ap.add_argument("ours")
    ap.add_argument("--win-ms", type=float, default=50.0)
    ap.add_argument("--bin-db", type=float, default=6.0)
    ap.add_argument("--from-s", type=float, default=0.0)
    ap.add_argument("--to-s", type=float, default=1e9)
    ap.add_argument("--ours-in", default=None, help="the input of our replay when it differs from IN (the voice of our render instead of the source capture)")
    ap.add_argument("--series", action="store_true", help="print every window (time, input dB, source gain, our gain) instead of the level bins")
    args = ap.parse_args()
    rate, a = read(args.inp)
    _, b = read(args.ref)
    _, c = read(args.ours)
    c_in = read(args.ours_in)[1] if args.ours_in else a
    n = min(len(a), len(b), len(c), len(c_in))
    w = max(1, int(args.win_ms * 1e-3 * rate))
    lo = int(args.from_s * rate)
    hi = min(n, int(args.to_s * rate))
    rows = []
    for s in range(lo, hi - w, w):
        ra = np.sqrt(np.mean(a[s:s + w] ** 2))
        rb = np.sqrt(np.mean(b[s:s + w] ** 2))
        rc = np.sqrt(np.mean(c[s:s + w] ** 2))
        rci = np.sqrt(np.mean(c_in[s:s + w] ** 2))
        if ra <= 1e-6:
            continue
        la = 20 * np.log10(ra)
        rows.append((la, 20 * np.log10(max(rb, 1e-9)) - la, 20 * np.log10(max(rc, 1e-9)) - 20 * np.log10(max(rci, 1e-9))))
        if args.series:
            print(f"{s / rate:7.3f} s  in {la:7.1f} dB  source gain {rows[-1][1]:6.2f}  ours {rows[-1][2]:6.2f}  diff {rows[-1][2] - rows[-1][1]:+6.2f}")
    if not rows:
        print("no windows")
        return 1
    if args.series:
        return 0
    rows = np.array(rows)
    lo_bin = np.floor(rows[:, 0].min() / args.bin_db) * args.bin_db
    print(f"{'input dB':>10s} {'windows':>8s} {'source gain':>12s} {'ours gain':>10s} {'ours - source':>14s}")
    x = lo_bin
    while x <= rows[:, 0].max():
        sel = (rows[:, 0] >= x) & (rows[:, 0] < x + args.bin_db)
        if sel.any():
            g0 = rows[sel, 1].mean()
            g1 = rows[sel, 2].mean()
            print(f"{x + args.bin_db / 2:10.1f} {sel.sum():8d} {g0:12.2f} {g1:10.2f} {g1 - g0:14.2f}")
        x += args.bin_db
    return 0


if __name__ == "__main__":
    sys.exit(main())
