#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List the skin definitions (and tabs) that name a picture.

usage: skin-picture-users.py PATTERN [--skin DIR] [--paths]
  PATTERN     a regular expression matched against the picture file names (e.g. '^play_sub_')
  --skin DIR  the skin folder (default: skin)
  --paths     also print where inside the definition the picture is named (the component names down to it)

Reads skin/TUI.json and its skin/defs_*.json files. One line per definition or tab: file, key, the pictures it names (with counts).
Exit 0; prints "no user" when nothing names a matching picture."""
import argparse
import collections
import json
import re
import sys
from pathlib import Path


def pairs(items):
    return items   # keep every key, the skin JSON repeats `version`


def walk(node, trail, pattern, found):
    if isinstance(node, list) and node and isinstance(node[0], tuple):
        name = next((v for k, v in node if k == "name" and isinstance(v, str)), None)
        for key, value in node:
            if isinstance(value, str) and value.lower().endswith(".png") and pattern.search(value):
                found.append((value, " / ".join(trail)))
            else:
                walk(value, trail, pattern, found)
    elif isinstance(node, list):
        for value in node:
            label = None
            if isinstance(value, list) and value and isinstance(value[0], tuple):
                data = dict(value).get("componentData")
                if isinstance(data, list):
                    label = dict(data).get("name")
            walk(value, trail + [label] if label else trail, pattern, found)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pattern")
    ap.add_argument("--skin", default="skin")
    ap.add_argument("--paths", action="store_true")
    args = ap.parse_args()
    pattern = re.compile(args.pattern)
    rows = []
    for path in sorted(Path(args.skin).glob("*.json")):
        document = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=pairs)
        top = dict(document)
        page = dict(top["pageData"]) if "pageData" in top else top
        definitions = dict(page.get("componentDefinitions", []))
        for item in definitions.get("localComponentDefinitions", []):
            item = dict(item)
            found = []
            walk(item["value"], [], pattern, found)
            if found:
                rows.append((path.name, item["key"], found))
        for tab in page.get("tabs", []):
            tab = dict(tab)
            found = []
            walk(tab.get("componentDefinition", []), [], pattern, found)
            if found:
                rows.append((path.name, "tab " + tab["tabName"], found))
    for file, key, found in rows:
        counts = collections.Counter(name for name, _ in found)
        print(f"{file}  {key}  " + ", ".join(f"{name} x{count}" for name, count in sorted(counts.items())))
        if args.paths:
            for name, trail in found:
                print(f"    {name}  at {trail}")
    if not rows:
        print("no user")
    return 0


if __name__ == "__main__":
    sys.exit(main())
