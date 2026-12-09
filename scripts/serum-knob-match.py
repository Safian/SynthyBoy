#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The knob value of our engine that sounds like a knob value of the reference (a static law check of one parameter).

Usage: scripts/serum-knob-match.py CASE OUT_DIR --ops OPS --param MODULE.KEY --knobs 0.3,0.5,... [--span 0.12] [--step 0.01] [--notes NOTES] [--duration 4] [--cache DIR] [--ref-ops OPS2] [--min V] [--max V]
  OPS is the isolated-variant op string of scripts/serum-variants.py (source, filters, nomod ...). For every knob K the reference renders OPS with `set:PARAM=K`; our engine renders the same
  preset at the knobs K - span .. K + span (step) against that one reference capture. Prints per K the knob of the best spectrum score, the parabola vertex through the best three points
  and the level and spectrum there. --ref-ops OPS2 replaces OPS on the reference side (our engine always uses OPS). Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER. Exit 0 / 1.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def variants(case, out, cache, notes, duration, names_ops, reference=None):
    cmd = [sys.executable, str(HERE / "serum-variants.py"), case, str(out), "--cache", str(cache), "--duration", str(duration)]
    if notes:
        cmd += ["--notes", notes]
    if reference:
        cmd += ["--reference", str(reference)]
    cmd += [f"{n}={o}" for n, o in names_ops]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr, file=sys.stderr)
        sys.exit(1)
    return json.loads((out / "run" / "results.json").read_text())


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case")
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--ops", required=True)
    ap.add_argument("--ref-ops")
    ap.add_argument("--param", required=True)
    ap.add_argument("--knobs", required=True)
    ap.add_argument("--span", type=float, default=0.12)
    ap.add_argument("--step", type=float, default=0.01)
    ap.add_argument("--notes", default="48:100:0.1:1.0,60:100:1.5:1.0,72:100:3:1.0")
    ap.add_argument("--duration", type=float, default=5.0)
    ap.add_argument("--cache", type=Path)
    ap.add_argument("--min", type=float, default=0.0, help="lowest value of the parameter (default 0)")
    ap.add_argument("--max", type=float, default=1.0, help="highest value of the parameter (default 1)")
    a = ap.parse_args()
    cache = a.cache or a.out_dir / "cache"
    for k in (float(x) for x in a.knobs.split(",")):
        tag = f"k{round(k * 1000)}"
        d = a.out_dir / tag
        variants(a.case, d / "ref", cache, a.notes, a.duration, [("src", f"{a.ref_ops or a.ops};set:{a.param}={k}")])
        ref = d / "ref" / "run" / "src" / "reference.wav"
        offs = np.arange(-a.span, a.span + 1e-9, a.step)
        names = [(f"n{i}", f"{a.ops};set:{a.param}={max(a.min, min(a.max, k + o)):.4f}") for i, o in enumerate(offs)]
        rows = variants(a.case, d / "nat", cache, a.notes, a.duration, names, reference=ref)
        spec = np.array([r["scores"]["spectrum_db"] for r in rows])
        lvl = np.array([r["scores"]["level_delta_db"] for r in rows])
        i = int(np.argmin(spec))
        vertex = offs[i]
        if 0 < i < len(offs) - 1:
            y0, y1, y2 = spec[i - 1], spec[i], spec[i + 1]
            den = y0 - 2 * y1 + y2
            if den > 0:
                vertex = offs[i] + a.step * 0.5 * (y0 - y2) / den
        print(f"knob {k:.3f}: best native {k + offs[i]:.3f} (offset {offs[i]:+.3f}, vertex {vertex:+.4f}) spec {spec[i]:.2f} lvl {lvl[i]:+.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
