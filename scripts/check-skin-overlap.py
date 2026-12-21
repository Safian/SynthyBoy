#!/usr/bin/env python3
# SynthyBoy - check-skin-overlap.py: overlapping and escaping rectangles of the skin tabs.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/check-skin-overlap.py SKIN_JSON [TAB...] [--size WxH] [--list | --tree | --stacks | --active]
Expands every instance of the named tabs (all tabs without TAB) through the definitions of SKIN_JSON (and its importFiles) down to the leaf
parts and reports, per tab: a part that leaves its parent's box, a part outside the screen (default 1280x800) and two parts that overlap
partly (a part that lies fully inside another is a ground, not an overlap; Focus rings are ignored). One line per finding, exit 1 when
there is one, quiet otherwise. --list prints every leaf rectangle of the tabs instead (diff two runs to compare two skins); --tree prints the
instances of the tabs with their definition and box. --stacks scans all source definitions and tabs once, grouping siblings
with identical absolute bounds and type. This is an inventory, including intentional states. It takes no tab filter.
--active checks identical input boxes after expanding instances, remaps and gates. A conflict exits 1. Independent
visibility handles are reported for review only. Use this mode on a complete TUI with its declared imports."""
import json
import sys
from pathlib import Path

SCREEN = (1280, 800)
IGNORED = {"Focus"}


def load(path):
    root = json.loads(Path(path).read_text(encoding="utf-8"))
    definitions = {}

    def collect(node):
        if isinstance(node, dict):
            if "key" in node and isinstance(node.get("value"), dict) and "componentsData" in node["value"]:
                definitions[node["key"]] = node["value"]
            for value in node.values():
                collect(value)
        elif isinstance(node, list):
            for value in node:
                collect(value)

    collect(root["pageData"]["componentDefinitions"])
    for name in root["pageData"]["componentDefinitions"].get("importFiles", []):
        collect(json.loads((Path(path).parent / name).read_text(encoding="utf-8")))
    tabs = []

    def find_tabs(node):
        if isinstance(node, dict):
            if "tabName" in node:
                tabs.append(node)
            for value in node.values():
                find_tabs(value)
        elif isinstance(node, list):
            for value in node:
                find_tabs(value)

    find_tabs(root["pageData"])
    return definitions, tabs


def rect(part):
    bounds = part["bounds"]
    if bounds.get("boundsType") != "Absolute":
        return None
    return tuple(float(v) for v in bounds["bounds"].split())


def expand(definitions, parts, origin, path, out, findings, box, depth=0):
    for part in parts:
        data = part["componentData"]
        r = rect(part)
        if r is None or data["type"] in IGNORED or depth > 8:
            continue
        x, y, w, h = origin[0] + r[0], origin[1] + r[1], r[2], r[3]
        name = f"{path}/{data['name']}"
        if box is not None and (x < box[0] - 0.5 or y < box[1] - 0.5 or x + w > box[0] + box[2] + 0.5 or y + h > box[1] + box[3] + 0.5):
            findings.append(f"outside parent  {name} ({x:g} {y:g} {w:g} {h:g}) not in ({box[0]:g} {box[1]:g} {box[2]:g} {box[3]:g})")
        if data["type"] in definitions:
            expand(definitions, definitions[data["type"]]["componentsData"], (x, y), name, out, findings, (x, y, w, h), depth + 1)
        else:
            out.append((name, (x, y, w, h)))


def inside(a, b):
    return a[0] >= b[0] - 0.5 and a[1] >= b[1] - 0.5 and a[0] + a[2] <= b[0] + b[2] + 0.5 and a[1] + a[3] <= b[1] + b[3] + 0.5


def overlaps(a, b):
    return a[0] < b[0] + b[2] - 0.5 and b[0] < a[0] + a[2] - 0.5 and a[1] < b[1] + b[3] - 0.5 and b[1] < a[1] + a[3] - 0.5


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        sys.exit(__doc__)
    if "--active" in args:
        import validate_synthyboy_skin as validator

        wanted = set(args[1:]) - {"--active"}
        if any(name.startswith("--") for name in wanted):
            sys.exit("use SKIN_JSON [TAB...] --active without other modes")
        sources = {}
        page = validator.read_imports(args[0], sources=sources, require_listed_definitions=False)["pageData"]
        missing = wanted - {tab["tabName"] for tab in page["tabs"]}
        if missing:
            sys.exit("unknown tab: " + ", ".join(sorted(missing)))
        conflicts = review = 0
        for tab, conflict, detail in validator.active_overlaps(page, sources):
            if wanted and tab not in wanted:
                continue
            if conflict:
                conflicts += 1
            else:
                review += 1
            print(f"{'ERROR' if conflict else 'REVIEW'} {tab}: {detail}")
        print(f"{conflicts} conflicts, {review} pairs gated by independent handles")
        sys.exit(1 if conflicts else 0)
    listing = "--list" in args
    tree = "--tree" in args
    size = SCREEN
    if "--size" in args:
        at = args.index("--size")
        size = tuple(int(v) for v in args[at + 1].split("x"))
        del args[at:at + 2]
    args = [a for a in args if a not in ("--list", "--tree")]
    definitions, tabs = load(args[0])
    if "--stacks" in args:
        if args[1:] != ["--stacks"]:
            sys.exit("use SKIN_JSON --stacks without tab filters or other modes")
        groups = extra = 0
        owners = list(definitions.items()) + [(t["tabName"], t["componentDefinition"]) for t in tabs]
        for owner, definition in owners:
            siblings = {}
            for part in definition["componentsData"]:
                data, bounds = part["componentData"], rect(part)
                if bounds is not None and data["type"] not in IGNORED:
                    siblings.setdefault((bounds, data["type"]), []).append(data["name"])
            for (bounds, kind), names in siblings.items():
                if len(names) > 1:
                    groups += 1
                    extra += len(names) - 1
                    print(owner, bounds, kind, len(names), *names, sep=" | ")
        print(f"{groups} groups, {extra} additional instances")
        return
    wanted = set(args[1:])
    bad = 0
    for tab in tabs:
        if wanted and tab["tabName"] not in wanted:
            continue
        if tree:
            for part in tab["componentDefinition"]["componentsData"]:
                print(tab["tabName"], part["componentData"]["name"], "|", part["componentData"]["type"], part["bounds"]["bounds"])
            continue
        leaves, findings = [], []
        expand(definitions, tab["componentDefinition"]["componentsData"], (0, 0), tab["tabName"], leaves, findings, None)
        if listing:
            for name, r in leaves:
                print(name, " ".join(f"{v:g}" for v in r))
            continue
        for name, r in leaves:
            if r[0] < -0.5 or r[1] < -0.5 or r[0] + r[2] > size[0] + 0.5 or r[1] + r[3] > size[1] + 0.5:
                findings.append(f"outside screen  {name} ({r[0]:g} {r[1]:g} {r[2]:g} {r[3]:g})")
        ordered = sorted(leaves, key=lambda leaf: leaf[1][0])
        for i, (name_a, a) in enumerate(ordered):
            for name_b, b in ordered[i + 1:]:
                if b[0] >= a[0] + a[2]:
                    break
                if overlaps(a, b) and not inside(a, b) and not inside(b, a):
                    findings.append(f"overlap  {name_a} ({a[0]:g} {a[1]:g} {a[2]:g} {a[3]:g})  x  {name_b} ({b[0]:g} {b[1]:g} {b[2]:g} {b[3]:g})")
        for line in sorted(set(findings)):
            print(f"{tab['tabName']}: {line}")
        bad += bool(findings)
    sys.exit(1 if bad else 0)


main()
