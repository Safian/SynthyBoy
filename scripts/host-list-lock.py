#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-list-lock.py check|renumber|release|drop [--require-frozen] [--list FILE] [--lock FILE] [--skin FILE...] [--lost-as N] [BASE OFFSET...]
The host index of a parameter is its line number in shell-mpc/host_list.inc; the skin, the Q-Link maps, saved projects and automation lanes store that index.
shell-mpc/host_list.lock records the entries in host order (the same text as the list, one per line) and is committed with every change of the list.
check: the lock and the list are the same; exit 1 naming the first index that differs. --require-frozen (packaging from version 1.0 on) also asks for a complete release prefix.
renumber: after ANY edit of the list (added, removed, moved entries): rewrites every `Parameter N` and numeric Q-Link of the --skin files (default skin/*.json) from the order of the
  lock to the order of the list and then writes the lock. An entry that left the list and is still bound stops the run before anything is written.
drop BASE OFFSET...: constants leave the C++ enum behind the entries `HOST_NATIVE (BASE + n)`: removes the entries at the OFFSETs from the list and moves the later offsets down, in the list and in the lock
(where a removed entry keeps a placeholder, so renumber still sees it). Then renumber --lost-as N turns skin bindings of removed entries into `Parameter N`, to be replaced by the following skin sync.
release: run once, for version 1.0 (docs/RELEASE.md): records a `# released N` line. From then on the first N entries are never moved, removed or replaced, and new ones are appended;
  later releases run it again to include them.
One summary line; exit 0 when the lock is current."""
import argparse
import re
import sys
from pathlib import Path

from host_references import REFERENCE, host_entries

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


def drop(path, base, offsets, removed_as):
    """Shift the entries `BASE + n` after the dropped offsets; a dropped entry is deleted, or renamed to `removed_as + n`."""
    pattern = re.compile(rf"HOST_NATIVE \({re.escape(base)}(?: \+ ([0-9]+))?\)")
    lines = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        match = pattern.match(line)
        if match:
            offset = int(match[1] or 0)
            if offset in offsets:
                if removed_as:
                    lines.append(f"HOST_NATIVE ({removed_as} + {offset})")
                continue
            new = offset - sum(o < offset for o in offsets)
            line = f"HOST_NATIVE ({base}{f' + {new}' if new else ''})" + line[match.end():]
        lines.append(line)
    Path(path).write_text("".join(f"{line}\n" for line in lines), encoding="utf-8")


def renumber(files, lock, current, lost_as=None):
    """Rewrite the host indices of the files from the order of `lock` to the order of `current`; returns the number of changed files."""
    place = {entry: index for index, entry in enumerate(current)}
    lost, texts = [], {}
    for path in files:
        text = path.read_text(encoding="utf-8")

        def move(match):
            index = int(match[1])
            entry = lock[index] if index < len(lock) else None
            if entry not in place:
                if lost_as is not None:
                    return match[0][:-len(match[1])] + str(lost_as)
                lost.append(f"{path.name}: Parameter {index} ({entry or 'beyond the list'})")
                return match[0]
            return match[0][:-len(match[1])] + str(place[entry])

        texts[path] = (text, REFERENCE.sub(move, text))
    if lost:
        raise ValueError(f"{len(lost)} binding(s) of entries that left the list: " + "; ".join(sorted(set(lost))[:10]))
    changed = [path for path, (old, new) in texts.items() if old != new]
    for path in changed:
        path.write_text(texts[path][1], encoding="utf-8")
    return len(changed)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("check", "renumber", "release", "drop"))
    parser.add_argument("slots", nargs="*", help="drop: BASE OFFSET...")
    parser.add_argument("--lost-as", type=int, help="renumber: number given to bindings of removed entries")
    parser.add_argument("--require-frozen", action="store_true")
    parser.add_argument("--list", default=str(ROOT / "shell-mpc/host_list.inc"))
    parser.add_argument("--lock", default=str(ROOT / "shell-mpc/host_list.lock"))
    parser.add_argument("--skin", nargs="+", default=[], help="files of renumber (default: skin/*.json)")
    args = parser.parse_args(argv)
    if args.require_frozen and args.command != "check":
        parser.error("--require-frozen only applies to check")
    lock_path = Path(args.lock)
    if args.command == "drop":
        if len(args.slots) < 2:
            parser.error("drop needs BASE OFFSET...")
        base, offsets = args.slots[0], {int(o) for o in args.slots[1:]}
        drop(args.list, base, offsets, None)
        drop(lock_path, base, offsets, f"kDropped{base}")
        print(f"host-list-lock: {len(offsets)} entries of {base} dropped")
        return 0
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
            print("host-list-lock: release needs a current lock: run `renumber` first.", file=sys.stderr)
            return 1
        write_lock(lock_path, current, len(current))
        print(f"host-list-lock: {len(current)} entries released")
        return 0
    if args.command == "check":
        if diff or len(current) != len(lock):
            index, old, new = diff or (len(lock), "(missing)", current[len(lock)])
            print(f"host-list-lock: host index {index} changed: lock has `{old}`, list has `{new}`. Run `python3 scripts/host-list-lock.py renumber`.", file=sys.stderr)
            return 1
        if args.require_frozen and released != len(current):
            print(f"host-list-lock: only {released} of {len(current)} entries frozen for release", file=sys.stderr)
            return 1
        print(f"host-list-lock: ok, {len(lock)} entries, {released} released")
        return 0
    files = [Path(name) for name in args.skin] or sorted((ROOT / "skin").glob("*.json"))
    try:
        changed = renumber(files, lock, current, args.lost_as)
    except ValueError as error:
        print(f"host-list-lock: {error}", file=sys.stderr)
        return 1
    write_lock(lock_path, current, released)
    print(f"host-list-lock: {len(current)} entries ({len(set(current) - set(lock))} new, {len(set(lock) - set(current))} removed), {changed} file(s) renumbered")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
