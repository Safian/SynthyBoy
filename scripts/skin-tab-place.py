#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-tab-place.py TAB [--file skin/TUI.json] [--set "NAME=X Y W H"]... [--shift "REGEX=DX DY"]... [--retype "OLD=NEW"]... [--remove NAME]... [--single NAME]...
       [--rename "OLD=NEW"]... [--gates "NAME=GATE;GATE"]... [--remap "NAME=KEY:VALUE;KEY:VALUE"]... [--before "NAME=OTHER"]... [--list [REGEX]]
Edits the instances placed directly in the tab TAB of the skin file (default skin/TUI.json; hand-kept tabs only): --set gives every instance called NAME new bounds
(a field may be `=` to keep it, e.g. "= = 150 168"), --shift moves every instance whose name matches REGEX by DX DY, --retype changes the component type OLD of every
instance to NEW, --remove takes the instance NAME out, --single NAME keeps only the first of the instances called NAME, --gates gives the instance NAME its list of gates (additionalInvalidatingHandles), --remap sets the named
keys of its handle remapping (other keys stay), --rename gives the instance OLD the name NEW (applied last), --before puts the instance NAME in front of the instance OTHER in the paint order, --list prints the matching instances (name, type, bounds) and changes nothing. The file must survive a load and dump unchanged, else nothing is
written. One summary line; safe to run twice."""
import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from components.native.focus_stops.focus_order import strip_plain  # noqa: E402


def dump(data):
    return json.dumps(data, indent=1, ensure_ascii=False) + "\n"


def tabs(node, found):
    if isinstance(node, dict):
        if "tabName" in node:
            found[node["tabName"]] = node["componentDefinition"]["componentsData"]
        for value in node.values():
            tabs(value, found)
    elif isinstance(node, list):
        for value in node:
            tabs(value, found)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tab")
    ap.add_argument("--file", default="skin/TUI.json")
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--shift", action="append", default=[])
    ap.add_argument("--retype", action="append", default=[])
    ap.add_argument("--type", action="append", default=[], help='"NAME=TYPE": the component type of the instances called NAME')
    ap.add_argument("--remove", action="append", default=[])
    ap.add_argument("--single", action="append", default=[])
    ap.add_argument("--rename", action="append", default=[])
    ap.add_argument("--gates", action="append", default=[])
    ap.add_argument("--remap", action="append", default=[])
    ap.add_argument("--before", action="append", default=[])
    ap.add_argument("--list", nargs="?", const=".", default=None)
    args = ap.parse_args()
    path = Path(args.file)
    text = path.read_text(encoding="utf-8")
    data = json.loads(text)
    if dump(data) != text:
        sys.exit(f"skin-tab-place: {path} does not survive a load and dump; not written")
    strip_plain(data)   # the containers on their own places; scripts/sync-skin-from-components.py spreads them over the page again
    found = {}
    tabs(data, found)
    if args.tab not in found:
        sys.exit(f"skin-tab-place: no tab {args.tab}")
    parts = found[args.tab]
    if args.list is not None:
        for part in parts:
            if re.search(args.list, part["componentData"]["name"]):
                print(part["componentData"]["name"], "|", part["componentData"]["type"], part["bounds"]["bounds"])
        return
    changed = 0
    for item in args.set:
        name, _, bounds = item.partition("=")
        hits = [part for part in parts if part["componentData"]["name"] == name]
        if not hits:
            sys.exit(f"skin-tab-place: no instance {name}")
        for part in hits:
            old = part["bounds"]["bounds"].split()
            new = [o if n == "=" else n for o, n in zip(old, bounds.split())]
            part["bounds"]["bounds"] = " ".join(new)
            changed += 1
    for item in args.shift:
        pattern, _, delta = item.rpartition("=")
        dx, dy = (int(v) for v in delta.split())
        hits = [part for part in parts if re.search(pattern, part["componentData"]["name"])]
        if not hits:
            sys.exit(f"skin-tab-place: no instance matches {pattern}")
        for part in hits:
            x, y, w, h = part["bounds"]["bounds"].split()
            part["bounds"]["bounds"] = f"{int(x) + dx} {int(y) + dy} {w} {h}"
            changed += 1
    for item in args.retype:
        old, _, new = item.partition("=")
        for part in parts:
            if part["componentData"]["type"] == old:
                part["componentData"]["type"] = new
                changed += 1
    for item in args.type:   # --type "NAME=TYPE": the component type of the instances called NAME
        name, _, new = item.partition("=")
        for part in parts:
            if part["componentData"]["name"] == name and part["componentData"]["type"] != new:
                part["componentData"]["type"] = new
                changed += 1
    for name in args.remove:
        keep = [part for part in parts if part["componentData"]["name"] != name]
        changed += len(parts) - len(keep)
        parts[:] = keep
    for name in args.single:
        seen = False
        keep = []
        for part in parts:
            if part["componentData"]["name"] != name or not seen:
                keep.append(part)
            seen = seen or part["componentData"]["name"] == name
        changed += len(parts) - len(keep)
        parts[:] = keep
    renamed = {item.partition("=")[2] for item in args.rename}

    def named(name):
        hits = [part for part in parts if part["componentData"]["name"] == name]
        if not hits and name not in renamed:
            sys.exit(f"skin-tab-place: no instance {name}")
        return hits

    for item in args.gates:
        name, _, gates = item.partition("=")
        for part in named(name):
            part["bounds"]["additionalInvalidatingHandles"] = gates.split(";")
            changed += 1
    for item in args.remap:
        name, _, pairs = item.partition("=")
        for part in named(name):
            entries = part["handle remapping"]["map"]
            for key, _, value in (pair.partition(":") for pair in pairs.split(";")):
                next(entry for entry in entries if entry["key"] == key)["value"] = value
            changed += 1
    for item in args.before:
        name, _, other = item.partition("=")
        moving, order = named(name), [id(part) for part in parts]
        rest = [part for part in parts if not any(part is one for one in moving)]
        index = next(i for i, part in enumerate(rest) if part is named(other)[0])
        parts[:] = rest[:index] + moving + rest[index:]
        changed += order != [id(part) for part in parts]
    for item in args.rename:
        old, _, new = item.partition("=")
        for part in parts:
            if part["componentData"]["name"] == old:
                part["componentData"]["name"] = new
                changed += 1
    path.write_text(dump(data), encoding="utf-8")
    print(f"skin-tab-place: {args.tab}: {changed} instance(s) changed")


main()
