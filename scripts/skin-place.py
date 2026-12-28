#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-place.py FILE DEFINITION [--set "NAME=X Y W H"]... [--clone "SOURCE>NAME=X Y W H"]... [--after NAME] [--gate-like NAME] [--type "NAME=TYPE"]... [--gates "NAME=GATE;GATE"]... [--remap "NAME=KEY:VALUE;KEY:VALUE"]... [--text "NAME=TEXT"]... [--group-caption NAME]... [--remove NAME]... | --drop-definition
Places the instances of one hand-kept definition of a skin file (skin/defs_*.json): --set gives the instance NAME new bounds, --type its component type, --gates its list of gates (additionalInvalidatingHandles), --remap its handle remapping, --text gives a Label instance its text, --group-caption gives a Label instance the text style of a group caption (`panel.group_header_parts`: the tokens `panel.group_caption.*`), --remove takes the instance NAME out, --drop-definition takes the whole definition out of the file, --clone copies the instance
SOURCE of FILE's definition (or `OTHERFILE:DEFINITION:SOURCE`) as NAME with the given bounds, inserted after the instance --after names (default: first). --gate-like gives every clone the visibility gate
(`additionalInvalidatingHandles`, `showWhenDataModelInvalid`) of the instance NAME.
The file keeps its formatting (the skin's JSON layout must survive a load and dump unchanged, else nothing is written). Safe to run twice."""
import argparse, copy, json, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from components.native.focus_stops.focus_order import strip_plain  # noqa: E402


def dump(data):
    return json.dumps(data, indent=1, ensure_ascii=False) + "\n"


def definition(data, key):
    for entry in data["componentDefinitions"]["localComponentDefinitions"]:
        if entry["key"] == key:
            return entry["value"]["componentsData"]
    sys.exit(f"skin-place: no definition {key}")


def instance(parts, name):
    for part in parts:
        if part["componentData"]["name"] == name:
            return part
    sys.exit(f"skin-place: no instance {name}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("file"); ap.add_argument("definition")
    ap.add_argument("--set", action="append", default=[]); ap.add_argument("--clone", action="append", default=[]); ap.add_argument("--remove", action="append", default=[]); ap.add_argument("--drop-definition", action="store_true"); ap.add_argument("--remap", action="append", default=[]); ap.add_argument("--after"); ap.add_argument("--gate-like"); ap.add_argument("--type", action="append", default=[]); ap.add_argument("--gates", action="append", default=[]); ap.add_argument("--text", action="append", default=[]); ap.add_argument("--group-caption", action="append", default=[])
    args = ap.parse_args()
    path = Path(args.file)
    text = path.read_text(encoding="utf-8")
    data = json.loads(text)
    if dump(data) != text:
        sys.exit(f"skin-place: {path} does not survive a load and dump; not written")
    strip_plain(data)   # the containers on their own places; scripts/sync-skin-from-components.py spreads them over the page again
    parts = definition(data, args.definition)
    if args.drop_definition:
        entries = data["componentDefinitions"]["localComponentDefinitions"]
        entries[:] = [entry for entry in entries if entry["key"] != args.definition]
        path.write_text(dump(data), encoding="utf-8")
        print(f"skin-place: {path.name}: definition {args.definition} dropped")
        return

    def gate(part):
        if args.gate_like:
            like = instance(parts, args.gate_like)["bounds"]
            for key in ("additionalInvalidatingHandles", "showWhenDataModelInvalid"):
                if key in like:
                    part["bounds"][key] = copy.deepcopy(like[key])

    for item in args.clone:
        source, _, rest = item.partition(">")
        name, _, bounds = rest.partition("=")
        if any(part["componentData"]["name"] == name for part in parts):
            new = instance(parts, name)
            new["bounds"]["bounds"] = bounds
            gate(new)
            continue
        if ":" in source:
            other, key, source = source.split(":", 2)
            pool = definition(json.loads((path.parent / other).read_text(encoding="utf-8")), key)
        else:
            pool = parts
        new = copy.deepcopy(instance(pool, source))
        new["componentData"]["name"] = name
        new["bounds"]["bounds"] = bounds
        gate(new)
        parts.insert(parts.index(instance(parts, args.after)) + 1 if args.after else 0, new)
    for name in args.remove:
        parts[:] = [part for part in parts if part["componentData"]["name"] != name]
    for item in args.set:
        name, _, bounds = item.partition("=")
        instance(parts, name)["bounds"]["bounds"] = bounds
    for item in args.type:
        name, _, kind = item.partition("=")
        instance(parts, name)["componentData"]["type"] = kind
    for item in args.remap:
        name, _, pairs = item.partition("=")
        instance(parts, name)["handle remapping"] = {"version": 1, "map": [dict(zip(("key", "value"), pair.split(":", 1))) for pair in pairs.split(";") if pair]}
    for item in args.text:
        name, _, text = item.partition("=")
        instance(parts, name)["componentData"]["data"]["text"] = text
    if args.group_caption:
        sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
        from components.native.panel import panel
        style = panel.group_header_parts("", 1, "", 0, 0, caption_y=0, rule_y=0, caption_width=0, gate="")[0]["componentData"]["data"]["textStyle"]
        for name in args.group_caption:
            instance(parts, name)["componentData"]["data"]["textStyle"] = copy.deepcopy(style)
    for item in args.gates:
        name, _, gates = item.partition("=")
        instance(parts, name)["bounds"]["additionalInvalidatingHandles"] = [g for g in gates.split(";") if g]
    path.write_text(dump(data), encoding="utf-8")
    print(f"skin-place: {path.name} {args.definition}: {len(args.set)} placed, {len(args.clone)} cloned")


if __name__ == "__main__":
    main()
