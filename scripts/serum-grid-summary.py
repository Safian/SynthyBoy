#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Summarise the output of scripts/serum-phaser-drive-grid.sh files: the error of every driven cell against the Drive 0 cell of its (reso, volume) row.

Usage: scripts/serum-grid-summary.py [--by-drive] FILE...
  Per file: the largest and the rms level step against the Drive 0 cell (dB), the largest and mean spectrum score of the driven cells, the largest side/mid step.
  --by-drive: one line per file and Drive value with the rms level step, the mean level step and the mean spectrum score of that Drive's cells.
  Exit 0.
"""
import math
import re
import sys

LINE = re.compile(r"reso (\S+) vol (\S+) drive (\S+): (\S+) (\S+) (\S+) (\S+)")


def main() -> int:
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    by_drive = args[0] == "--by-drive"
    if by_drive:
        args = args[1:]
    for path in args:
        base, cells = {}, []
        for line in open(path):
            m = LINE.match(line)
            if not m:
                continue
            reso, vol, drive = m.group(1), m.group(2), float(m.group(3))
            lvl, spec, env, sm = (float(m.group(i)) for i in range(4, 8))
            if drive == 0:
                base[(reso, vol)] = (lvl, sm)
            else:
                cells.append((reso, vol, drive, lvl, spec, env, sm))
        if by_drive:
            for drive in sorted({c[2] for c in cells}):
                rows = [c for c in cells if c[2] == drive]
                steps = [c[3] - base[(c[0], c[1])][0] for c in rows]
                print(f"{path.rsplit('/', 1)[-1]} drive {drive:g}: level step rms {math.sqrt(sum(s * s for s in steps) / len(steps)):.2f} mean {sum(steps) / len(steps):+.2f}  spec mean {sum(c[4] for c in rows) / len(rows):.2f}")
            continue
        steps = [c[3] - base[(c[0], c[1])][0] for c in cells]
        sms = [c[6] - base[(c[0], c[1])][1] for c in cells]
        specs = [c[4] for c in cells]
        print(f"{path}: level step max {max(map(abs, steps)):.2f} rms {math.sqrt(sum(s * s for s in steps) / len(steps)):.2f}  spec max {max(specs):.2f} mean {sum(specs) / len(specs):.2f}  side/mid step max {max(map(abs, sms)):.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
