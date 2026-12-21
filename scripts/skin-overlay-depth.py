#!/usr/bin/env python3
# SynthyBoy - skin-overlay-depth.py: where the definitions that show a host overlay are instanced.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-overlay-depth.py [--under-focus-stop] [SKIN_DIR]
Walks every tab of SKIN_DIR/TUI.json (default skin/) through the component definitions of all files of the folder. For every
definition that carries a `Show Overlay` action it prints the overlay it shows, the deepest and the shallowest place it is instanced
at (the number of definitions between the tab and it, 1: a component of the tab) and the chain of the deepest one.
--under-focus-stop: print only the openers that have an instance INSIDE another instance with `acceptsHWFocus: Yes`, with those
ancestors, and exit 1 when there is one. The host did not run `Show Overlay` of such an opener
(docs/dsp-knowledge/skin-host-behaviour.md, "Host list")."""
import argparse
import json
from pathlib import Path

parser = argparse.ArgumentParser(usage=__doc__)
parser.add_argument("--under-focus-stop", action="store_true")
parser.add_argument("skin_dir", nargs="?", type=Path, default=Path(__file__).resolve().parents[1] / "skin")
args = parser.parse_args()

table = {}


def collect(node):
    if isinstance(node, dict):
        if isinstance(node.get("localComponentDefinitions"), list):
            for entry in node["localComponentDefinitions"]:
                table[entry["key"]] = entry["value"]
        for value in node.values():
            collect(value)
    elif isinstance(node, list):
        for value in node:
            collect(value)


for path in sorted(args.skin_dir.glob("*.json")):
    collect(json.loads(path.read_text(encoding="utf-8")))
page = json.loads((args.skin_dir / "TUI.json").read_text(encoding="utf-8"))["pageData"]
seen = {}         # definition key -> [deepest depth, its chain, shallowest depth, overlays]
under_stop = {}   # definition key -> the focus stop instances (acceptsHWFocus Yes) one of its instances sits inside


def walk(parts, owner, chain, stops):
    """`parts`: the components of the definition `owner` (or of a tab); `stops`: the focus stop instances around them."""
    for part in parts:
        kind = part["componentData"]["type"]
        value = table.get(kind)
        if value is None or kind in chain:
            continue
        here = chain + [kind]
        overlays = sorted({a.get("additionalData", "") for a in value.get("actions", []) if a.get("handler") == "Show Overlay"})
        if overlays:
            row = seen.setdefault(kind, [0, [], 99, overlays])
            if len(here) > row[0]:
                row[0], row[1] = len(here), here
            row[2] = min(row[2], len(here))
            if stops:
                under_stop.setdefault(kind, set()).add(" > ".join(stops))
        own = (f"{owner} / {part['componentData']['name']}",) if part["bounds"].get("acceptsHWFocus") == "Yes" else ()
        walk(value.get("componentsData", []), kind, here, stops + own)


for tab in page.get("tabs", []):
    walk(tab.get("componentDefinition", {}).get("componentsData", []), f"tab {tab.get('tabName')}", [], ())
if args.under_focus_stop:
    for kind in sorted(under_stop):
        for stops in sorted(under_stop[kind]):
            print(f"{kind} -> {', '.join(seen[kind][3])}: inside the focus stop {stops}")
    raise SystemExit(1 if under_stop else 0)
for kind, (deepest, chain, shallowest, overlays) in sorted(seen.items(), key=lambda item: (-item[1][0], item[0])):
    print(f"{deepest} (min {shallowest}) {kind} -> {', '.join(overlays)}: {' > '.join(chain)}")
print(f"skin-overlay-depth: {len(seen)} definitions show an overlay")
