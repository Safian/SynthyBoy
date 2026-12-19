#!/usr/bin/env python3
# SynthyBoy - shift every host index in the skin files by a constant.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: scripts/skin-shift-host-index.py --by N [--apply] [FILE...]

Adds N to every `Parameter <number>` of the skin files (skin/*.json, or the FILEs given) and to every Q-Link number of skin/Q-Links.json.
Use it once after a line was inserted at the start of shell-mpc/host_list.inc (all later host indices moved by N), then run
`python3 scripts/sync-skin-from-components.py` so the generated parts are written by their builders again.
Without --apply it only prints what it would change. One summary line; exit 0."""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PATTERN = re.compile(r"(Parameter )(\d+)")


def shift_text(text, by):
    """The text with every `Parameter N` moved by `by`; also the number of replacements."""
    count = 0

    def move(match):
        nonlocal count
        count += 1
        return f"{match.group(1)}{int(match.group(2)) + by}"

    return PATTERN.sub(move, text), count


def shift_qlinks(text, by):
    """Q-Links.json: every integer value of a `Q-Link <n>` key moves by `by` (the layout of the file is kept by editing the text)."""
    count = 0

    def move(match):
        nonlocal count
        count += 1
        return f'{match.group(1)}{int(match.group(2)) + by}'

    return re.sub(r'("Q-Link \d+": )(\d+)', move, text), count


def main():
    parser = argparse.ArgumentParser(add_help=True)
    parser.add_argument("--by", type=int, required=True)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("files", nargs="*")
    args = parser.parse_args()
    files = [Path(f) for f in args.files] or sorted((ROOT / "skin").glob("*.json"))
    total = 0
    for path in files:
        text = path.read_text(encoding="utf-8")
        new, count = shift_qlinks(text, args.by) if path.name == "Q-Links.json" else shift_text(text, args.by)
        if path.suffix == ".json":
            json.loads(new)
        total += count
        if args.apply and count:
            path.write_text(new, encoding="utf-8")
    print(f"skin-shift-host-index: {total} host indices {'shifted' if args.apply else 'would shift'} by {args.by} in {len(files)} files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
