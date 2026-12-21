#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-list-lock.py check|update|release [--require-frozen] [--accept-removal] [--list FILE] [--lock FILE]
The host index of a parameter is its line number in shell-mpc/host_list.inc; saved projects, automation lanes and Q-Link maps store that index. shell-mpc/host_list.lock
records the entries in host order (the same text as the list, one per line) and is committed with every change of the list.
check: every entry of the lock must stand at the same index in the list (the list may only have grown at the end); exit 1 naming the first index that changed, and exit 1 when
  appended entries are not in the lock yet (run update). Packaging uses --require-frozen to reject a partial or missing release prefix.
update: appends the new entries to the lock. A changed or removed entry is refused unless --accept-removal is given: that rewrites the lock to the current list, which is only right
  when the entry left together with its last user and the skin was renumbered (docs/dsp-knowledge/host-parameters.md).
release: records in the lock (a `# released N` line) that its first N entries are released: from then on no command moves, removes or replaces one of them, not even
  `update --accept-removal` (the saved Q-Link assignments and automation lanes of the released version store those indices). Run it once, when the version that fixes the list is released
  (docs/RELEASE.md); later releases run it again to include the appended entries.
One summary line; exit 0 when the lock is current."""
import argparse
import re
import sys
from pathlib import Path

from host_references import host_entries

ROOT = Path(__file__).resolve().parents[1]
RELEASED = re.compile(r"^# released (\d+)$")


def read_entries(path):
    return [identity for _, _, identity in host_entries(path)]


def read_released(path):
    """The number of released entries recorded in the lock (0: none)."""
    count = None
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if line.lstrip().startswith("# released"):
            match = RELEASED.fullmatch(line)
            if count is not None or not match:
                raise ValueError("invalid or duplicate released prefix")
            count = int(match.group(1))
    return count or 0


def write_lock(path, entries, released):
    header = f"# released {released}\n" if released else ""
    Path(path).write_text(header + "".join(f"{entry}\n" for entry in entries), encoding="utf-8")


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
    parser.add_argument("command", choices=("check", "update", "release"))
    parser.add_argument("--require-frozen", action="store_true")
    parser.add_argument("--accept-removal", action="store_true")
    parser.add_argument("--list", default=str(ROOT / "shell-mpc/host_list.inc"))
    parser.add_argument("--lock", default=str(ROOT / "shell-mpc/host_list.lock"))
    args = parser.parse_args(argv)
    if args.require_frozen and args.command != "check":
        parser.error("--require-frozen only applies to check")
    lock_path = Path(args.lock)
    try:
        released = read_released(lock_path) if lock_path.exists() else 0
        current = read_entries(args.list)
        lock = read_entries(lock_path) if lock_path.exists() else []
    except (OSError, ValueError) as error:
        print(f"host-list-lock: {error}", file=sys.stderr)
        return 1
    if not current or len(set(current)) != len(current):
        print("host-list-lock: empty list or duplicate host identity", file=sys.stderr)
        return 1
    if released > len(lock):
        print("host-list-lock: released prefix exceeds lock length", file=sys.stderr)
        return 1
    diff = first_difference(lock, current)
    if diff and diff[0] < released:
        index, old, new = diff
        print(f"host-list-lock: host index {index} is released and changed: lock has `{old}`, list has `{new}`. A released index is never renumbered or pointed at another parameter; new parameters are appended.", file=sys.stderr)
        return 1
    if args.command == "release":
        if diff or len(current) != len(lock):
            print("host-list-lock: release needs a current lock: run `update` first.", file=sys.stderr)
            return 1
        write_lock(lock_path, current, len(current))
        print(f"host-list-lock: {len(current)} entries released")
        return 0
    if diff and not (args.command == "update" and args.accept_removal):
        index, old, new = diff
        print(f"host-list-lock: host index {index} changed: lock has `{old}`, list has `{new}`. Entries only move by an append at the end; a deliberate removal is `update --accept-removal`.", file=sys.stderr)
        return 1
    if args.command == "check":
        if len(current) > len(lock):
            print(f"host-list-lock: {len(current) - len(lock)} appended entries (from index {len(lock)}) are not in the lock: run `python3 scripts/host-list-lock.py update`.", file=sys.stderr)
            return 1
        if args.require_frozen and released != len(current):
            print(f"host-list-lock: only {released} of {len(current)} entries frozen for release", file=sys.stderr)
            return 1
        print(f"host-list-lock: ok, {len(lock)} entries, {released} released")
        return 0
    write_lock(lock_path, current, released)
    print(f"host-list-lock: lock has {len(current)} entries ({len(current) - len(lock)} more)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
