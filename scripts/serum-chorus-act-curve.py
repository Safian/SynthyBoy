#!/usr/bin/env python3
# SynthyBoy - sweep activity of a chorus click pair as a function of the sweep position at the first click: source against ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-chorus-act-curve.py OUTDIR TAG [--ours [SUFFIX]] [--bin 0.05] [--max-a 0.9]

OUTDIR / TAG is a capture of scripts/serum-chorus-act.py make with many click pairs (gap longer than the activity, spacing long enough for the tail to die) and, for --ours, its replay. For every pair the
sweep position p1 (cycles) at the first click and the activity A = advance / rate (seconds the sweep ran after the first click) are taken; pairs with A above --max-a (the sweep ran on to the second click, or
the position wrapped) are left out. The pairs are sorted into --bin wide position bins and the mean A of each bin is printed for the source and, when both exist, for ours with the difference (ours - source, ms)
and the mean over the bins. The activity depends on the position through the tap delays (the loop time), the position drifts differently in the two engines, so the two are compared bin by bin. Exit 0; 1 on a
bad file."""
import argparse
import importlib.util
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("chact", os.path.join(HERE, "serum-chorus-act.py"))
chact = importlib.util.module_from_spec(spec)
spec.loader.exec_module(chact)


def pairs_of(outdir, tag, ours, max_a):
    with open(os.path.join(outdir, tag + ".json")) as f:
        meta = json.load(f)
    wet = os.path.join(outdir, "ours", tag + ours + ".wav") if ours is not None else os.path.join(outdir, "ref", tag + ".wav")
    tab, _ = chact.phase_table(meta, wet, os.path.join(outdir, "ref", tag + "-in.wav"), meta.get("win", 0.045), meta.get("max_ms", 44.0))
    _, pairs = chact.clicks(meta)
    out = []
    for t1, t2 in pairs:
        p1, p2 = tab[round(t1, 4)][0], tab[round(t2, 4)][0]
        a = ((p2 - p1) % 1.0) / meta["rate"]
        if np.isfinite(a) and a <= max_a:
            out.append((p1 % 1.0, a))
    return out


def binned(pairs, width):
    n = int(round(1.0 / width))
    sums, counts = np.zeros(n), np.zeros(n)
    for p, a in pairs:
        k = min(int(p / width), n - 1)
        sums[k] += a
        counts[k] += 1
    return np.where(counts > 0, sums / np.maximum(counts, 1), np.nan), counts


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("outdir")
    ap.add_argument("tag")
    ap.add_argument("--ours", nargs="?", const="", default=None)
    ap.add_argument("--bin", type=float, default=0.05)
    ap.add_argument("--max-a", type=float, default=0.9)
    a = ap.parse_args()
    try:
        src = pairs_of(a.outdir, a.tag, None, a.max_a)
        ours = pairs_of(a.outdir, a.tag, a.ours, a.max_a) if a.ours is not None else None
    except (OSError, ValueError, KeyError) as e:
        print(e, file=sys.stderr)
        return 1
    bs, cs = binned(src, a.bin)
    bo, co = binned(ours, a.bin) if ours is not None else (None, None)
    print(f"{a.tag}: {len(src)} source pairs" + (f", {len(ours)} pairs of ours" if ours is not None else "") + "; position bin: activity s (source" + (" | ours | ours - source ms)" if ours is not None else ")"))
    diffs = []
    for k in range(len(bs)):
        if not np.isfinite(bs[k]) and (bo is None or not np.isfinite(bo[k])):
            continue
        line = f"  {k * a.bin:5.2f}  {bs[k]:7.4f} ({int(cs[k])})"
        if bo is not None:
            d = (bo[k] - bs[k]) * 1000.0
            line += f"  | {bo[k]:7.4f} ({int(co[k])})  | {d:+7.1f}"
            if np.isfinite(d):
                diffs.append(d)
        print(line)
    if diffs:
        print(f"  mean difference {np.mean(diffs):+.1f} ms, rms {np.sqrt(np.mean(np.square(diffs))):.1f} ms over {len(diffs)} bins")
    return 0


if __name__ == "__main__":
    sys.exit(main())
