#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: skin-add-aliases.py FILE PLACEMENT:KEY:TEMPLATE... [--dry-run]

Adds one handle alias to named tile placements of a skin definition file. TEMPLATE may contain {N}, the parameter number of the placement's Kind1 alias.
Example: skin-add-aliases.py skin/defs_osc.json c2_r2:KindDial:'RangedEnabling/1/2/22/Parameter {N}'
A placement that already has the key is left alone. The file is written in its own format (the round trip is checked first)."""
import json
import re
import sys


def main(argv):
    dry = "--dry-run" in argv
    args = [a for a in argv[1:] if a != "--dry-run"]
    if len(args) < 2 or args[0] in ("-h", "--help"):
        print(__doc__)
        return 0 if args and args[0] in ("-h", "--help") else 1
    path, specs = args[0], args[1:]
    text = open(path, encoding="utf-8").read()
    data = json.loads(text)
    if json.dumps(data, indent=1, ensure_ascii=False) + ("\n" if text.endswith("\n") else "") != text:
        print(f"{path}: the file is not in the canonical JSON format; refusing to rewrite it")
        return 1
    wanted = {}
    for spec in specs:
        name, key, template = spec.split(":", 2)
        wanted.setdefault(name, []).append((key, template))
    done = set()

    def walk(node):
        if isinstance(node, dict):
            cd = node.get("componentData")
            if isinstance(cd, dict) and cd.get("name") in wanted and "handle remapping" in node:
                entries = node["handle remapping"]["map"]
                have = {e["key"] for e in entries}
                kind1 = next((e["value"] for e in entries if e["key"] == "Kind1"), "")
                number = re.search(r"Parameter (\d+)$", kind1)
                for key, template in wanted[cd["name"]]:
                    if key in have:
                        continue
                    if number is None:
                        raise SystemExit(f"{cd['name']}: no Kind1 alias to take the parameter number from")
                    entries.append({"key": key, "value": template.replace("{N}", number.group(1))})
                    done.add((cd["name"], key))
            for value in node.values():
                walk(value)
        elif isinstance(node, list):
            for value in node:
                walk(value)

    walk(data)
    if not dry and done:
        open(path, "w", encoding="utf-8").write(json.dumps(data, indent=1, ensure_ascii=False) + ("\n" if text.endswith("\n") else ""))
    print(f"{path}: {len(done)} alias(es) {'would be ' if dry else ''}added")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
