#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Turn lane-draw captures (scripts/serum-takes-draws.sh, the OUT_DIR/tN.json files) into rows of the start history table of core/engine/osc/classic_unison_opening.h.

Usage: scripts/serum-history-rows.py --family F --lanes L --lfos K [--voice] --osc N --unison U --cells R-1,C,L+1 --take N=FILE... --entry TAKE:NOTE=SERIAL:HISTORY...
  --lanes    the lane count of the context (the unison voices beyond the first of the enabled drawing oscillators), the second field of a row
  --lfos     the number of routed LFOs of the context (the third field of a row)
  --voice    print voice-level rows `{ family, lanes, lfos, serial, history, draw }` (kVoiceDraws) of the first cell instead of oscillator rows; give the captures of several oscillators as --take files: their circular mean is the draw
  --cells    the lane cells in rank order; `C` is the circular mean of the cells L+0 and R+0 that are present (the centre lane sits in both channels)
  --take     the lane JSON of take TAKE; several files of one take (captures at other detune or octave) are averaged as turns
  --entry    the draw row of note NOTE (0 based, in the order of the capture) of take TAKE belongs to the start SERIAL with the start history code HISTORY
  Prints one C++ initializer line per entry: `{ family, osc, unison, serial, history, { rank0, rank1, ... } }` and, on stderr, the spread between the captures of one entry
  (largest difference in turns of 65536). Exit 0; 1 on a missing cell.
"""
import argparse
import json
import math
import sys
from pathlib import Path


def circ_mean(values):
    x = sum(math.cos(2 * math.pi * v / 65536) for v in values)
    y = sum(math.sin(2 * math.pi * v / 65536) for v in values)
    return int(round(math.atan2(y, x) / (2 * math.pi) * 65536)) % 65536


def circ_spread(values):
    return max(min(abs(a - b), 65536 - abs(a - b)) for a in values for b in values)


def lane_value(cells, name):
    if name == "C":
        found = [cells[k] for k in ("L+0", "R+0") if k in cells]
        return circ_mean(found) if found else None
    return cells.get(name)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--family", type=int, required=True)
    ap.add_argument("--lanes", type=int, required=True)
    ap.add_argument("--lfos", type=int, required=True)
    ap.add_argument("--voice", action="store_true")
    ap.add_argument("--osc", type=int, required=True)
    ap.add_argument("--unison", type=int, required=True)
    ap.add_argument("--cells", required=True)
    ap.add_argument("--take", action="append", default=[], metavar="N=FILE")
    ap.add_argument("--entry", action="append", default=[], metavar="TAKE:NOTE=SERIAL:HISTORY")
    a = ap.parse_args()
    cells = a.cells.split(",")
    takes = {}
    for item in a.take:
        n, _, path = item.partition("=")
        takes.setdefault(int(n), []).append(json.loads(Path(path).read_text()))
    status = 0
    for item in a.entry:
        left, _, right = item.partition("=")
        take, _, note = left.partition(":")
        serial, _, history = right.partition(":")
        row, worst = [], 0
        for name in cells:
            values = [lane_value(cap[int(note)]["cells"], name) for cap in takes[int(take)]]
            values = [v for v in values if v is not None]
            if not values:
                print(f"missing cell {name} in take {take} note {note}", file=sys.stderr)
                status = 1
                row.append(0)
                continue
            row.append(circ_mean(values))
            worst = max(worst, circ_spread(values))
        if a.voice:
            print(f"    {{ {a.family}, {a.lanes}, {a.lfos}, {serial}, {history}u, {row[0]} }}, // take {take} note {note}", file=sys.stdout)
        else:
            print(f"    {{ {a.family}, {a.lanes}, {a.lfos}, {a.osc}, {a.unison}, {serial}, {history}u, {{ {', '.join(str(v) for v in row)} }} }}, // take {take} note {note}", file=sys.stdout)
        print(f"take {take} note {note} serial {serial} history {history}: spread {worst}", file=sys.stderr)
    return status


if __name__ == "__main__":
    sys.exit(main())
