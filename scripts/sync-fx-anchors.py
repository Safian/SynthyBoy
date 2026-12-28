#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/sync-fx-anchors.py [--check]
Sets the slot number in the anchors of the effect pages (scripts/control-anchors.json) from the cell table of shell-mpc/ui/fx_layout.h: a manual row is
matched to its cell by the caption. Run scripts/sync-control-markers.py after it. --check writes nothing and exits 1 when an anchor is stale."""
import argparse
import importlib.util
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LAYOUT = ROOT / "shell-mpc/ui/fx_layout.h"
ANCHORS = ROOT / "scripts/control-anchors.json"


def arguments(text, start):
    """The top level arguments of the call whose opening parenthesis is at `start`."""
    depth, item, out, i, quoted = 0, "", [], start, False
    while True:
        ch = text[i]
        quoted ^= ch == '"'
        if not quoted and ch in "()":
            depth += 1 if ch == "(" else -1
            if depth == 0:
                return out + [item.strip()]
        if not quoted and ch == "," and depth == 1:
            out.append(item.strip())
            item = ""
        elif depth > 1 or ch != "(":
            item += ch
        i += 1


def pages():
    """{(effect, tab): {caption: slot}}"""
    text = re.sub(r"//[^\n]*", "", LAYOUT.read_text())
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    out = {}
    effects = [(m.start(), m.group(1)) for m in re.finditer(r'Layout \{ [\w:]+, "([^"]+)"', text)]
    for at, effect in effects:
        end = min([p for p, _ in effects if p > at], default=len(text))
        for m in re.finditer(r"\bpan \(", text[at:end]):
            cells = arguments(text, at + m.end() - 1)
            slots = {}
            for slot, cell in enumerate(cells[2:], 1):
                for caption in [c for c in re.findall(r'"([^"]*)"', cell) if c == c.upper()]:
                    slots[caption] = slot
                if re.match(r"\s*rate \(", cell):   # the shared dial of the rate and the division; its caption is the default of rate()
                    slots.setdefault("RATE", slot)
                if "filterDrive" in cell:
                    slots["DRIVE"] = slot
                if "filterVar" in cell:
                    slots["VAR"] = slot
            out[effect, cells[0].strip('"')] = slots
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true")
    check = parser.parse_args().check
    slug = lambda s: re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-")
    table = {}
    for (effect, tab), slots in pages().items():
        name = f"fx-{slug(effect)}"
        table[f"{name}-{slug(tab)}"] = slots
        if tab == "MAIN":
            table[name] = slots
    table["fx-compressor-bands"] = table["fx-compressor-band"]
    table["fx-distortion-filter"] = table["fx-distortion"]
    table["fx-fx-filter-formant"] = table["fx-fx-filter"]
    table["fx"] = {k.capitalize(): v for k, v in table["fx-distortion"].items()}
    table["fx-splitter"] = {k.capitalize(): v for k, v in table["fx-splitter-l-m-h"].items()}
    data = json.loads(ANCHORS.read_text())
    stale = 0
    for screen, rows in data["screens"].items():
        for label, anchor in rows.items():
            found = re.search(r"\bSlot (\d+)\b", anchor[2])
            if not screen.startswith("fx") or not found:
                continue
            slot = table.get(screen, {}).get(label)
            if slot is None:
                sys.exit(f"sync-fx-anchors: {screen}: no cell for {label}")
            if slot != int(found.group(1)):
                stale += 1
                print(f"{screen}: {label}: slot {found.group(1)} -> {slot}")
                anchor[2] = anchor[2][:found.start(1)] + str(slot) + anchor[2][found.end(1):]
    if stale and not check:
        spec = importlib.util.spec_from_file_location("markers", ROOT / "scripts/sync-control-markers.py")
        markers = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(markers)
        markers.write_anchors(ANCHORS, data)
    print(f"sync-fx-anchors: {stale} anchor(s) {'stale' if check else 'updated'}")
    return 1 if check and stale else 0


if __name__ == "__main__":
    sys.exit(main())
