#!/usr/bin/env python3
# SynthyBoy - skin-definition-parts.py: list the parts of a skin component definition.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-definition-parts.py SKIN_FILE KEY...
Prints, for each local component definition KEY of SKIN_FILE (a file of skin/), its actions and one line per part in drawing order:
name, type, bounds, hardware focus, the visibility rule, the gates and the handle remapping."""
import json
import sys

if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"):
    sys.exit(__doc__)


def definitions(node):
    if isinstance(node, dict):
        if isinstance(node.get("localComponentDefinitions"), list):
            yield from node["localComponentDefinitions"]
        for value in node.values():
            yield from definitions(value)
    elif isinstance(node, list):
        for value in node:
            yield from definitions(value)


found = 0
for entry in definitions(json.load(open(sys.argv[1], encoding="utf-8"))):
    if entry.get("key") not in sys.argv[2:]:
        continue
    found += 1
    value = entry["value"]
    print(entry["key"], "actions:", [(a["onAction"], a["handler"], a.get("handleName"), a.get("additionalData")) for a in value.get("actions", [])],
          "ignoreMousePresses:", value.get("ignoreMousePresses"))
    for part in value.get("componentsData", []):
        data, bounds = part["componentData"], part["bounds"]
        remap = {m["key"]: m["value"] for m in part.get("handle remapping", {}).get("map", [])}
        print(f"  {data['name']:<14} {data['type']:<28} {bounds['bounds']:<16} focus={bounds['acceptsHWFocus']:<3} {bounds['showWhenDataModelInvalid']:<5}"
              f" handle={data.get('data', {}).get('handleName')} gates={bounds.get('additionalInvalidatingHandles', [])} remap={remap}")
sys.exit(0 if found == len(set(sys.argv[2:])) else 1)
