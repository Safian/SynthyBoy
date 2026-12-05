#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-recolour.py FROM TO FILE TARGET... [--skin-dir DIR]
Changes the text colour FROM (e.g. ffaab2d8) to TO of the Label components named by the TARGETs in skin/FILE, keeping every other byte (skin-format.py). For HAND-KEPT definitions only:
generated ones change in their table or builder.
TARGET = DEFINITION_KEY[:NAME_REGEX]   the labels of that local definition (all of them, or those whose component name matches the regex, `re.search`)
TARGET = @page:NAME_REGEX              the labels of the page outside the local definitions whose component name matches
Quiet on success: one summary line; exit 1 when a TARGET matched no label of colour FROM."""
import argparse
import importlib.util
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("skin_format", ROOT / "scripts" / "skin-format.py")
skin_format = importlib.util.module_from_spec(spec)
spec.loader.exec_module(skin_format)
Obj = skin_format.Obj


def pair(obj, key):
    return next((index, value) for index, (k, value) in enumerate(obj) if k == key)


def has(obj, key):
    return any(k == key for k, _ in obj)


def recolour(node, source, target, pattern, counter):
    """Walk `node`; every Label component (name matching `pattern`) whose textStyle.colour is `source` gets `target`."""
    if isinstance(node, Obj):
        if has(node, "componentData"):
            _, data = pair(node, "componentData")
            name = str(pair(data, "name")[1])
            if str(pair(data, "type")[1]) == "Label" and (pattern is None or pattern.search(name)):
                style = pair(pair(pair(data, "data")[1], "textStyle")[1], "colour")
                inner = pair(pair(data, "data")[1], "textStyle")[1]
                if str(style[1]) == source:
                    inner[style[0]] = ("colour", target)
                    counter[0] += 1
        for _, value in node:
            recolour(value, source, target, pattern, counter)
    elif isinstance(node, list):
        for value in node:
            recolour(value, source, target, pattern, counter)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source")
    parser.add_argument("target")
    parser.add_argument("file")
    parser.add_argument("targets", nargs="+")
    parser.add_argument("--skin-dir", default=str(ROOT / "skin"))
    args = parser.parse_args()
    path = Path(args.skin_dir) / args.file
    data = skin_format.loads(path.read_text(encoding="utf-8"))
    root = pair(data, "pageData")[1] if has(data, "pageData") else data
    definitions = pair(pair(root, "componentDefinitions")[1], "localComponentDefinitions")[1]
    total, missed = 0, []
    for spec_text in args.targets:
        key, _, regex = spec_text.partition(":")
        pattern = re.compile(regex) if regex else None
        counter = [0]
        if key == "@page":
            rest = Obj((k, v) for k, v in root if k != "componentDefinitions")
            recolour(rest, args.source, args.target, pattern, counter)
        else:
            items = [item for item in definitions if str(pair(item, "key")[1]) == key]
            if not items:
                missed.append(spec_text)
                continue
            recolour(pair(items[0], "value")[1], args.source, args.target, pattern, counter)
        if not counter[0]:
            missed.append(spec_text)
        total += counter[0]
    out = []
    skin_format.dump(data, 0, out)
    path.write_text("".join(out) + "\n", encoding="utf-8")
    skin_format.format_file(path)
    print(f"skin-recolour: {total} labels {args.source} -> {args.target} in {args.file}")
    if missed:
        print("skin-recolour: no label matched: " + ", ".join(missed), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
