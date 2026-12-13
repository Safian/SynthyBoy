#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-picture-replacements.py REV [--dir skin] [--all]
Pairs the pictures a definition of skin/defs_*.json shows now with the ones the SAME definition key, component name and image field showed at git revision REV, and compares
every pair whose picture NAME changed pixel by pixel (the old picture is read with `git show REV:<dir>/<name>`). One line per pair that is not RGBA-equal: definition,
component, field, old -> new name, the sizes, the number of visible pixels whose RGB differs, the largest channel difference and the number of pixels whose alpha differs.
The last line counts the pairs compared, equal, different and the definitions or components that exist only on one side. --all also prints the equal pairs.
Exit 0 when every compared pair is equal, 1 otherwise."""
import argparse
import io
import json
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
IMAGE_FIELDS = ("image", "onImage", "offImage", "filmStrip", "thumbImage", "revealedImage", "selectedImage")


def git_show(rev, path):
    result = subprocess.run(["git", "-C", str(ROOT), "show", f"{rev}:{path}"], capture_output=True)
    return result.stdout if result.returncode == 0 else None


def definition_files(rev, directory):
    names = subprocess.run(["git", "-C", str(ROOT), "ls-tree", "--name-only", rev, f"{directory}/"], capture_output=True, text=True).stdout.split()
    return [name for name in names if name.endswith(".json") and Path(name).name.startswith("defs_")]


def images_of(data):
    """{(definition key, component name, field): picture name} of one defs file."""
    found = {}
    for definition in data["componentDefinitions"]["localComponentDefinitions"]:
        background = definition["value"].get("backgroundData", {})
        for state in ("focussed", "unfocussed"):
            name = background.get(state, {}).get("image")
            if name:
                found[(definition["key"], "<background>", state)] = name
        for component in definition["value"].get("componentsData", []):
            data_ = component["componentData"].get("data", {})
            for field in IMAGE_FIELDS:
                if isinstance(data_.get(field), str) and data_[field]:
                    found[(definition["key"], component["componentData"]["name"], field)] = data_[field]
    return found


def collect(rev, directory):
    found = {}
    for path in definition_files(rev, directory) if rev else sorted(str(p.relative_to(ROOT)) for p in (ROOT / directory).glob("defs_*.json")):
        raw = git_show(rev, path) if rev else (ROOT / path).read_bytes()
        for key, name in images_of(json.loads(raw)).items():
            found[(Path(path).name,) + key] = name
    return found


def load(rev, directory, name):
    raw = git_show(rev, f"{directory}/{name}") if rev else (ROOT / directory / name).read_bytes()
    return Image.open(io.BytesIO(raw)).convert("RGBA") if raw else None


def difference(old, new):
    diff = ImageChops.difference(old, new)
    old_data, new_data, diff_data = old.load(), new.load(), diff.load()
    rgb_pixels, rgb_max, alpha_pixels = 0, 0, 0
    for y in range(old.height):
        for x in range(old.width):
            d = diff_data[x, y]
            alpha_pixels += 1 if d[3] else 0
            if (old_data[x, y][3] or new_data[x, y][3]) and max(d[:3]):
                rgb_pixels += 1
                rgb_max = max(rgb_max, max(d[:3]))
    return rgb_pixels, rgb_max, alpha_pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rev")
    parser.add_argument("--dir", default="skin")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--pair", nargs=2, action="append", default=[], metavar=("OLD", "NEW"), help="also compare picture OLD at REV with picture NEW (a replacement whose slot moved)")
    args = parser.parse_args()
    old, new = collect(args.rev, args.dir), collect(None, args.dir)
    compared, equal, different, one_sided, missing = 0, 0, 0, 0, 0
    seen = set()
    one_sided = sum(1 for slot in new if slot not in old)
    explicit = [(("explicit", "-", "-", "-"), a, b) for a, b in args.pair]
    slots = [(slot, old.get(slot), new[slot]) for slot in sorted(new) if slot in old] + explicit
    for slot, old_name, new_name in slots:
        if old_name == new_name or (old_name, new_name) in seen:
            continue
        seen.add((old_name, new_name))
        before, after = load(args.rev, args.dir, old_name), load(None, args.dir, new_name)
        if before is None or after is None:
            missing += 1
            continue
        compared += 1
        if before.size != after.size:
            different += 1
            print(f"{slot[1]} / {slot[2]} / {slot[3]}: {old_name} -> {new_name}: size {before.size} -> {after.size}")
            continue
        rgb_pixels, rgb_max, alpha_pixels = difference(before, after)
        if rgb_pixels or alpha_pixels:
            different += 1
            print(f"{slot[1]} / {slot[2]} / {slot[3]}: {old_name} -> {new_name} ({before.width}x{before.height}): rgb differs in {rgb_pixels} px (largest {rgb_max}), alpha in {alpha_pixels} px")
        else:
            equal += 1
            if args.all:
                print(f"{slot[1]} / {slot[2]} / {slot[3]}: {old_name} -> {new_name}: equal")
    tree = subprocess.run(["git", "-C", str(ROOT), "ls-tree", "--name-only", args.rev, f"{args.dir}/"], capture_output=True, text=True).stdout.split()
    existed = {Path(name).name for name in tree}
    used = {name for slot, name in new.items() if slot in old}
    unpaired = sorted(name for name in set(new.values()) if name not in existed and name not in used)
    if unpaired:
        print(f"pictures new since {args.rev} whose slot has no old picture to pair ({len(unpaired)}): {' '.join(unpaired)}")
    print(f"skin-picture-replacements: {compared} renamed pairs compared, {equal} equal, {different} different, {missing} with a picture missing, {one_sided} slots only on one side")
    return 1 if different else 0


if __name__ == "__main__":
    sys.exit(main())
