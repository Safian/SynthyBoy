#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Records and aligns the shared random-phase stream of the reference instrument, one oscillator voice per note.

Usage: scripts/serum-draw-stream.py capture OUT_DIR VALUES_FILE --count N [--spacing S] [--note-length L] [--key K] [--window W] [--cell L+1] [--unison U] [--osc O] [lane-draws options ...]
       scripts/serum-draw-stream.py align REF_FILE OTHER_FILE [--tol T] [--max-stride M] [--min-hits H]
  capture: N detached notes (key K, default 60, SPACING seconds apart, default 0.35, length L, default 0.2) on one isolated sine oscillator (scripts/serum-lane-draws.py,
  everything after the named options goes to it: --base, --mono, --poly, --routed-lfos ...); writes the first lane of every note as one Q0.16 turn per line.
  align: finds the offset and stride with which OTHER[i] equals REF[offset + stride * i] within T turns (default 120, the extraction error) for the most
  notes; prints the best candidates (offset, stride, hits of N). Exit 0; 1 when no candidate reaches --min-hits (default 6).
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def capture(a, extra):
    notes = ",".join(f"{a.key}:100:{0.1 + i * a.spacing:.3f}:{a.note_length}" for i in range(a.count))
    length = 0.1 + a.count * a.spacing + 0.5
    cmd = [sys.executable, str(HERE / "serum-lane-draws.py"), str(a.out_dir), "--unison", str(a.unison), "--osc", str(a.osc), "--notes", notes,
           "--length", f"{length:.2f}", "--window", str(a.window), *extra]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stderr[-400:], file=sys.stderr)
        return 1
    vals = []
    for line in r.stdout.splitlines():
        cells = re.findall(r"([LR][+-]\d+)=\s*(\d+)", line)
        if a.cell:
            cells = [c for c in cells if c[0] == a.cell]
        if not cells:
            print(f"no lane in: {line}", file=sys.stderr)
            return 1
        vals.append(cells[0][1])
    Path(a.values_file).write_text("\n".join(vals) + "\n")
    print(f"{len(vals)} draws -> {a.values_file}")
    return 0


def dist(x, y):
    d = abs(x - y) % 65536
    return min(d, 65536 - d)


def align(a):
    ref = [int(x) for x in Path(a.ref_file).read_text().split()]
    oth = [int(x) for x in Path(a.other_file).read_text().split()]
    best = []
    for stride in range(1, a.max_stride + 1):
        for off in range(0, len(ref)):
            hits = 0
            for i, v in enumerate(oth):
                j = off + stride * i
                if j >= len(ref):
                    break
                if dist(v, ref[j]) <= a.tol:
                    hits += 1
            best.append((hits, off, stride))
    best.sort(reverse=True)
    for hits, off, stride in best[:5]:
        print(f"offset {off} stride {stride}: {hits} of {len(oth)}")
    return 0 if best and best[0][0] >= a.min_hits else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("capture")
    c.add_argument("out_dir", type=Path)
    c.add_argument("values_file")
    c.add_argument("--count", type=int, required=True)
    c.add_argument("--spacing", type=float, default=0.35)
    c.add_argument("--note-length", type=float, default=0.2)
    c.add_argument("--key", type=int, default=60)
    c.add_argument("--window", type=float, default=0.34)
    c.add_argument("--cell", default="", help="the lane cell to record, e.g. L+1 or R-1 (default: the first one of the note)")
    c.add_argument("--unison", type=int, default=1)
    c.add_argument("--osc", type=int, default=0)
    g = sub.add_parser("align")
    g.add_argument("ref_file")
    g.add_argument("other_file")
    g.add_argument("--tol", type=int, default=120)
    g.add_argument("--max-stride", type=int, default=6)
    g.add_argument("--min-hits", type=int, default=6)
    a, extra = ap.parse_known_args()
    return capture(a, extra) if a.cmd == "capture" else align(a)


if __name__ == "__main__":
    sys.exit(main())
