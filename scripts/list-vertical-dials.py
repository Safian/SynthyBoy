#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/list-vertical-dials.py [--check] [--all] [--designs]
Lists every dial cell of the skin (a definition of skin/defs_*.json or skin/TUI.json that holds a rotary dial and labels of the same parameter) whose labels are
stacked with the knob, and says whether it follows the standard vertical layout: caption above the knob, value below it (components/AGENTS.md).
--all also lists the cells with labels beside the knob. --designs prints the distinct looks of the stacked cells (knob diameter, caption and value font height, colour, case). --check exits 1 when a stacked cell breaks the layout."""
import json, sys
from pathlib import Path

SKIN = Path(__file__).resolve().parent.parent / "skin"


def rect(part):
    return tuple(int(float(v)) for v in part["bounds"]["bounds"].split())


def look(label):
    """The text look of a label: font height, colour, case (the part a reskin changes)."""
    if label is None:
        return None
    style = label["componentData"]["data"]["textStyle"]
    return (style["font"].get("height"), style.get("colour"), style.get("case"))


def cells(node, found):
    if isinstance(node, dict):
        if "key" in node and isinstance(node.get("value"), dict) and "componentsData" in node["value"]:
            found.append((node["key"], node["value"]["componentsData"]))
        for value in node.values():
            cells(value, found)
    elif isinstance(node, list):
        for value in node:
            cells(value, found)


def main():
    bad, rows = 0, []
    for file in sorted(SKIN.glob("*.json")):
        found = []
        try:
            cells(json.loads(file.read_text(encoding="utf-8")), found)
        except ValueError:
            continue
        for key, parts in found:
            # A cell can also embed a raw SDK dial without a rotaryDial wrapper.
            knobs = [part for part in parts if (data := part["componentData"])["type"].startswith("rotaryDial")
                     or (data["type"] == "Knob" and data.get("data", {}).get("knobType") in ("RotatingImage", "FilmStrip"))]
            labels = [p for p in parts if p["componentData"]["type"] == "Label" and isinstance(p["componentData"].get("data"), dict)]
            for knob in knobs:
                kx, ky, kw, kh = rect(knob)
                # the labels of this knob: the nearest caption and value whose box overlaps the knob horizontally (stacked) or starts right of it (side)
                def nearest(kinds, side):
                    best = None
                    for label in labels:
                        data = label["componentData"]["data"]
                        # Filter axes publish their changing caption through a separate Value label.
                        kind = "Name" if data.get("handleName") == "Caption" else data.get("type")
                        if kind not in kinds:
                            continue
                        lx, ly, lw, lh = rect(label)
                        stacked = lx < kx + kw and lx + lw > kx and (ly + lh <= ky + 2 or ly >= ky + kh - 2)
                        beside = lx >= kx + kw and ly < ky + kh and ly + lh > ky and lx - (kx + kw) < 40
                        if (beside if side else stacked):
                            gap = max(ky - (ly + lh), ly - (ky + kh), lx - (kx + kw) if side else 0, 0)
                            if gap <= 60 and (best is None or gap < best[0]):
                                best = (gap, label)
                    return best[1] if best else None
                if nearest(("Name", "Text", "Value"), True) is not None:
                    rows.append(("side ", file.name, key, (kx, ky, kw, kh), None, None))
                    continue
                name, value = nearest(("Name", "Text"), False), nearest(("Value",), False)
                if name is None and value is None:
                    continue
                ok = (name is None or rect(name)[1] + rect(name)[3] <= ky + 2) and (value is None or rect(value)[1] >= ky + kh - 2)
                bad += not ok
                rows.append(("ok   " if ok else "WRONG", file.name, key, (kx, ky, kw, kh), rect(name) if name else None, rect(value) if value else None, look(name), look(value)))
    if "--designs" in sys.argv:   # the distinct designs of the stacked cells: knob diameter, caption look, value look, and the cells of each
        designs = {}
        for row in rows:
            if row[0] != "side ":
                designs.setdefault((row[3][2],) + row[6:], []).append(row[2])
        for design, keys in sorted(designs.items(), key=str):
            print(design, len(keys), " ".join(sorted(set(keys))[:6]))
        print(f"{len(designs)} designs")
        return 0
    for row in rows:
        if row[0] != "side " or "--all" in sys.argv:
            print(*row)
    print(f"{sum(r[0] == 'ok   ' for r in rows)} standard, {bad} not standard, {sum(r[0] == 'side ' for r in rows)} with side labels")
    return 1 if bad and "--check" in sys.argv else 0


if __name__ == "__main__":
    sys.exit(main())
