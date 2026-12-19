#!/usr/bin/env python3
# SynthyBoy - skin-instances.py: list the instances of component types in a skin file.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-instances.py SKIN_FILE TYPE...
Prints one line per component of SKIN_FILE (a file of skin/) whose type is one of TYPE: the definition that holds it (or `tab`), its
index there, name, type, bounds, focus, visibility rule, gates and handle remapping."""
import json
import sys

if len(sys.argv) < 3 or sys.argv[1] in ("-h", "--help"):
    sys.exit(__doc__)
wanted = set(sys.argv[2:])


def walk(node, owner):
    if isinstance(node, dict):
        if "key" in node and isinstance(node.get("value"), dict) and "componentsData" in node["value"]:
            owner = node["key"]
        parts = node.get("componentsData")
        if isinstance(parts, list):
            for index, part in enumerate(parts):
                data = part.get("componentData", {})
                if data.get("type") in wanted:
                    bounds = part["bounds"]
                    remap = {m["key"]: m["value"] for m in part.get("handle remapping", {}).get("map", [])}
                    print(f"{owner}[{index}] {data['name']} {data['type']} {bounds['bounds']} focus={bounds['acceptsHWFocus']} "
                          f"{bounds['showWhenDataModelInvalid']} gates={bounds.get('additionalInvalidatingHandles', [])} remap={remap}")
        for value in node.values():
            walk(value, owner)
    elif isinstance(node, list):
        for value in node:
            walk(value, owner)


walk(json.load(open(sys.argv[1], encoding="utf-8")), "tab")
