#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-handle-shift.py BASE [--removed N]... [--name-fmt FMT --name-start S] FILE... [--check]
A handle of the native block BASE (e.g. kLfoEditor) that had NO host list entry left the enum or table, so every later handle of the block moved down by one: this rewrites each
`BASE + n` of the FILEs (shell-mpc/host_list.inc, host_list.lock, docs/dsp-knowledge/host-parameters.md) to `BASE + (n - the number of removed offsets below n)`. The host index of
nothing changes (no list line is deleted), so the skin keeps its `Parameter N`. A `BASE + n` with n in --removed is an error (that handle is still on the list): nothing is written then.
--name-fmt / --name-start: in a host-parameters.md table row whose entry is `BASE + n` the name column becomes FMT.format(n=new_n + S) (the slot numbers of "Choice List <slot>").
One summary line; exit 1 on an error or, with --check, when something would change."""
import argparse
import re
import sys
from pathlib import Path


def shift(text, base, removed, fmt, start):
    pattern = re.compile(rf"\b{re.escape(base)}(?: \+ (\d+))?(?![\w])")
    errors = []

    def new_offset(old):
        if old in removed:
            errors.append(old)
            return old
        return old - sum(1 for r in removed if r < old)

    def replace(match):
        old = int(match.group(1)) if match.group(1) is not None else 0
        new = new_offset(old)
        return base if new == 0 else f"{base} + {new}"

    out = []
    for line in text.split("\n"):
        row = re.match(r"^(\| \d+ \| )(.*?)( \| native \| .*\| `)(.*?)(` \|)$", line)
        if row and re.search(rf"\b{re.escape(base)}\b", row.group(4)):
            entry = pattern.sub(replace, row.group(4))
            name = row.group(2)
            if fmt:
                m = re.search(rf"\b{re.escape(base)}(?: \+ (\d+))?$", entry)
                if m:
                    name = fmt.format(n=(int(m.group(1)) if m.group(1) else 0) + start)
            line = row.group(1) + name + row.group(3) + entry + row.group(5)
        else:
            line = pattern.sub(replace, line)
        out.append(line)
    return "\n".join(out), errors


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base")
    parser.add_argument("--removed", type=int, action="append", default=[])
    parser.add_argument("--name-fmt")
    parser.add_argument("--name-start", type=int, default=0)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("files", nargs="+")
    args = parser.parse_args()
    results, failures = {}, []
    for name in args.files:
        text = Path(name).read_text(encoding="utf-8")
        new, errors = shift(text, args.base, set(args.removed), args.name_fmt, args.name_start)
        failures += [f"{name}: {args.base} + {e}" for e in errors]
        results[name] = (text, new)
    if failures:
        print(f"host-handle-shift: still on the list: {', '.join(failures[:10])}")
        return 1
    changed = sum(1 for old, new in results.values() if old != new)
    if not args.check:
        for name, (old, new) in results.items():
            Path(name).write_text(new, encoding="utf-8")
    print(f"host-handle-shift: {changed} of {len(results)} files {'would change' if args.check else 'rewritten'}")
    return 1 if args.check and changed else 0


if __name__ == "__main__":
    sys.exit(main())
