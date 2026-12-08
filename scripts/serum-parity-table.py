#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the per-case table (markdown) of a finished serum-parity.py run: p90 errors per preset and tier, the continuity result and the largest dropout count.

Usage: scripts/serum-parity-table.py RUN_DIR LOG
  RUN_DIR  the --out directory of the run (holds results.json)
  LOG      the saved standard output of the run (the FIDELITY and CONTINUITY lines)
  One table per cohort: case, tier, p90 spectrum / envelope / level / side-mid dB, fidelity, continuity (PASS only when every take passed), dropout windows (most of any take).
  Exit 1 when a file is missing or the log has no FIDELITY line.
"""
import argparse
import json
import re
import sys
from pathlib import Path

FIDELITY = re.compile(r"FIDELITY (PASS|FAIL) (\w+) (\w+) (\S+)\s+p90 dB\s+spectrum ([\d.]+)\s+envelope ([\d.]+)\s+level ([\d.]+)\s+side_mid ([\d.]+)")
CONTINUITY = re.compile(r"CONTINUITY (PASS|FAIL) (\w+) (\w+) take (\d+) (\S+)")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("log", type=Path)
    a = ap.parse_args()
    if not (a.run_dir / "results.json").is_file() or not a.log.is_file():
        print("missing results.json or log", file=sys.stderr)
        return 1
    results = json.loads((a.run_dir / "results.json").read_text())
    dropouts = {}
    for r in results:
        key = (r["cohort"], r["tier"], r["id"])
        windows = r["scores"]["dropout_windows"]
        dropouts[key] = max(dropouts.get(key, 0), windows["held"]["missing"] + windows["released"]["missing"])
    continuity = {}
    for line in a.log.read_text().splitlines():
        m = CONTINUITY.search(line)
        if m:
            key = (m[2], m[3], m[5])
            continuity[key] = continuity.get(key, True) and m[1] == "PASS"
    rows = {}
    for line in a.log.read_text().splitlines():
        m = FIDELITY.search(line)
        if m:
            rows.setdefault(m[2], []).append((m[4], m[3], m[1], m.groups()[4:8]))
    if not rows:
        print("no FIDELITY line in the log", file=sys.stderr)
        return 1
    for cohort, entries in rows.items():
        print(f"\n{cohort}\n\n| case | tier | spectrum | envelope | level | side/mid | fidelity | continuity | dropout windows |\n|---|---|---|---|---|---|---|---|---|")
        for case, tier, verdict, v in entries:
            c = continuity.get((cohort, tier, case))
            print(f"| {case} | {tier} | {v[0]} | {v[1]} | {v[2]} | {v[3]} | {verdict} | {'-' if c is None else 'PASS' if c else 'FAIL'} | {dropouts.get((cohort, tier, case), 0)} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
