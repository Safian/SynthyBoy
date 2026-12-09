#!/usr/bin/env python3
# SynthyBoy - corner of a cut (low cut / high cut) of a noise-fed unit from the ratio of two captures, for the source and for the imported replay.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-cut-ratio.py PROBE_DIR OUT_DIR BASE NAME... [--kind highpass|lowpass] [--order N] [--fmin HZ] [--fmax HZ] [--start S] [--points N]

BASE is the probe whose cut is open (its transfer function is the reference of the unit itself: reverb tail, comb), every NAME is the same unit with the cut closed
by some amount. For the source (PROBE_DIR/ref/NAME.wav against PROBE_DIR/ref/BASE.wav) and for the imported replay (OUT_DIR/NAME.wav against OUT_DIR/BASE.wav) the table of
scripts/serum-tf-table.py of NAME minus the one of BASE is fitted with an ideal one pole (--order 1) or N-pole filter magnitude by the corner frequency (least squares in dB
on a log grid); prints `NAME ref HZ (rms dB) ours HZ (rms dB)`. The dry capture is PROBE_DIR/ref/off.wav. Exit 0 / 1."""
import argparse
import math
import os
import subprocess
import sys


def table(tf, dry, wet, start, fmin, fmax, points):
    out = subprocess.run([sys.executable, tf, dry, wet, "--start", str(start), "--fmin", str(fmin), "--fmax", str(fmax), "--points", str(points), "--nfft", "8192"],
                         capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError(out.stderr.strip() or "serum-tf-table failed")
    rows = {}
    for line in out.stdout.splitlines():
        p = line.split()
        if len(p) >= 4 and p[1] == "Hz":
            rows[float(p[0])] = float(p[2])
    return rows


def fit(diff, kind, order):
    best = (None, 1e9)
    fc = 20.0
    while fc < 1.0e6:
        err = 0.0
        for f, d in diff.items():
            x = f / fc
            mag = (x / math.sqrt(1 + x * x)) if kind == "highpass" else (1 / math.sqrt(1 + x * x))
            model = 20 * math.log10(max(mag, 1e-12)) * order
            err += (d - model) ** 2
        rms = math.sqrt(err / len(diff))
        if rms < best[1]:
            best = (fc, rms)
        fc *= 1.01
    return best


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("probe_dir")
    ap.add_argument("out_dir")
    ap.add_argument("base")
    ap.add_argument("names", nargs="+")
    ap.add_argument("--kind", default="highpass", choices=["highpass", "lowpass"])
    ap.add_argument("--order", type=int, default=1)
    ap.add_argument("--fmin", type=float, default=40.0)
    ap.add_argument("--fmax", type=float, default=16000.0)
    ap.add_argument("--start", type=float, default=1.0)
    ap.add_argument("--points", type=int, default=24)
    a = ap.parse_args()
    tf = os.path.join(os.path.dirname(os.path.abspath(__file__)), "serum-tf-table.py")
    dry = os.path.join(a.probe_dir, "ref", "off.wav")
    try:
        refs = {}
        for tag, root, sub in (("ref", a.probe_dir, "ref"), ("ours", a.out_dir, "")):
            refs[tag] = table(tf, dry, os.path.join(root, sub, a.base + ".wav"), a.start, a.fmin, a.fmax, a.points)
        for n in a.names:
            cells = []
            for tag, root, sub in (("ref", a.probe_dir, "ref"), ("ours", a.out_dir, "")):
                t = table(tf, dry, os.path.join(root, sub, n + ".wav"), a.start, a.fmin, a.fmax, a.points)
                diff = {f: t[f] - refs[tag][f] for f in t if f in refs[tag]}
                fc, rms = fit(diff, a.kind, a.order)
                cells.append(f"{tag} {fc:.0f} Hz ({rms:.1f} dB)")
            print(f"{n:28s} " + "  ".join(cells))
    except (RuntimeError, OSError) as e:
        print(f"serum-cut-ratio: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
