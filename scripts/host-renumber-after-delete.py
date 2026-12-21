#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-renumber-after-delete.py INDEX FILE... [--check] [--doc]
After the line of host index INDEX was deleted from shell-mpc/host_list.inc, every later host parameter moved up by one: this rewrites each `Parameter N` and numeric Q-Link of the FILEs
with N > INDEX to `Parameter N-1`. A `Parameter INDEX` that is still there is an error (delete its user first): nothing is written then. --check only reports.
--doc: the FILEs are docs/dsp-knowledge/host-parameters.md style tables instead: the row of INDEX is deleted, the later rows move up, and the total and the block count
(`The MPC host sees N parameters`, `Per block: ... native N`) go down by one. One summary line; exit 1 on an error or, with --check, when something would change."""
import argparse
import re
import sys
from pathlib import Path

from host_references import REFERENCE, without
GROUP = re.compile(r"^\| (\d+)(?:–(\d+))? \| ([^|]+) \|$")
ROW = re.compile(r"^\| (\d+) \| (.*?) \| (\w+) \|")


def renumber_doc(text, index):
    lines, block = [], None
    for line in text.split("\n"):
        group = GROUP.match(line)
        if group:
            first, last = int(group[1]), int(group[2] or group[1])
            if first == last == index:
                continue
            first -= int(index < first)
            last -= int(index <= last)
            label = str(first) if first == last else f"{first}–{last}"
            line = f"| {label} | {group[3]} |"
        row = ROW.match(line)
        if row and int(row.group(1)) == index:
            block = row.group(3)
            continue
        if row and int(row.group(1)) > index:
            line = f"| {int(row.group(1)) - 1} |" + line[row.end(1) + 2:]
        lines.append(line)
    if block is None:
        raise ValueError(f"no row of host index {index}")
    text = "\n".join(lines)
    text = re.sub(r"The MPC host sees (\d+) parameters", lambda m: f"The MPC host sees {int(m.group(1)) - 1} parameters", text, count=1)
    return re.sub(rf"({block} )(\d+)([.,])", lambda m: f"{m.group(1)}{int(m.group(2)) - 1}{m.group(3)}", text, count=1)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("index", type=int)
    parser.add_argument("files", nargs="+")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--doc", action="store_true")
    parser.add_argument("--count", action="store_true", help="count direct bindings only, never write files")
    args = parser.parse_args()
    if args.index < 0:
        parser.error("negative host index")
    results, remaining = {}, []
    for name in args.files:
        text = Path(name).read_text(encoding="utf-8")
        if args.count:
            remaining.extend(m.start() for m in REFERENCE.finditer(text) if int(m[1]) == args.index)
            continue
        if args.doc:
            results[name] = (text, renumber_doc(text, args.index))
            continue
        remaining += [f"{name}:{text.count(chr(10), 0, m.start()) + 1}" for m in REFERENCE.finditer(text) if int(m.group(1)) == args.index]
        if not remaining:
            results[name] = (text, without(text, args.index))
    if args.count:
        print(len(remaining))
        return 0
    if remaining:
        print(f"host-renumber: Parameter {args.index} is still used: {', '.join(remaining[:10])}")
        return 1
    changed = sum(1 for old, new in results.values() if old != new)
    if not args.check:
        for name, (old, new) in results.items():
            if old != new:
                Path(name).write_text(new, encoding="utf-8")
    print(f"host-renumber: {changed} of {len(results)} files {'would change' if args.check else 'rewritten'}")
    return 1 if args.check and changed else 0


if __name__ == "__main__":
    sys.exit(main())
