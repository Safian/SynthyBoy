#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Report the structural shape families of the skin definitions: definitions of skin/defs_*.json (and the local ones of skin/TUI.json) whose JSON is the same once strings and numbers are erased.

usage: python3 scripts/skin-shapes.py [--min N] [--skin-dir DIR] [--names K] [--hand] [--vary KEY] [--equal]
  --min N      list families of N or more definitions (default 3)
  --skin-dir   skin directory (default: the repo's skin/)
  --names K    show at most K member names per family (default 6; 0 = all)
  --hand       count only the hand-kept definitions (not built by a registered generator of components/native/skin-sync.json)
  --vary KEY   instead of the report: the family of the definition KEY; every leaf path whose value differs between the members, with the value per member
  --equal      instead of the report: the groups of definitions whose bodies are byte-equal (compact JSON), with their files and bytes; exit 1 when there is a group
Output: one block per family, largest total bytes first: member count, total bytes (compact JSON), the files, then sample names. Read only; exit 0.
The shape keeps keys, list lengths, booleans and null; every string becomes "s" and every number 0, so definitions that differ in titles, sizes or handles fall into one family.
"""
import argparse
import importlib.util
import json
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("skin_format", ROOT / "scripts" / "skin-format.py")
skin_format = importlib.util.module_from_spec(spec)
spec.loader.exec_module(skin_format)


def erase(node):
    if isinstance(node, skin_format.Obj):
        return [[str(key), erase(value)] for key, value in node]
    if isinstance(node, list):
        return [erase(item) for item in node]
    if isinstance(node, bool) or node is None:
        return node
    if isinstance(node, (int, float)):
        return 0
    return "s"


def compact(node):
    if isinstance(node, skin_format.Obj):
        return {str(key): compact(value) for key, value in node}
    if isinstance(node, list):
        return [compact(item) for item in node]
    return node


def leaves(node, path=""):
    """[(path, value)] of every leaf of a definition (list items by index, duplicate keys by position)."""
    if isinstance(node, skin_format.Obj):
        return [leaf for index, (key, value) in enumerate(node) for leaf in leaves(value, f"{path}/{key}")]
    if isinstance(node, list):
        return [leaf for index, value in enumerate(node) for leaf in leaves(value, f"{path}[{index}]")]
    return [(path, node)]


def vary(families, key):
    members = next((m for m in families.values() if any(name == key for name, _, _, _ in m)), None)
    if members is None:
        sys.exit(f"skin-shapes: no definition {key}")
    tables = [dict(leaves(value)) for _, _, _, value in members]
    print(f"{len(members)} members: " + ", ".join(name for name, _, _, _ in members))
    for path in tables[0]:
        values = [table[path] for table in tables]
        if any(value != values[0] for value in values):
            print(f"{path}: " + " | ".join(json.dumps(compact(v), ensure_ascii=False) for v in values))
    print("constant paths: " + str(sum(1 for path in tables[0] if all(t[path] == tables[0][path] for t in tables))))


def generated_keys():
    """The definition keys the registered component generators build (components/native/skin-sync.json): what is not in this set is hand-kept."""
    import tempfile
    spec = importlib.util.spec_from_file_location("sync_skin", ROOT / "scripts" / "sync-skin-from-components.py")
    sync = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sync)
    keys = set()
    with tempfile.TemporaryDirectory() as tmp:
        for entry, _, built, _ in sync.generated(json.loads(sync.REGISTRY.read_text(encoding="utf-8")), tmp):
            if entry.get("kind") != "tabs":
                keys.update(built)
    return keys


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--min", type=int, default=3, dest="minimum")
    parser.add_argument("--skin-dir", default=str(ROOT / "skin"))
    parser.add_argument("--names", type=int, default=6)
    parser.add_argument("--vary")
    parser.add_argument("--hand", action="store_true")
    parser.add_argument("--equal", action="store_true")
    args = parser.parse_args()
    families, equal = defaultdict(list), defaultdict(list)
    skip = generated_keys() if args.hand else set()
    for path in sorted(Path(args.skin_dir).glob("*.json")):
        data = skin_format.loads(path.read_text(encoding="utf-8"))
        root = dict(data).get("pageData", data)
        defs = dict(root).get("componentDefinitions") if isinstance(root, skin_format.Obj) else None
        if not isinstance(defs, skin_format.Obj):
            continue
        for item in dict(defs).get("localComponentDefinitions", []):
            pairs = dict(item)
            if str(pairs["key"]) in skip:
                continue
            shape = json.dumps(erase(pairs["value"]), separators=(",", ":"))
            size = len(json.dumps(compact(pairs["value"]), separators=(",", ":"), ensure_ascii=False))
            families[shape].append((str(pairs["key"]), path.name, size, pairs["value"]))
            equal[json.dumps(compact(pairs["value"]), separators=(",", ":"), ensure_ascii=False)].append((str(pairs["key"]), path.name, size))
    if args.equal:
        groups = [members for members in equal.values() if len(members) > 1]
        for members in sorted(groups, key=lambda m: -m[0][2] * (len(m) - 1)):
            print(f"{len(members):4d} byte-equal definitions  {members[0][2]:7d} bytes each  " + ", ".join(f"{key} ({name})" for key, name, _ in members))
        print(f"skin-shapes --equal: {len(groups)} groups of byte-equal definitions")
        return 1 if groups else 0
    if args.vary:
        return vary(families, args.vary)
    ranked = sorted((members for members in families.values() if len(members) >= args.minimum), key=lambda m: -sum(size for _, _, size, _ in m))
    for members in ranked:
        files = sorted({name for _, name, _, _ in members})
        shown = members if args.names == 0 else members[:args.names]
        print(f"{len(members):4d} definitions  {sum(size for _, _, size, _ in members):8d} bytes  {', '.join(files)}")
        print("      " + ", ".join(key for key, _, _, _ in shown) + (" ..." if len(shown) < len(members) else ""))
    total = sum(1 for members in families.values() for _ in members)
    print(f"skin-shapes: {total} definitions, {len(families)} shapes, {len(ranked)} families of {args.minimum} or more")


if __name__ == "__main__":
    sys.exit(main())
