#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-def.py KEY... [--skin-dir DIR] [--full]
Prints each local component definition KEY (searched in skin/defs_*.json and the local definitions of skin/TUI.json) as a short outline: actions, flags, then one line per
child part (type, name, bounds, picture, label height / colour / justification / case / kind / handle / text). Read only; exit 0, exit 1 when a key is missing."""
import argparse
import json
import sys
from pathlib import Path


def definitions(skin_dir):
    found = {}
    for path in sorted(Path(skin_dir).glob("*.json")):
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except ValueError:
            continue
        stack = [data]
        while stack:
            node = stack.pop()
            if isinstance(node, dict):
                local = node.get("componentDefinitions", {})
                if isinstance(local, dict):
                    for item in local.get("localComponentDefinitions", []):
                        found.setdefault(item["key"], (path.name, item["value"]))
                stack.extend(node.values())
            elif isinstance(node, list):
                stack.extend(node)
    return found


def outline(definition):
    lines = [f"actions: {[(a['onAction'], a['handler'], a['handleName'], a.get('additionalData')) for a in definition.get('actions', [])]}",
             f"ignoreMousePresses={definition.get('ignoreMousePresses')} disableCoarseDataWheel={definition.get('disableCoarseDataWheel')} background={definition.get('backgroundData')}"]
    for part in definition.get("componentsData", []):
        component, bounds = part["componentData"], part["bounds"]
        data = component["data"]
        line = f"  {component['type']:7} {component['name']!r:18} {bounds.get('bounds')} focus={bounds.get('acceptsHWFocus')} show={bounds.get('showWhenDataModelInvalid')} when={bounds.get('whenVisible')}"
        if component["type"] == "Image":
            line += f" image={data.get('image')}"
        elif component["type"] == "Label":
            style = data["textStyle"]
            line += (f" h={style['font']['height']} colour={style['colour']} just={style['justification']} case={style['case']} "
                     f"type={data.get('type')} handle={data.get('handleName')} text={data.get('text')!r}")
        elif component["type"] == "Button":
            line += f" id={data.get('buttonId')}/{data.get('numButtonsInGroup')} handle={data.get('handleName')}"
        lines.append(line)
    return "\n".join(lines)


def full(definition):
    """Everything of the definition, one line per child part: type, name, bounds record, remap pairs, data (compact JSON; `version` keys dropped)."""
    def bare(node):
        if isinstance(node, dict):
            return {key: bare(value) for key, value in node.items() if key != "version"}
        return [bare(item) for item in node] if isinstance(node, list) else node

    lines = [json.dumps(bare({key: value for key, value in definition.items() if key != "componentsData"}), ensure_ascii=False)]
    for part in definition.get("componentsData", []):
        component = part["componentData"]
        remaps = [(pair["key"], pair["value"]) for pair in part.get("handle remapping", {}).get("map", [])]
        lines.append(f"  {component['type']} {component['name']!r} bounds={json.dumps(bare(part['bounds']), ensure_ascii=False)} remap={remaps} "
                     f"data={json.dumps(bare(component['data']), ensure_ascii=False)}")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("keys", nargs="+")
    parser.add_argument("--full", action="store_true", help="every value of the definition, one line per child part (bounds record, remaps, data)")
    parser.add_argument("--skin-dir", default=str(Path(__file__).resolve().parent.parent / "skin"))
    args = parser.parse_args()
    found = definitions(args.skin_dir)
    missing = 0
    for key in args.keys:
        if key not in found:
            print(f"{key}: not found", file=sys.stderr)
            missing = 1
            continue
        print(f"== {key} ({found[key][0]})\n{(full if args.full else outline)(found[key][1])}")
    return missing


if __name__ == "__main__":
    sys.exit(main())
