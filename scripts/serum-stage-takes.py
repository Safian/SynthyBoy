#!/usr/bin/env python3
# SynthyBoy - cumulative bus-off stage scores of factory cases on every take of a saved cohort run.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-stage-takes.py RUN_ROOT OUT_DIR CASE[,CASE...] [--manifest FILE] [--preset-root DIR] [--tier high] [--rescore-only] [--rack FXRackN] [--bus-on]

RUN_ROOT is a cohort run directory (for example the calibration directory of a saved run) with <tier>/take-N/<case>/native.tsv and result.json: the note script of every take (lead-in
notes and the phrase shifted by the preroll) and its length are read from there, so every take is captured and scored with exactly the notes of that take. For every case and take the
cumulative stage presets are written and captured with the FX bus outputs off (scripts/serum-stage-capture.sh), rescored with the current tree without the preroll (scripts/serum-stage-rescore.py
--skip) and the table is printed: one line per stage with spectrum / envelope / level / side-mid of each take (ours minus source, dB) and the worst take, then the change of the worst-take
spectrum and envelope against the previous stage. --rescore-only keeps the captures of an earlier call. Needs SERUM_ROOT (and SERUM_REFERENCE_RUNNER unless --rescore-only). Exit 0 / 1."""
import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def take_script(run_root, tier, take, case):
    d = run_root / tier / f"take-{take}" / case
    fields = (d / "native.tsv").read_text().rstrip("\n").split("\t")
    preroll = json.loads((d / "result.json").read_text()).get("preroll_frames", 0)
    return fields[2], float(fields[3]), preroll / 48000.0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("run_root", type=Path)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("cases")
    ap.add_argument("--manifest", type=Path, default=HERE.parent / "tools/preset-render/serum-factory-holdout.json")
    ap.add_argument("--preset-root", type=Path, default=None)
    ap.add_argument("--tier", default="high")
    ap.add_argument("--rescore-only", action="store_true")
    ap.add_argument("--rack", default="")
    ap.add_argument("--bus-on", action="store_true")
    a = ap.parse_args()
    root = a.preset_root or Path(os.environ["SERUM_ROOT"]) / "Presets/Factory"
    cases = {c["id"]: c for c in json.loads(a.manifest.read_text())["cases"]}
    for cid in a.cases.split(","):
        if cid not in cases:
            print(f"unknown case {cid}", file=sys.stderr)
            return 1
        preset = root / cases[cid]["preset"]
        table = {}
        order = []
        for take in (1, 2, 3):
            notes, duration, preroll = take_script(a.run_root, a.tier, take, cid)
            out = a.out_dir / cid / f"take-{take}"
            if not a.rescore_only:
                cmd = [str(HERE / "serum-stage-capture.sh"), str(preset), str(out), notes, str(duration)]
                if a.rack:
                    cmd += ["--rack", a.rack]
                if a.bus_on:
                    cmd += ["--bus-on"]
                r = subprocess.run(cmd, capture_output=True, text=True)
                if r.returncode != 0:
                    print(f"{cid} take {take}: capture failed: {r.stderr[-300:]}", file=sys.stderr)
                    return 1
            r = subprocess.run([sys.executable, str(HERE / "serum-stage-rescore.py"), str(out), "--tier", a.tier, "--skip", str(preroll)], capture_output=True, text=True)
            for line in r.stdout.splitlines():
                m = re.match(r"(\S+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s+([+-][\d.]+)\s+([+-][\d.]+)", line)
                if m:
                    name = re.sub(r"^up-to-", "", m.group(1))
                    if name not in table:
                        table[name] = {}
                        order.append(name)
                    table[name][take] = tuple(float(m.group(i)) for i in range(2, 6))
        print(f"== {cid} ({a.tier}, bus {'on' if a.bus_on else 'off'}, spectrum / envelope / level / side-mid per take, ours - source dB)")
        prev = None
        for name in order:
            cells, worst = [], [0.0, 0.0]
            for take in (1, 2, 3):
                v = table[name].get(take)
                cells.append("   -   " if v is None else f"{v[0]:5.2f} {v[1]:5.2f} {v[2]:+5.2f} {v[3]:+5.2f}")
                if v is not None:
                    worst = [max(worst[0], v[0]), max(worst[1], v[1])]
            step = "" if prev is None else f"  step {worst[0] - prev[0]:+.2f} {worst[1] - prev[1]:+.2f}"
            print(f"{name:26s} " + " | ".join(cells) + f" | worst {worst[0]:.2f} {worst[1]:.2f}{step}")
            prev = worst
    return 0


if __name__ == "__main__":
    sys.exit(main())
