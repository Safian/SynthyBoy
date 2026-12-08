#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit one native parameter on saved reference captures (no reference runner).

Usage: scripts/serum-fit-override.py MANIFEST RUN_DIR OUT_DIR --ids a,b --param filter1.cutoff --lo 100 --hi 20000
           [--fixed "filter1.keytrack=0;..."] [--metric spectrum|level|envelope] [--points 9] [--iterations 7] [--linear]
  For every case of --ids the value of --param (a native parameter, log-spaced unless --linear) that minimises the metric
  against the saved reference is searched with serum-rerun-native.py: a coarse grid, then a golden-section refinement.
  One line per case: best value, the metric and the three other scores at the best value.
"""

import argparse
import math
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
LINE = re.compile(r"^(\S+)\s+lvl=\s*([-+0-9.]+) spec=\s*([0-9.]+) env=\s*([0-9.]+) sm=\s*([-+0-9.]+)")


def score(args, case, value):
    shutil.rmtree(args.out_dir / f"{case}-work", ignore_errors=True)
    overrides = f"{args.param}={value:.9g}" + (";" + args.fixed if args.fixed else "")
    done = subprocess.run(["python3", str(REPO / "scripts/serum-rerun-native.py"), str(args.manifest), str(args.run_dir),
                           str(args.out_dir / f"{case}-work"), "--ids", case, "--native-overrides", overrides],
                          capture_output=True, text=True)
    for line in done.stdout.splitlines():
        m = LINE.match(line)
        if m:
            lvl, spec, env, sm = (float(m.group(i)) for i in range(2, 6))
            metric = {"spectrum": spec, "level": abs(lvl), "envelope": env}[args.metric]
            return metric, (lvl, spec, env, sm)
    raise SystemExit(f"no score for {case} at {overrides}: {done.stdout[-300:]} {done.stderr[-300:]}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("manifest", type=Path)
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--ids", required=True)
    ap.add_argument("--param", required=True)
    ap.add_argument("--lo", type=float, required=True)
    ap.add_argument("--hi", type=float, required=True)
    ap.add_argument("--fixed", default="")
    ap.add_argument("--metric", default="spectrum", choices=["spectrum", "level", "envelope"])
    ap.add_argument("--points", type=int, default=9)
    ap.add_argument("--iterations", type=int, default=7)
    ap.add_argument("--linear", action="store_true")
    args = ap.parse_args()
    fwd = (lambda v: v) if args.linear else math.log
    inv = (lambda v: v) if args.linear else math.exp
    for case in args.ids.split(","):
        a, b = fwd(args.lo), fwd(args.hi)
        grid = [a + (b - a) * i / (args.points - 1) for i in range(args.points)]
        vals = [(score(args, case, inv(g))[0], g) for g in grid]
        best = min(vals)
        i = grid.index(best[1])
        a = grid[max(i - 1, 0)]
        b = grid[min(i + 1, len(grid) - 1)]
        phi = (math.sqrt(5) - 1) / 2
        c, d = b - phi * (b - a), a + phi * (b - a)
        fc, fd = score(args, case, inv(c))[0], score(args, case, inv(d))[0]
        for _ in range(args.iterations):
            if fc < fd:
                b, d, fd = d, c, fc
                c = b - phi * (b - a)
                fc = score(args, case, inv(c))[0]
            else:
                a, c, fc = c, d, fd
                d = a + phi * (b - a)
                fd = score(args, case, inv(d))[0]
        g = (a + b) / 2
        metric, (lvl, spec, env, sm) = score(args, case, inv(g))
        print(f"{case:24s} {args.param}={inv(g):.6g}  {args.metric}={metric:.3f}  lvl={lvl:+.2f} spec={spec:.2f} env={env:.2f} sm={sm:+.2f}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
