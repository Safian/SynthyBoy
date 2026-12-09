#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Where do the held pitch values of a case lie in a measured sample and hold stream?

Usage: scripts/serum-sh-locate.py CASE_DIR HEADER --name kClassicSampleHoldLfo5First --period SEC --to SEC [--origin 0.1] [--edge 0.005] [--steps N]
  CASE_DIR holds reference.wav and native.wav of a render whose sample and hold LFO steps a pitch (scripts/serum-sh-steps.py). The native steps are the table rows
  0, 1, 2 ... (the native render reads the table from the start), so a straight line value = a * row + b is fitted to them; the reference steps are then slid over the
  rows of the table in HEADER (the array --name, values n, row value (n - 512) / 512) and the offset with the smallest rms is printed together with the rms of the
  best offset and of offset 0. A reference that reads the same stream from another place shows a small rms at that offset. Exit 0 / 1.
"""
import argparse
import importlib.util
import re
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def _mod(name, file):
    spec = importlib.util.spec_from_file_location(name, HERE / file)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def table(header: Path, name: str):
    text = header.read_text()
    m = re.search(name + r"\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}", text)
    if not m:
        raise SystemExit(f"{name} not found in {header}")
    return np.array([int(x) for x in re.findall(r"\d+", m.group(1))])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("header", type=Path)
    ap.add_argument("--name", required=True)
    ap.add_argument("--period", type=float, required=True)
    ap.add_argument("--to", type=float, required=True)
    ap.add_argument("--origin", type=float, default=0.1)
    ap.add_argument("--edge", type=float, default=0.005)
    ap.add_argument("--hop-ms", type=float, default=10.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--base-hz", type=float, default=130.8128)
    ap.add_argument("--fmin", type=float, default=60.0)
    ap.add_argument("--fmax", type=float, default=1500.0)
    a = ap.parse_args()
    st = _mod("steps", "serum-sh-steps.py")
    ps = _mod("pitchseries", "serum-pitch-series.py")
    a.t0, a.t1 = a.origin, a.to
    win = 4096 / 48000
    vals = {}
    for kind in ("reference", "native"):
        t, o = st.series(a.case_dir / f"{kind}.wav", a, ps)
        edge = a.origin + a.edge
        cs = st.cells(t, o, edge, a.period, a.t1, win, a.origin)
        vals[kind] = np.array([c[1] for c in cs])
    nat = vals["native"]
    rows = np.arange(len(nat))
    good = ~np.isnan(nat)
    tab = (table(a.header, a.name) - 512) / 512.0
    coef = np.polyfit(tab[: len(nat)][good], nat[good], 1)
    pred = np.polyval(coef, tab)
    ref = vals["reference"]
    n = len(ref)
    best = []
    for off in range(0, len(tab) - n + 1):
        d = ref - pred[off: off + n]
        ok = ~np.isnan(d)
        best.append((float(np.sqrt(np.mean(d[ok] ** 2))), off))
    best.sort()
    print(f"native fit: value = {coef[0]:.4f} * row + {coef[1]:.4f}; steps {n}; rms of offset 0: {next(r for r, o in best if o == 0):.3f}")
    print("best offsets (rms, offset): " + ", ".join(f"{r:.3f}@{o}" for r, o in best[:4]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
