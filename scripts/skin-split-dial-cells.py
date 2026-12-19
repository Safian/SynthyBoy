#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: skin-split-dial-cells.py SKIN_JSON KEY [KEY...]

Splits hand-kept definitions that hold several dial stacks (parts knob/name/value, knob2/name2/value2, ...) into one cell per
dial (`level.split_dial_cells`): the definition keeps the rest, every stack becomes the definition "KEY dialN" with its focus
ring, placed as a `Yes` instance; the instances of KEY itself become `Children`. Generated definitions are split by their builder.
"""
import json, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from components.native.level.level import split_dial_cells, with_dial_focus_rings  # noqa: E402


def main():
    path, keys = sys.argv[1], sys.argv[2:]
    data = json.load(open(path))
    local = data["componentDefinitions"]["localComponentDefinitions"]
    by_key = {e["key"]: e for e in local}
    for key in keys:
        definition = by_key[key]["value"]
        definition["componentsData"] = [p for p in definition["componentsData"] if p["componentData"]["type"] != "Focus"]
        count = sum(1 for p in definition["componentsData"] if p["componentData"]["name"].startswith("knob"))
        for cell_key, cell in split_dial_cells(key, definition, count).items():
            local.append({"key": cell_key, "value": with_dial_focus_rings(cell)})
    def walk(o):
        if isinstance(o, dict):
            c, b = o.get("componentData"), o.get("bounds")
            if c and b and c["type"] in keys and b.get("acceptsHWFocus") == "Yes":
                b["acceptsHWFocus"] = "Children"
            for v in o.values():
                walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)
    walk(data)
    with open(path, "w") as f:
        json.dump(data, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print("split", ", ".join(keys))

main()
