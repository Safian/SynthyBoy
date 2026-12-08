#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-tab-nodes.py [--skin-dir DIR] [--tabs NAME...] [--defs KEY...] [--children KEY...]
Expanded component count per tab of skin/TUI.json (the count of the page-loading rule: `repeats` multiplies, a definition costs 1 + its children).
--tabs: only these tab names (default: every tab). --defs: also the expanded cost of each named local definition. --children: the expanded cost of each child part of the named definitions. Read only; exit 0."""
import argparse
import json
from pathlib import Path


def definitions(skin_dir):
    out = {}
    for path in sorted(skin_dir.glob("defs_*.json")):
        for entry in json.loads(path.read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]:
            out[entry["key"]] = entry["value"]
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skin-dir", default=str(Path(__file__).resolve().parent.parent / "skin"))
    parser.add_argument("--tabs", nargs="*")
    parser.add_argument("--defs", nargs="*", default=[])
    parser.add_argument("--children", nargs="*", default=[])
    args = parser.parse_args()
    skin_dir = Path(args.skin_dir)
    defs = definitions(skin_dir)

    def count(comp):
        data = comp["componentData"]
        repeats = data.get("repeats", 1)
        kind = data["type"]
        if kind in defs:
            return repeats * (1 + defs[kind].get("repeats", 1) * sum(count(c) for c in defs[kind].get("componentsData", [])))
        return repeats

    tui = json.loads((skin_dir / "TUI.json").read_text(encoding="utf-8"))
    for tab in tui["pageData"]["tabs"]:
        if args.tabs and tab["tabName"] not in args.tabs:
            continue
        print(f"{tab['tabName']}: {sum(count(c) for c in tab['componentDefinition']['componentsData'])}")
    for key in args.defs:
        print(f"definition {key}: {1 + defs[key].get('repeats', 1) * sum(count(c) for c in defs[key].get('componentsData', []))}")

    for key in args.children:
        for child in defs[key].get("componentsData", []):
            data = child["componentData"]
            print(f"{key} > {data['name']} ({data['type']}, repeats {data.get('repeats', 1)}): {count(child)}")


if __name__ == "__main__":
    main()
