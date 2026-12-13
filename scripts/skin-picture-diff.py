#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-picture-diff.py A.png B.png [A2.png B2.png ...] [--sheet OUT.png] [--crop-a "X Y W H"] [--rows]
Compares pictures pair by pair, pixel by pixel (RGBA): one line per pair with the sizes, the number of differing pixels, the largest channel difference and the bounding box of the
differences. With --sheet: one picture showing every pair side by side (A left, B right) on the page ground. Exit 0 when every pair is pixel-equal, 1 otherwise."""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageChops


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pictures", nargs="+")
    parser.add_argument("--sheet")
    parser.add_argument("--crop-a", help="compare this rectangle of every A picture")
    parser.add_argument("--rows", action="store_true", help="list every picture row that differs: the number of differing pixels and their x range")
    args = parser.parse_args()
    if len(args.pictures) % 2:
        parser.error("pictures come in pairs")
    pairs = list(zip(args.pictures[0::2], args.pictures[1::2]))
    differing, rows = 0, []
    for left, right in pairs:
        a, b = Image.open(left).convert("RGBA"), Image.open(right).convert("RGBA")
        if args.crop_a:
            x, y, w, h = (int(n) for n in args.crop_a.split())
            a = a.crop((x, y, x + w, y + h))
        rows.append((a, b))
        if a.size != b.size:
            differing += 1
            print(f"{Path(left).name} {a.width}x{a.height} | {Path(right).name} {b.width}x{b.height}: sizes differ")
            continue
        delta = ImageChops.difference(a, b)
        bands = delta.split()   # the box of a difference in ANY channel (an RGBA picture's own getbbox looks at the alpha channel only)
        box = ImageChops.lighter(ImageChops.lighter(bands[0], bands[1]), ImageChops.lighter(bands[2], bands[3])).getbbox()
        if box is None:
            print(f"{Path(left).name} | {Path(right).name}: equal ({a.width}x{a.height})")
            continue
        differing += 1
        count = sum(1 for pixel in delta.getdata() if pixel != (0, 0, 0, 0))
        largest = max(high for _, high in delta.getextrema())
        print(f"{Path(left).name} | {Path(right).name}: {count} of {a.width * a.height} px differ, largest channel difference {largest}, box {box}")
        if args.rows:
            flat = list(delta.getdata())
            for y in range(a.height):
                columns = [x for x in range(a.width) if flat[y * a.width + x] != (0, 0, 0, 0)]
                if columns:
                    print(f"  row {y}: {len(columns)} px, x {columns[0]}..{columns[-1]}")
    if args.sheet:
        width = max(a.width + b.width for a, b in rows) + 24
        sheet = Image.new("RGBA", (width, sum(max(a.height, b.height) + 8 for a, b in rows)), "#0c0f18")
        top = 0
        for a, b in rows:
            sheet.alpha_composite(a, (8, top + 4))
            sheet.alpha_composite(b, (16 + a.width, top + 4))
            top += max(a.height, b.height) + 8
        Path(args.sheet).parent.mkdir(parents=True, exist_ok=True)
        sheet.save(args.sheet)
    print(f"skin-picture-diff: {len(pairs)} pairs, {differing} differ")
    return 1 if differing else 0


if __name__ == "__main__":
    sys.exit(main())
