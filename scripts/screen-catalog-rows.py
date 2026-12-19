#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/screen-catalog-rows.py [--prepared] [NAME...]
One line per row of scripts/screen-catalog.json: name, capture view, the flags that make it a prepared screen (confirm_photo, list_open,
page_top, pending) and the state note of its manual entry (docs/usermanual/controls/controls.json). --prepared: only prepared rows."""
import json, sys
from pathlib import Path

if "-h" in sys.argv or "--help" in sys.argv:
    sys.exit(__doc__)
root = Path(__file__).resolve().parent.parent
rows = json.loads((root / "scripts" / "screen-catalog.json").read_text(encoding="utf-8"))["screens"]
notes = {s["image"]: s.get("note", "") for s in json.loads((root / "docs/usermanual/controls/controls.json").read_text(encoding="utf-8"))["screens"]}
names = [a for a in sys.argv[1:] if not a.startswith("-")]
for row in rows:
    flags = [k for k in ("confirm_photo", "list_open", "page_top", "pending") if row.get(k)]
    if (names and row["name"] not in names) or ("--prepared" in sys.argv and not flags):
        continue
    print(f'{row["name"]} | view {row.get("capture_view")} | {",".join(flags)} | {notes.get(row["name"], "")}')
