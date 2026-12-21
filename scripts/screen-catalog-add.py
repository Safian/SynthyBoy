#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/screen-catalog-add.py --view VIEW --tabs TABS [--after NAME] NAME=TITLE...
       scripts/screen-catalog-add.py --remove NAME...
Adds prepared screens to scripts/screen-catalog.json: one row per NAME=TITLE with the capture view VIEW, the skin tab TABS, page_top 0
and confirm_photo (a state the tool cannot tell apart, so the photo is looked at before it is saved). The rows go after the row
NAME of --after (default: the end). A name that is already in the catalog is left as it is. Prints the number of rows added.
--remove takes the named rows out again, but only rows that carry no capture."""
import argparse, json
from pathlib import Path

parser = argparse.ArgumentParser(usage=__doc__)
parser.add_argument("--remove", action="store_true")
parser.add_argument("--view")
parser.add_argument("--tabs")
parser.add_argument("--after")
parser.add_argument("rows", nargs="+")
args = parser.parse_args()
path = Path(__file__).resolve().parent / "screen-catalog.json"
catalog = json.loads(path.read_text(encoding="utf-8"))
screens = catalog["screens"]
known = {row["name"] for row in screens}
at = len(screens) if args.after is None else next(i for i, row in enumerate(screens) if row["name"] == args.after) + 1
added = 0
if args.remove:
    catalog["screens"] = [row for row in screens if row["name"] not in args.rows or "capture" in row]
    path.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    raise SystemExit(f"screen-catalog-add: {len(screens) - len(catalog['screens'])} rows removed")
for item in args.rows:
    name, title = item.split("=", 1)
    if name in known:
        continue
    screens.insert(at + added, {"name": name, "title": title, "capture_view": args.view, "skin_tabs": args.tabs, "page_top": 0, "confirm_photo": True})
    added += 1
path.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
print(f"screen-catalog-add: {added} rows added")
