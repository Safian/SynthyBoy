#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-picture-history.py REV [--glob PATTERN]... [--dir skin] [--list]
Compares the pictures of the working tree (`--dir`, default skin) with the same names at git revision REV (`git show REV:<dir>/<name>`), for every name matching a --glob (default *.png).
One line per picture that is not equal: the sizes, the number of pixels whose RGB differs where the picture is visible (alpha > 0 in either), the largest RGB channel difference, the
number of pixels whose alpha differs and the bounding box of every difference. A picture that does not exist at REV is counted as new. Exit 0 when every compared picture is
RGBA-equal, 1 otherwise. --list also prints the equal ones."""
import argparse
import fnmatch
import io
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]


def at_revision(rev, path):
    result = subprocess.run(["git", "-C", str(ROOT), "show", f"{rev}:{path}"], capture_output=True)
    return Image.open(io.BytesIO(result.stdout)).convert("RGBA") if result.returncode == 0 else None


def compare(old, new):
    """(rgb differing pixels, largest rgb channel difference, alpha differing pixels, box) of two RGBA pictures of one size; the RGB of a fully transparent pixel counts for nothing."""
    diff = ImageChops.difference(old, new)
    rgb_pixels, rgb_max, alpha_pixels = 0, 0, 0
    old_data, new_data, diff_data = old.load(), new.load(), diff.load()
    for y in range(old.height):
        for x in range(old.width):
            d = diff_data[x, y]
            if d[3]:
                alpha_pixels += 1
            if (old_data[x, y][3] or new_data[x, y][3]) and max(d[:3]):
                rgb_pixels += 1
                rgb_max = max(rgb_max, max(d[:3]))
    r, g, b, a = diff.split()
    return rgb_pixels, rgb_max, alpha_pixels, ImageChops.lighter(ImageChops.lighter(r, g), ImageChops.lighter(b, a)).getbbox()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rev")
    parser.add_argument("--glob", action="append")
    parser.add_argument("--dir", default="skin")
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    patterns = args.glob or ["*.png"]
    names = sorted(p.name for p in (ROOT / args.dir).glob("*.png") if any(fnmatch.fnmatch(p.name, pattern) for pattern in patterns))
    different, new, equal = 0, 0, 0
    for name in names:
        old = at_revision(args.rev, f"{args.dir}/{name}")
        if old is None:
            new += 1
            continue
        current = Image.open(ROOT / args.dir / name).convert("RGBA")
        if old.size != current.size:
            different += 1
            print(f"{name}: size {old.size} -> {current.size}")
            continue
        rgb_pixels, rgb_max, alpha_pixels, box = compare(old, current)
        if box is None:
            equal += 1
            if args.list:
                print(f"{name}: equal")
            continue
        different += 1
        print(f"{name}: {old.width}x{old.height}, rgb differs in {rgb_pixels} px (largest channel {rgb_max}), alpha differs in {alpha_pixels} px, box {box}")
    print(f"skin-picture-history: {len(names)} pictures, {equal} equal, {different} different, {new} new at {args.rev}")
    return 1 if different else 0


if __name__ == "__main__":
    sys.exit(main())
