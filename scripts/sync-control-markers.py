#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/sync-control-markers.py [--check] [--controls PATH] [--anchors PATH] [--skin DIR]
       scripts/sync-control-markers.py --suggest SCREEN TAB [--near N]
       scripts/sync-control-markers.py --adopt SCREEN TAB [--within N]
       scripts/sync-control-markers.py --adopt-catalog [--within N] [--catalog PATH]
       scripts/sync-control-markers.py --set SCREEN LABEL TAB PATH | --drop SCREEN LABEL...
Computes the x, y marker of the manual control rows named in control-anchors.json from the place of their skin instance and writes them into controls.json
(--check: writes nothing, prints the rows that differ, exit 1 when there is one).

An anchor is {screen id: {row label: [FILE, DEFINITION, INSTANCE]}}: the instance INSTANCE of the definition DEFINITION in skin/FILE, or
[\"TUI.json\", TAB, \"A > B > C\"]: the instance reached from the tab TAB of skin/TUI.json through the instance names A, B, C (every nested definition expanded; the path may name several parts when they stand at one place).
The marker of a dial cell is a quarter of the knob in from the knob's upper left corner; of every other part its centre; plus the anchors' `origin`.

--suggest: for every row of SCREEN the parts of TAB whose marker is nearest to the row's present marker (distance, rectangle, path). Read only.
--adopt: adds a [\"TUI.json\", TAB, path] anchor for every row of SCREEN that has none, whose label is unique on the screen and whose present marker is within
N (default 6) of the marker of a part of TAB (of several such parts the outermost, then the nearest), or stands on the knob of a dial cell
(--knob-margin M: at most M outside it, default 4; of the cells of several states the first of the skin). Prints what it added and what it left.
--adopt-catalog: --adopt for every screen of the screen catalogue that names its tabs (`skin_tabs`; the first tab a pattern matches).
--set SCREEN LABEL TAB PATH: writes one anchor by hand (the path must name one place). --drop SCREEN LABEL...: removes anchors (the rows keep their markers)."""
import argparse
import fnmatch
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SEP = " > "


def fail(message):
    print(f"error: {message}", file=sys.stderr)
    sys.exit(1)


class Skin:
    def __init__(self, directory):
        self.dir = Path(directory)
        self.files = {}
        self.defs = {}
        for path in sorted(self.dir.glob("defs_*.json")):
            for entry in self.local(path.name):
                self.defs[entry["key"]] = entry["value"]
        self._trees = {}

    def load(self, name):
        if name not in self.files:
            path = self.dir / name
            if not path.is_file():
                fail(f"skin file {name!r} not found")
            self.files[name] = json.loads(path.read_text(encoding="utf-8"))
        return self.files[name]

    def local(self, name):
        return self.load(name).get("componentDefinitions", {}).get("localComponentDefinitions", [])

    @staticmethod
    def rect(part):
        return tuple(int(float(v)) for v in part["bounds"]["bounds"].split()[:4])

    def knob(self, part, ox=0, oy=0):
        """The knob rectangle of a dial cell whose parent starts at (ox, oy); None for every other part."""
        x, y, _, _ = self.rect(part)
        for child in self.defs.get(part["componentData"]["type"], {}).get("componentsData", []):
            if child["componentData"]["type"].startswith("rotaryDial"):
                cx, cy, cw, ch = self.rect(child)
                return ox + x + cx, oy + y + cy, cw, ch
        return None

    def marker(self, part, ox=0, oy=0):
        """The marker of a part whose parent starts at (ox, oy): a quarter into the knob of a dial cell, else the centre."""
        knob = self.knob(part, ox, oy)
        if knob:
            return knob[0] + knob[2] // 4, knob[1] + knob[3] // 4
        x, y, w, h = self.rect(part)
        return ox + x + w // 2, oy + y + h // 2

    def tab_parts(self, tab):
        """Every part of a tab with its nested definitions expanded, in the order of the skin: [(path, marker, rectangle on the tab, knob rectangle or None)]."""
        if tab not in self._trees:
            tabs = {t["tabName"]: t for t in self.load("TUI.json")["pageData"]["tabs"]}
            if tab not in tabs:
                fail(f"no tab {tab!r} in TUI.json; tabs: {', '.join(tabs)}")
            defs = dict(self.defs)
            for entry in self.local("TUI.json"):
                defs.setdefault(entry["key"], entry["value"])
            out = []

            def walk(components, ox, oy, path):
                for part in components:
                    x, y, w, h = self.rect(part)
                    here = path + [part["componentData"]["name"]]
                    out.append((SEP.join(here), self.marker(part, ox, oy), (ox + x, oy + y, w, h), self.knob(part, ox, oy)))
                    walk(defs.get(part["componentData"]["type"], {}).get("componentsData", []), ox + x, oy + y, here)

            walk(tabs[tab]["componentDefinition"]["componentsData"], 0, 0, [])
            self._trees[tab] = out
        return self._trees[tab]

    def anchor_marker(self, entry):
        file_name, key, name = entry
        if file_name == "TUI.json":
            found = {marker for path, marker, _, _ in self.tab_parts(key) if path == name}
            if len(found) != 1:
                fail(f"path {name!r} names {len(found)} places of the tab {key!r}")
            return found.pop()
        definition = next((e["value"] for e in self.local(file_name) if e["key"] == key), None)
        if definition is None:
            fail(f"definition {key!r} not found in {file_name!r}")
        parts = [p for p in definition["componentsData"] if p["componentData"]["name"] == name]
        if not parts:
            fail(f"instance {name!r} not found in definition {key!r}")
        return self.marker(parts[0])


def screen_rows(lines, screen_id):
    """{label: [(line index, row)]} of the control rows of a screen, read from the text of controls.json."""
    start = next((i for i, line in enumerate(lines) if line == f'      "id": "{screen_id}",'), None)
    if start is None:
        fail(f"screen id {screen_id!r} not found in controls.json")
    rows = {}
    for i in range(start + 1, len(lines)):
        if lines[i].startswith('      "id": '):
            break
        text = lines[i].strip().rstrip(",")
        if text.startswith('["') and text.endswith("]"):
            row = json.loads(text)
            if len(row) >= 5:
                rows.setdefault(row[1], []).append((i, row))
    return rows


def adopt(skin, anchors, lines, screen_id, tab, within, knob_margin):
    origin = anchors["origin"]
    table = anchors["screens"].setdefault(screen_id, {})
    parts = skin.tab_parts(tab)
    places = {}
    for path, marker, _, _ in parts:
        places.setdefault(path, set()).add(marker)
    # a part can be adopted when its path names one place and it has an area
    parts = [part for part in parts if len(places[part[0]]) == 1 and part[2][2] > 1 and part[2][3] > 1]
    places_of = {part[0]: part[1] for part in parts}
    added, left = 0, []
    for label, found in screen_rows(lines, screen_id).items():
        if label in table:
            continue
        row = found[0][1]
        if len(found) != 1 or row[3] is None or row[4] is None:
            left.append(label)
            continue
        near = sorted((path.count(SEP), dist, path) for dist, path in ((abs(m[0] + origin[0] - row[3]) + abs(m[1] + origin[1] - row[4]), path)
                                                                   for path, m, _, _ in parts) if dist <= within)
        if not near:
            # the marker stands on a knob: its dial cell (the outermost; of the cells of several states the first of the skin); knobs at different places under it: none
            px, py = row[3] - origin[0], row[4] - origin[1]
            near = sorted((path.count(SEP), index, path) for index, (path, _, _, knob) in enumerate(parts) if knob
                          and knob[0] - knob_margin <= px <= knob[0] + knob[2] + knob_margin and knob[1] - knob_margin <= py <= knob[1] + knob[3] + knob_margin)
            if len({places_of[path] for _, _, path in near}) > 1:
                near = []
        if not near:
            left.append(label)
            continue
        table[label] = ["TUI.json", tab, near[0][2]]
        added += 1
    print(f"{screen_id} ({tab}): {added} anchor(s) added, {len(left)} row(s) left" + (": " + ", ".join(left) if left else ""))
    return added


def write_anchors(path, anchors):
    out = ['{', ' "origin": %s,' % json.dumps(anchors["origin"]), ' "screens": {']
    screens = [(k, v) for k, v in anchors["screens"].items() if v]
    for s, (screen_id, table) in enumerate(screens):
        out.append("  %s: {" % json.dumps(screen_id))
        rows = list(table.items())
        out += ["   %s: %s%s" % (json.dumps(label, ensure_ascii=False), json.dumps(entry, ensure_ascii=False), "," if i + 1 < len(rows) else "")
                for i, (label, entry) in enumerate(rows)]
        out.append("  }" + ("," if s + 1 < len(screens) else ""))
    out += [" }", "}", ""]
    path.write_text("\n".join(out), encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="report differences without writing")
    ap.add_argument("--controls", default=str(ROOT / "docs/usermanual/controls/controls.json"))
    ap.add_argument("--anchors", default=str(ROOT / "scripts/control-anchors.json"))
    ap.add_argument("--skin", default=str(ROOT / "skin"))
    ap.add_argument("--catalog", default=str(ROOT / "scripts/screen-catalog.json"))
    ap.add_argument("--suggest", nargs=2, metavar=("SCREEN", "TAB"))
    ap.add_argument("--adopt", nargs=2, metavar=("SCREEN", "TAB"))
    ap.add_argument("--adopt-catalog", action="store_true")
    ap.add_argument("--set", nargs=4, metavar=("SCREEN", "LABEL", "TAB", "PATH"))
    ap.add_argument("--drop", nargs="+", metavar="SCREEN_LABEL")
    ap.add_argument("--near", type=int, default=3)
    ap.add_argument("--within", type=int, default=6)
    ap.add_argument("--knob-margin", type=int, default=4)
    args = ap.parse_args()

    controls_path, anchors_path = Path(args.controls), Path(args.anchors)
    anchors = json.loads(anchors_path.read_text(encoding="utf-8"))
    origin = anchors["origin"]
    skin = Skin(args.skin)
    controls_text = controls_path.read_text(encoding="utf-8")
    lines = controls_text.split("\n")

    if args.suggest:
        screen_id, tab = args.suggest
        for label, found in screen_rows(lines, screen_id).items():
            for _, row in found:
                if row[3] is None or row[4] is None:
                    continue
                print(f"{label!r} at {row[3]},{row[4]}")
                near = sorted((abs(m[0] + origin[0] - row[3]) + abs(m[1] + origin[1] - row[4]), path, rect) for path, m, rect, _ in skin.tab_parts(tab))
                for dist, path, rect in near[:args.near]:
                    print(f"    {dist:4d} {rect} {path}")
        return

    if args.set or args.drop:
        if args.set:
            anchors["screens"].setdefault(args.set[0], {})[args.set[1]] = ["TUI.json", args.set[2], args.set[3]]
            skin.anchor_marker(anchors["screens"][args.set[0]][args.set[1]])
        for label in (args.drop or [])[1:]:
            if anchors["screens"].get(args.drop[0], {}).pop(label, None) is None:
                fail(f"no anchor {label!r} in screen {args.drop[0]!r}")
        write_anchors(anchors_path, anchors)
        return

    if args.adopt or args.adopt_catalog:
        jobs = [tuple(args.adopt)] if args.adopt else []
        if args.adopt_catalog:
            tabs = [t["tabName"] for t in skin.load("TUI.json")["pageData"]["tabs"]]
            known = {line.split('"')[3] for line in lines if line.startswith('      "id": ')}
            for screen in json.loads(Path(args.catalog).read_text(encoding="utf-8"))["screens"]:
                match = [t for t in tabs if fnmatch.fnmatchcase(t, screen.get("skin_tabs", ""))]
                if match and screen["name"] in known:
                    jobs.append((screen["name"], match[0]))
        total = sum(adopt(skin, anchors, lines, screen_id, tab, args.within, args.knob_margin) for screen_id, tab in jobs)
        write_anchors(anchors_path, anchors)
        print(f"sync-control-markers: {total} anchor(s) added to {anchors_path.name}")
        return

    updates = []
    for screen_id, table in anchors["screens"].items():
        rows = screen_rows(lines, screen_id)
        for label, entry in table.items():
            found = rows.get(label, [])
            if len(found) != 1:
                fail(f"label {label!r} matches {len(found)} rows in screen {screen_id!r}")
            index, row = found[0]
            x, y = skin.anchor_marker(entry)
            if (row[3], row[4]) != (x + origin[0], y + origin[1]):
                updates.append((screen_id, label, index, row[3], row[4], x + origin[0], y + origin[1]))

    if args.check:
        for screen_id, label, _, old_x, old_y, x, y in updates:
            print(f"{screen_id}: {label}: {old_x}, {old_y} -> {x}, {y}")
        sys.exit(1 if updates else 0)
    for _, _, index, _, _, x, y in updates:
        # only the two numbers at the end of the row change
        lines[index] = re.sub(r'(, )(\d+|null)(, )(\d+|null)(\]\s*)(,?)$', lambda m: f"{m.group(1)}{x}{m.group(3)}{y}{m.group(5)}{m.group(6)}", lines[index])
    if updates:
        controls_path.write_text("\n".join(lines), encoding="utf-8")
    print(f"sync-control-markers: {len(updates)} marker(s) updated")


if __name__ == "__main__":
    main()
