#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-clone-node.py FILE DEFKEY SOURCE [--new NAME] [--after NAME] [--type KEY] [--map K=V]... [--bounds "X Y W H"] [--handle ENTRY]...
Edits one child part of a hand-kept local component definition of a skin file (FILE = skin/defs_x.json or skin/TUI.json, DEFKEY = the definition key, SOURCE = the `name` of the child part).
  --new NAME      insert a COPY named NAME (right after SOURCE, or after --after NAME); without --new the SOURCE part itself is edited
  --type KEY      set the component type of the part
  --map K=V       replace the handle remapping of the part (repeat the option, in order)
  --bounds        set the bounds string of the part
  --handle ENTRY  replace the additionalInvalidatingHandles of the part by the given entries (repeat the option, in order)
The file is rewritten and formatted like scripts/skin-format.py. Exit 0, exit 1 on a missing definition / part or an existing NEW name. One summary line."""
import argparse
import copy
import importlib.util
import json
import sys
from pathlib import Path


def find_definition(data, key):
    stack = [data]
    while stack:
        node = stack.pop()
        if isinstance(node, dict):
            local = node.get("componentDefinitions", {})
            if isinstance(local, dict):
                for item in local.get("localComponentDefinitions", []):
                    if item["key"] == key:
                        return item["value"]
            stack.extend(node.values())
        elif isinstance(node, list):
            stack.extend(node)
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("file")
    ap.add_argument("defkey")
    ap.add_argument("source")
    ap.add_argument("--new")
    ap.add_argument("--after")
    ap.add_argument("--type")
    ap.add_argument("--map", action="append")
    ap.add_argument("--bounds")
    ap.add_argument("--handle", action="append")
    args = ap.parse_args()
    path = Path(args.file)
    data = json.loads(path.read_text(encoding="utf-8"))
    definition = find_definition(data, args.defkey)
    if definition is None:
        sys.exit(f"skin-clone-node: definition {args.defkey!r} not found in {path}")
    parts = definition["componentsData"]
    names = [p["componentData"]["name"] for p in parts]
    if args.source not in names:
        sys.exit(f"skin-clone-node: part {args.source!r} not found in {args.defkey}")
    part = parts[names.index(args.source)]
    if args.new:
        if args.new in names:
            sys.exit(f"skin-clone-node: part {args.new!r} already exists in {args.defkey}")
        part = copy.deepcopy(part)
        part["componentData"]["name"] = args.new
        anchor = args.after or args.source
        if anchor not in names:
            sys.exit(f"skin-clone-node: part {anchor!r} not found in {args.defkey}")
        parts.insert(names.index(anchor) + 1, part)
    if args.type:
        part["componentData"]["type"] = args.type
    if args.map is not None:
        part["handle remapping"]["map"] = [dict(zip(("key", "value"), pair.split("=", 1))) for pair in args.map]
    if args.bounds:
        part["bounds"]["bounds"] = args.bounds
    if args.handle is not None:
        part["bounds"]["additionalInvalidatingHandles"] = list(args.handle)
    path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    spec = importlib.util.spec_from_file_location("skin_format", Path(__file__).resolve().parent / "skin-format.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    module.format_file(path)
    print(f"skin-clone-node: {args.defkey}: {args.new or args.source} done")


if __name__ == "__main__":
    main()
