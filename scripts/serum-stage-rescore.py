#!/usr/bin/env python3
# SynthyBoy - rescore the cumulative stage captures of a case with the current tree, using the note script stored in the capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-stage-rescore.py DIR [--tier high|low] [--only TEXT] [--skip SECONDS]

DIR holds the cumulative stage presets (`serum-fx-probe.py stages`) and ref/<name>.wav with ref/<name>.json (the captures of the source). The note script and the length of
the first capture json are passed to `serum-fx-probe.py rescore`, which imports, renders and scores every stage; one line per stage is printed (spectrum, envelope, level,
side/mid) followed by the change of each stage against the previous one. Needs SERUM_ROOT and the built importer and renderer of build-dev. Exit 0; 1 without a capture."""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description="rescore cumulative stage captures with the note script of the capture")
    ap.add_argument("dir", type=Path)
    ap.add_argument("--tier", default="high", choices=["low", "medium", "high"])
    ap.add_argument("--only", default="")
    ap.add_argument("--skip", type=float, default=0.0, help="seconds cut from the start of both captures (the lead-in of a take)")
    a = ap.parse_args()
    jsons = sorted((a.dir / "ref").glob("*.json"))
    if not jsons:
        print(f"no capture json in {a.dir / 'ref'}", file=sys.stderr)
        return 1
    meta = json.loads(jsons[0].read_text())
    notes = ",".join(f"{n['note']}:{n['velocity']}:{n['start']}:{n['hold']}" for n in meta["noteScript"])
    probe = Path(__file__).with_name("serum-fx-probe.py")
    cmd = [sys.executable, str(probe), "rescore", str(a.dir), "--notes", notes, "--duration", str(meta["length"]), "--tier", a.tier]
    if a.only:
        cmd += ["--only", a.only]
    if a.skip:
        cmd += ["--skip", str(a.skip)]
    res = subprocess.run(cmd, capture_output=True, text=True)
    sys.stderr.write(res.stderr)
    rows = []
    for line in res.stdout.splitlines():
        m = re.match(r"(\S+)\s+spec\s+(\S+) env\s+(\S+) level\s+(\S+) s/m\s+(\S+)", line)
        if m:
            rows.append((m.group(1), *[float(m.group(i)) for i in range(2, 6)]))
    prev = None
    for name, s, e, lv, sm in rows:
        delta = "" if prev is None else f"   stage change spec {s - prev[0]:+.2f} env {e - prev[1]:+.2f} level {lv - prev[2]:+.2f} s/m {sm - prev[3]:+.2f}"
        print(f"{name:34s} {s:6.2f} {e:6.2f} {lv:+6.2f} {sm:+6.2f}{delta}")
        prev = (s, e, lv, sm)
    return 0 if rows else 1


if __name__ == "__main__":
    sys.exit(main())
