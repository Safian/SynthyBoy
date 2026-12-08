#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compare the per-case scores of several serum-parity.py / serum-rerun-native.py runs side by side.

Usage: scripts/serum-parity-compare.py RUN_DIR... [--ids REGEX] [--sort-by-delta]
  RUN_DIR  a directory that holds results.json (the --out directory of a run or the parity/ directory of a rerun); the first one is the baseline
  Prints one line per case: level / spectrum / envelope (dB) of every run and the change of spectrum + envelope against the baseline.
  --ids REGEX      only the case ids that match
  --sort-by-delta  order by the change of spectrum + envelope of the last run against the baseline (largest worsening first)
  Exit 1 when a results.json is missing.
"""
import argparse
import json
import re
import sys
from pathlib import Path


def load(run_dir: Path) -> dict:
    path = run_dir / "results.json"
    if not path.is_file():
        print(f"missing {path}", file=sys.stderr)
        raise SystemExit(1)
    out = {}
    for r in json.loads(path.read_text()):
        out[(r["id"], r.get("tier", "high"))] = r["scores"]
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("run_dirs", type=Path, nargs="+")
    ap.add_argument("--ids", default="")
    ap.add_argument("--sort-by-delta", action="store_true")
    a = ap.parse_args()
    runs = [load(d) for d in a.run_dirs]
    keys = [k for k in runs[0] if re.search(a.ids, k[0])]

    def delta(k):
        s0 = runs[0][k]
        s1 = runs[-1].get(k)
        if s1 is None:
            return 0.0
        return (s1["spectrum_db"] + s1["envelope_db"]) - (s0["spectrum_db"] + s0["envelope_db"])

    if a.sort_by_delta:
        keys.sort(key=delta, reverse=True)
    head = f"{'case':<26s} {'tier':<5s}" + "".join(f" | run{i}: lvl   spec   env " for i in range(len(runs))) + " | d(spec+env)"
    print(head)
    for k in keys:
        cells = []
        for run in runs:
            s = run.get(k)
            cells.append(f" | {s['level_delta_db']:+6.2f} {s['spectrum_db']:6.2f} {s['envelope_db']:6.2f}   " if s else " | " + " " * 21)
        print(f"{k[0]:<26s} {k[1]:<5s}" + "".join(cells) + f" | {delta(k):+6.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
