#!/usr/bin/env python3
# SynthyBoy - one-time rewrite of the stored modulation destination numbers (modNN.destination) of the .sbpreset files.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: renumber-mod-destinations.py --params docs/params.json --removed KEY[,KEY...] --presets DIR [--apply]

The destination numbers of the old table were: the modulatable keys in table order with later additions appended (docs/params.json "modDestinations").
The new numbers are the plain table order: every key with a non zero "modulatable" in docs/params.json ("params", which is in table order), minus the removed keys.
Each modNN.destination in every .sbpreset under DIR is rewritten old number -> key -> new number (a removed key is an error: no silent loss).
The number of destinations after the change is printed. Without --apply nothing is written. Safe to run twice only when the files are the old ones (check the printed count)."""
import argparse
import json
import re
import sys
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--params", required=True, help="the OLD docs/params.json")
    ap.add_argument("--removed", default="", help="comma separated keys that leave the table")
    ap.add_argument("--presets", required=True, help="directory searched for *.sbpreset")
    ap.add_argument("--apply", action="store_true")
    args = ap.parse_args()

    doc = json.loads(Path(args.params).read_text())
    removed = {k for k in args.removed.split(",") if k}
    old_key_of = {d["choice"]: d["key"] for d in doc["modDestinations"]}
    new_choice_of: dict[str, int] = {}
    for p in doc["params"]:
        if p["key"] in removed or not p.get("modulatable"):
            continue
        new_choice_of[p["key"]] = len(new_choice_of) + 1
    if len(old_key_of) != sum(1 for p in doc["params"] if p.get("modulatable")):
        print("params.json is inconsistent: modDestinations and the modulatable flags differ", file=sys.stderr)
        return 1

    pattern = re.compile(r'("mod\d\d\.destination":)(\d+)(?=[,}])')
    changed = files = 0
    for path in sorted(Path(args.presets).rglob("*.sbpreset")):
        text = path.read_text()
        bad: list[str] = []

        def sub(m: "re.Match[str]") -> str:
            old = int(m.group(2))
            if old == 0:
                return m.group(0)
            key = old_key_of.get(old)
            if key is None or key not in new_choice_of:
                bad.append(f"{m.group(1)}{old} -> {key}")
                return m.group(0)
            return f"{m.group(1)}{new_choice_of[key]}"

        new_text = pattern.sub(sub, text)
        if bad:
            print(f"{path}: destination of a removed or unknown key: {bad}", file=sys.stderr)
            return 1
        files += 1
        if new_text != text:
            changed += 1
            if args.apply:
                path.write_text(new_text)
    print(f"{changed}/{files} presets {'rewritten' if args.apply else 'would change'}; destinations after the change: {len(new_choice_of)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
