#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Inspect local skin definitions, component instances or list opener bounds."""
import argparse
import json
import sys
from pathlib import Path


def definitions(paths):
    found = {}
    for path in paths:
        data = json.loads(path.read_text(encoding="utf-8"))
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
    lines = [f"actions: {[(a['onAction'], a['handler'], a.get('handleName'), a.get('additionalData')) for a in definition.get('actions', [])]}",
             f"ignoreMousePresses={definition.get('ignoreMousePresses')} disableCoarseDataWheel={definition.get('disableCoarseDataWheel')} background={definition.get('backgroundData')}"]
    for part in definition.get("componentsData", []):
        component, bounds = part["componentData"], part["bounds"]
        data = component.get("data", {})
        line = f"  {component['type']:7} {component['name']!r:18} {bounds.get('bounds')} focus={bounds.get('acceptsHWFocus')} show={bounds.get('showWhenDataModelInvalid')} when={bounds.get('whenVisible')}"
        gates = bounds.get("additionalInvalidatingHandles")
        if gates:
            line += f" gates={gates}"
        remap = remapping(part)
        if remap:
            line += f" remap={remap}"
        if component["type"] not in ("Label", "Button") and "handleName" in data:
            line += f" handle={data['handleName']}"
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


def remapping(part):
    return {m["key"]: m["value"] for m in part.get("handle remapping", {}).get("map", [])}


def instances(node, owner, wanted):
    if isinstance(node, dict):
        if "key" in node and isinstance(node.get("value"), dict) and "componentsData" in node["value"]:
            owner = node["key"]
        parts = node.get("componentsData")
        if isinstance(parts, list):
            for index, part in enumerate(parts):
                data = part.get("componentData", {})
                if data.get("type") in wanted:
                    bounds = part["bounds"]
                    remap = remapping(part)
                    print(f"{owner}[{index}] {data['name']} {data['type']} {bounds['bounds']} focus={bounds['acceptsHWFocus']} "
                          f"{bounds['showWhenDataModelInvalid']} gates={bounds.get('additionalInvalidatingHandles', [])} remap={remap}")
        for value in node.values():
            instances(value, owner, wanted)
    elif isinstance(node, list):
        for value in node:
            instances(value, owner, wanted)


def absolute(bounds, parent):
    """Rectangle (x, y, w, h) of a bounds record inside the parent rectangle."""
    x, y, w, h = (float(v) for v in bounds["bounds"].split())
    px, py, pw, ph = parent
    if bounds.get("boundsType") == "Proportional":
        return (px + x * pw, py + y * ph, w * pw, h * ph)
    return (px + x, py + y, w, h)


def walk(parts, parent, defs, path, found, depth=0):
    for part in parts:
        component = part["componentData"]
        rect = absolute(part["bounds"], parent)
        name = f"{path}/{component['name']}"
        if component["type"] == "Button" and component["data"].get("handleName") == "ListOpen":
            found.append((rect, name))
        elif component["type"] in defs and depth < 12:
            walk(defs[component["type"]].get("componentsData", []), rect, defs, name, found, depth + 1)


def openers(names, tui, definitions):
    defs = {key: value[1] for key, value in definitions.items()}
    tabs = {tab["tabName"]: tab for tab in tui["pageData"]["tabs"]}
    status = 0
    for name in names:
        if name not in tabs:
            print(f"{name}: no such tab", file=sys.stderr)
            status = 1
            continue
        body = tabs[name]["componentDefinition"]
        found = []
        walk(body.get("componentsData", []), (0.0, 110.0, 1280.0, 628.0), defs, name, found)   # a tab starts 110 px below the screen top (mpc-display.md: page y = tab y + 110)
        for (x, y, w, h), path in found:
            print(f"{name}: rect {x:.0f} {y:.0f} {w:.0f} {h:.0f} centre {x + w / 2:.0f} {y + h / 2:.0f}  {path}")
    return status


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("keys", nargs="+", help="definition keys, component types or tab names")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--full", action="store_true", help="dump all part data except version keys")
    mode.add_argument("--instances", action="store_true", help="find instances of the given types in --file")
    mode.add_argument("--openers", action="store_true", help="show list hit boxes on the given tabs, ignoring visibility gates")
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--file", type=Path, help="inspect one skin JSON file")
    source.add_argument("--skin-dir", type=Path, default=Path(__file__).resolve().parents[1] / "skin")
    args = parser.parse_args()
    if args.instances:
        if not args.file:
            parser.error("--instances requires --file")
        instances(json.loads(args.file.read_text(encoding="utf-8")), "tab", set(args.keys))
        return 0
    if args.openers and args.file:
        parser.error("--openers needs the whole skin directory")
    paths = [args.file] if args.file else sorted(args.skin_dir.glob("*.json"))
    found = definitions(paths)
    if args.openers:
        return openers(args.keys, json.loads((args.skin_dir / "TUI.json").read_text(encoding="utf-8")), found)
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
