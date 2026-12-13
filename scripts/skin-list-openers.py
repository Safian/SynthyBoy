#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-list-openers.py TAB... [--skin-dir DIR]
Prints every `ListOpen` Button (the transparent hit button that opens a list) under the tab TAB (a tabName of TUI.json) as one line: its absolute rectangle on the 1280x800 page ("x y w h", the
Proportional bounds of nested instances multiplied through), its centre, and the instance path. Gates are ignored (a listed opener may be hidden on the page). Read only; exit 1 when a tab is missing."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import importlib.util

_spec = importlib.util.spec_from_file_location("skin_def", Path(__file__).resolve().parent / "skin-def.py")
skin_def = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(skin_def)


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tabs", nargs="+")
    parser.add_argument("--skin-dir", default=str(Path(__file__).resolve().parent.parent / "skin"))
    args = parser.parse_args()
    import json
    defs = {key: value[1] for key, value in skin_def.definitions(args.skin_dir).items()}
    tui = json.loads((Path(args.skin_dir) / "TUI.json").read_text(encoding="utf-8"))
    tabs = {tab["tabName"]: tab for tab in tui["pageData"]["tabs"]}
    status = 0
    for name in args.tabs:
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


if __name__ == "__main__":
    sys.exit(main())
