#!/usr/bin/env python3
# SynthyBoy - write the corner arrays of a Bode cascade fit into core/fx-extra-b/bode_classic.h.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-bode-write-header.py FIT.txt [--delay SAMPLES] [--header core/fx-extra-b/bode_classic.h]

FIT.txt is the --cpp output of scripts/serum-bode-quadrature-fit.py --joint (the lines "in-phase:" and "quadrature:", each followed by one comma list of corners in Hz). The section counts, both
corner arrays and (with --delay) kInputDelay in the header are replaced. Safe to run twice. Exit 0; 1 on a bad file."""
import argparse
import re
import sys
from pathlib import Path


def wrap(values, indent="    ", width=190):
    lines, cur = [], indent
    for v in values:
        item = v + ","
        if len(cur) + len(item) + 1 > width and cur.strip():
            lines.append(cur.rstrip())
            cur = indent
        cur += item + " "
    lines.append(cur.rstrip().rstrip(",") + " };")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("fit")
    ap.add_argument("--delay", type=float, default=None)
    ap.add_argument("--header", default="core/fx-extra-b/bode_classic.h")
    a = ap.parse_args()
    try:
        lines = Path(a.fit).read_text().splitlines()
        ip = next(lines[i + 1] for i, l in enumerate(lines) if l.strip() == "in-phase:")
        qd = next(lines[i + 1] for i, l in enumerate(lines) if l.strip() == "quadrature:")
        ci, cq = [v.strip() for v in ip.split(",") if v.strip()], [v.strip() for v in qd.split(",") if v.strip()]
        text = Path(a.header).read_text()
    except (OSError, StopIteration) as e:
        print(f"bad input: {e}", file=sys.stderr)
        return 1
    text = re.sub(r"(kInPhaseSections = )\d+", rf"\g<1>{len(ci)}", text)
    text = re.sub(r"(kQuadratureSections = )\d+", rf"\g<1>{len(cq)}", text)
    text = re.sub(r"(kInPhaseCorners\[kInPhaseSections\] = \{\n)[^}]*\};", lambda m: m.group(1) + wrap(ci), text)
    text = re.sub(r"(kQuadratureCorners\[kQuadratureSections\] = \{\n)[^}]*\};", lambda m: m.group(1) + wrap(cq), text)
    if a.delay is not None:
        text = re.sub(r"(kInputDelay = )[-+0-9.eE]+;", rf"\g<1>{a.delay:.12g};", text)
    Path(a.header).write_text(text)
    print(f"{a.header}: {len(ci)} in-phase and {len(cq)} quadrature corners")
    return 0


if __name__ == "__main__":
    sys.exit(main())
