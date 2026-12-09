#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Sweeps the gap between a release and the next note start and reads which start draw the reference takes (detached or over a tail).

Usage: scripts/serum-start-tail-sweep.py OUT_DIR --base PRESET --release S[,S..] --gaps G[,G..] [--notes N] [--note-length L] [--unison U] [--osc O] [--mono 0|1] [--poly P] [--lane-args "ARGS"]
  For every release time S (seconds, amplitude envelope) and every gap G (seconds from the end of a note to the start of the next one) it plays N notes (default 4, keys
  alternating 60 / 67, length L default 0.3) through scripts/serum-lane-draws.py (isolated sine oscillator, RandomPhase 100 against 0) and prints one line per setup:
  `release gap  d1 d2 ..` with the rank 0 draw (Q0.16 turns) of notes 1 .. N-1. The reference gap (3 s, the previous note is long gone) is run for the same
  setup; a draw equal to it (within --tol, default 400) is marked `D` (detached row), any other `T`. Exit 0; 1 on a failed capture.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def run(a, release, gap):
    tag = f"r{-1 if release is None else int(round(release * 1000))}g{int(round(gap * 1000))}"
    notes, t = [], 0.1
    for i in range(a.notes):
        notes.append(f"{60 if i % 2 == 0 else 67}:100:{t:.3f}:{a.note_length}")
        t += a.note_length + gap
    out = a.out_dir / tag
    js = out / "rows.json"
    if not js.exists():
        cmd = [sys.executable, str(HERE / "serum-lane-draws.py"), str(out), "--base", str(a.base), "--osc", str(a.osc), "--unison", str(a.unison),
               "--notes", ",".join(notes), "--length", f"{t + 0.5:.2f}", "--json", str(js), "--window", "0.2"]
        if release is not None:
            cmd += ["--release", str(release)]
        cmd += a.lane_args.split()
        if a.mono is not None:
            cmd += ["--mono", str(a.mono)]
        if a.poly is not None:
            cmd += ["--poly", str(a.poly)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stderr[-400:], file=sys.stderr)
            sys.exit(1)
    rows = json.loads(js.read_text())
    return [sorted(row["cells"].items())[0][1] for row in rows]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--release", default="", help="release times of the amplitude envelope; empty keeps the one of the preset")
    ap.add_argument("--gaps", required=True)
    ap.add_argument("--notes", type=int, default=4)
    ap.add_argument("--note-length", type=float, default=0.3)
    ap.add_argument("--unison", type=int, default=1)
    ap.add_argument("--osc", type=int, default=0)
    ap.add_argument("--mono", type=int, choices=(0, 1), default=None)
    ap.add_argument("--poly", type=int, default=None)
    ap.add_argument("--lane-args", default="", help="further arguments of serum-lane-draws.py (for example --raw --solo --separate-lanes: the base preset is kept as it is)")
    ap.add_argument("--tol", type=int, default=400)
    a = ap.parse_args()
    for rel in ([float(x) for x in a.release.split(",")] if a.release else [None]):
        ref = run(a, rel, 3.0)
        print(f"{rel or 0:6.3f} {3.0:5.2f}  " + " ".join(f"{v:5d}" for v in ref[1:]) + "   (control)")
        for gap in (float(x) for x in a.gaps.split(",")):
            d = run(a, rel, gap)
            kinds = ["D" if min((v - r) % 65536, (r - v) % 65536) <= a.tol else "T" for v, r in zip(d, ref)]
            print(f"{rel or 0:6.3f} {gap:5.2f}  " + " ".join(f"{v:5d}" for v in d[1:]) + "   " + "".join(kinds[1:]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
