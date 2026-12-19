#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-renumber-verify.py OLD_DIR NEW_DIR [INDEX...]
Checks a renumbered skin after a merge: the host indexes INDEX... left shell-mpc/host_list.inc between the skin files of OLD_DIR and the same-named files of NEW_DIR.
For every file the `Parameter N` numbers of OLD_DIR, moved up by the count of deleted indexes below N, are compared as a counted set with those of NEW_DIR; a deleted
INDEX itself is dropped from the old side. A number that is on one side only is printed with its count (`file: N old x new y`): either a real change of the file's
bindings or a line the merge left at its old number. One summary line; exit 1 when a file differs."""
import argparse
import collections
import re
import sys
from pathlib import Path

PATTERN = re.compile(r"\bParameter (\d+)\b")


def counted(path, deleted=()):
    numbers = collections.Counter()
    for match in PATTERN.finditer(path.read_text(encoding="utf-8")):
        n = int(match.group(1))
        if n in deleted:
            continue
        numbers[n - sum(1 for d in deleted if d < n)] += 1
    return numbers


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("old_dir", type=Path)
    parser.add_argument("new_dir", type=Path)
    parser.add_argument("index", type=int, nargs="*")
    args = parser.parse_args()
    deleted, differing, files = set(args.index), 0, sorted(args.old_dir.glob("*.json"))
    for old in files:
        new = args.new_dir / old.name
        if not new.exists():
            print(f"{old.name}: missing in {args.new_dir}")
            differing += 1
            continue
        before, after = counted(old, deleted), counted(new)
        lines = [f"{old.name}: {n} old x{before[n]} new x{after[n]}" for n in sorted(set(before) | set(after)) if before[n] != after[n]]
        if lines:
            differing += 1
            print("\n".join(lines))
    print(f"host-renumber-verify: {len(files)} files, {differing} differ")
    return 1 if differing else 0


if __name__ == "__main__":
    sys.exit(main())
