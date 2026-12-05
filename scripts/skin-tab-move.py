#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Move one component inside the paint order of the tabs of skin/TUI.json (the host paints the components of a tab in list order, the last one on top).

usage: python3 scripts/skin-tab-move.py --tabs TAB_REGEX --move NAME --before NAME_REGEX [--skin skin/TUI.json] [--check]
  --tabs     regular expression matched (re.fullmatch) against the tabName of the tabs to change
  --move     the exact component name to move (one per tab)
  --before   regular expression (re.fullmatch) of the component name in front of which it is placed (the first match); the name may contain the tab's own names
  --check    change nothing, only say what would move
Writes the file with skin-format.py's own formatter (only the moved lines change). Quiet on success: one summary line; exit 1 with the reason on an error.
Safe to run twice: a component that already stands in front of the target stays.
"""
import argparse
import importlib.util
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("skin_format", ROOT / "scripts" / "skin-format.py")
skin_format = importlib.util.module_from_spec(spec)
spec.loader.exec_module(skin_format)


def get(obj, key):
    for k, v in obj:
        if k == key:
            return v
    raise KeyError(key)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tabs", required=True)
    ap.add_argument("--move", required=True)
    ap.add_argument("--before", required=True)
    ap.add_argument("--skin", default=str(ROOT / "skin" / "TUI.json"))
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    path = Path(args.skin)
    data = skin_format.loads(path.read_text(encoding="utf-8"))
    tabs = get(get(data, "pageData"), "tabs") if any(k == "pageData" for k, _ in data) else get(data, "tabs")
    tab_re, before_re = re.compile(args.tabs), re.compile(args.before)
    moved = untouched = 0
    for tab in tabs:
        name = str(get(tab, "tabName"))
        if not tab_re.fullmatch(name):
            continue
        comps = get(get(tab, "componentDefinition"), "componentsData")
        names = [str(get(get(c, "componentData"), "name")) for c in comps]
        if names.count(args.move) != 1:
            sys.exit(f"skin-tab-move: tab {name!r}: {names.count(args.move)} components named {args.move!r} (need exactly 1)")
        src = names.index(args.move)
        dst = next((i for i, n in enumerate(names) if before_re.fullmatch(n)), None)
        if dst is None:
            sys.exit(f"skin-tab-move: tab {name!r}: no component matches --before {args.before!r}")
        if src < dst:
            untouched += 1
            continue
        comps.insert(dst, comps.pop(src))
        moved += 1
    if not args.check and moved:
        out = []
        skin_format.dump(data, 0, out)
        path.write_text("".join(out) + "\n", encoding="utf-8")
    print(f"skin-tab-move: {moved} tab(s) {'would move' if args.check else 'moved'}, {untouched} already in order")


if __name__ == "__main__":
    main()
