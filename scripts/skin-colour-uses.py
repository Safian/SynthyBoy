#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-colour-uses.py COLOUR|any [--skin-dir DIR] [--by-definition] [--keys REGEX]
Lists where the colour literal COLOUR (e.g. ffaab2d8) appears in skin/*.json: per file, the owning local definition key (or "<page>" outside a definition), the component name and type,
and for a Label its font height / label kind / text. With --by-definition only the count per definition. COLOUR "any" lists every Label with its colour; --keys keeps only the definitions whose key matches REGEX (re.search). Read only; exit 0."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path


def walk(node, file, owner, found):
    if isinstance(node, dict):
        local = node.get("componentDefinitions")
        if isinstance(local, dict):
            for item in local.get("localComponentDefinitions", []):
                walk(item["value"], file, item["key"], found)
            node = {key: value for key, value in node.items() if key != "componentDefinitions"}
        data = node.get("componentData")
        wanted = found["colour"]
        hit = isinstance(data, dict) and (data.get("type") == "Label" if wanted == "any" else wanted in json.dumps(data).split('"'))
        if hit and found["keys"].search(owner):
            style = data.get("data", {}).get("textStyle", {}) if isinstance(data.get("data"), dict) else {}
            detail = f"colour={style['colour']} h={style['font']['height']} kind={data['data'].get('type')} text={data['data'].get('text')!r}" if style else ""
            found["rows"].append((file, owner, data.get("name"), data.get("type"), detail))
        for key, value in node.items():
            if key != "componentData" or not isinstance(value, dict):
                walk(value, file, owner, found)
    elif isinstance(node, list):
        for value in node:
            walk(value, file, owner, found)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("colour")
    parser.add_argument("--skin-dir", default=str(Path(__file__).resolve().parent.parent / "skin"))
    parser.add_argument("--by-definition", action="store_true")
    parser.add_argument("--keys", default="")
    args = parser.parse_args()
    found = {"colour": args.colour, "rows": [], "keys": re.compile(args.keys)}
    for path in sorted(Path(args.skin_dir).glob("*.json")):
        walk(json.loads(path.read_text(encoding="utf-8")), path.name, "<page>", found)
    if args.by_definition:
        for (file, owner), count in sorted(Counter((row[0], row[1]) for row in found["rows"]).items()):
            print(f"{count:3d}  {file}  {owner}")
    else:
        for file, owner, name, kind, detail in found["rows"]:
            print(f"{file}  {owner}  {name!r}  {kind}  {detail}")
    print(f"skin-colour-uses: {len(found['rows'])} components hold {args.colour}")


if __name__ == "__main__":
    main()
