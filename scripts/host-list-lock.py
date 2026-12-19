#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-list-lock.py check|update [--accept-removal] [--list FILE] [--lock FILE]
The host index of a parameter is its line number in shell-mpc/host_list.inc; saved projects, automation lanes and Q-Link maps store that index. shell-mpc/host_list.lock
records the entries in host order (the same text as the list, one per line) and is committed with every change of the list.
check: every entry of the lock must stand at the same index in the list (the list may only have grown at the end); exit 1 naming the first index that changed, and exit 1 when
  appended entries are not in the lock yet (run update).
update: appends the new entries to the lock. A changed or removed entry is refused unless --accept-removal is given: that rewrites the lock to the current list, which is only right
  when the entry left together with its last user and the skin was renumbered (docs/dsp-knowledge/host-parameters.md).
One summary line; exit 0 when the lock is current."""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENTRY = re.compile(r"^HOST_[A-Z]+ ")


def read_entries(path):
    return [line.rstrip() for line in Path(path).read_text(encoding="utf-8").splitlines() if ENTRY.match(line)]


def first_difference(lock, current):
    """The first index where the lock and the list differ inside the lock's length, else None."""
    for index, entry in enumerate(lock):
        if index >= len(current):
            return index, entry, "(missing)"
        if current[index] != entry:
            return index, entry, current[index]
    return None


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("check", "update"))
    parser.add_argument("--accept-removal", action="store_true")
    parser.add_argument("--list", default=str(ROOT / "shell-mpc/host_list.inc"))
    parser.add_argument("--lock", default=str(ROOT / "shell-mpc/host_list.lock"))
    args = parser.parse_args(argv)
    current = read_entries(args.list)
    lock_path = Path(args.lock)
    lock = read_entries(lock_path) if lock_path.exists() else []
    diff = first_difference(lock, current)
    if diff and not (args.command == "update" and args.accept_removal):
        index, old, new = diff
        print(f"host-list-lock: host index {index} changed: lock has `{old}`, list has `{new}`. Entries only move by an append at the end; a deliberate removal is `update --accept-removal`.", file=sys.stderr)
        return 1
    if args.command == "check":
        if len(current) > len(lock):
            print(f"host-list-lock: {len(current) - len(lock)} appended entries (from index {len(lock)}) are not in the lock: run `python3 scripts/host-list-lock.py update`.", file=sys.stderr)
            return 1
        print(f"host-list-lock: ok, {len(lock)} entries")
        return 0
    lock_path.write_text("".join(f"{entry}\n" for entry in current), encoding="utf-8")
    print(f"host-list-lock: lock has {len(current)} entries ({len(current) - len(lock)} more)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
