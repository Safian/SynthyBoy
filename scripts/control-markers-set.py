#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/control-markers-set.py SCREEN IMAGE X,Y...
A marker `-` is a control the photo does not show.
Gives the manual screen SCREEN (an id of docs/usermanual/controls/controls.json) the catalog photo IMAGE and writes one marker X,Y per
control row, in the order of the rows (the count must match). A catalog row of IMAGE without a capture is marked `pending`, so the
next capture shows the numbered preview before it is saved. Prints one summary line."""
import json, sys
from pathlib import Path

if len(sys.argv) < 4 or sys.argv[1] in ("-h", "--help"):
    sys.exit(__doc__)
root = Path(__file__).resolve().parent.parent
controls_path = root / "docs/usermanual/controls/controls.json"
catalog_path = root / "scripts/screen-catalog.json"
screen_id, image, points = sys.argv[1], sys.argv[2], [(None, None) if p == "-" else tuple(int(v) for v in p.split(",")) for p in sys.argv[3:]]
text = controls_path.read_text(encoding="utf-8")
data = json.loads(text)
screen = next((s for s in data["screens"] if s["id"] == screen_id), None)
if screen is None:
    sys.exit(f"error: no manual screen {screen_id}")
if len(points) != len(screen["controls"]):
    sys.exit(f"error: {screen_id} has {len(screen['controls'])} control rows, {len(points)} markers given: " + ", ".join(r[1] for r in screen["controls"]))
catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
row = next((r for r in catalog["screens"] if r["name"] == image), None)
if row is None:
    sys.exit(f"error: no catalog screen {image}")
# controls.json keeps one control row per line, so the rows are rewritten as text.
start = text.index(f'"id": "{screen_id}"')
end = text.index("]\n    }", start)
block = text[start:end]
block = block.replace('"image": null', f'"image": "{image}"', 1) if screen["image"] is None else block.replace(f'"image": "{screen["image"]}"', f'"image": "{image}"', 1)
for control, (x, y) in zip(screen["controls"], points):
    old = json.dumps(control, ensure_ascii=False)
    if old not in block:
        sys.exit(f"error: the row {control[1]} of {screen_id} is not on one line in controls.json")
    block = block.replace(old, json.dumps(control[:3] + [x, y] + control[5:], ensure_ascii=False), 1)
controls_path.write_text(text[:start] + block + text[end:], encoding="utf-8")
if "capture" not in row and not row.get("pending"):
    row["pending"] = True
    catalog_path.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
print(f"control-markers-set: {screen_id} uses {image}, {len(points)} markers")
