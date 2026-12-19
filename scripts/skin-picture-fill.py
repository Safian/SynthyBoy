#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-picture-fill.py PICTURE "X Y W H" --from "X Y"
Paints the rectangle X Y W H of a hand-kept skin picture (skin/PICTURE) with the colour of the pixel --from names: takes a drawn-in text or mark
off a picture whose ground is flat there. Safe to run twice. One summary line; exit 1 with the reason on a bad argument."""
import argparse
import sys
from pathlib import Path

from PIL import Image


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("picture"); ap.add_argument("rect"); ap.add_argument("--from", dest="source", required=True)
    args = ap.parse_args()
    path = Path(__file__).resolve().parent.parent / "skin" / args.picture
    try:
        x, y, w, h = (int(v) for v in args.rect.split())
        sx, sy = (int(v) for v in args.source.split())
    except ValueError:
        sys.exit('skin-picture-fill: the rectangle is "X Y W H", --from is "X Y"')
    image = Image.open(path).convert("RGBA")
    if not (0 <= sx < image.width and 0 <= sy < image.height and 0 <= x and 0 <= y and x + w <= image.width and y + h <= image.height):
        sys.exit(f"skin-picture-fill: outside the {image.width} x {image.height} picture")
    colour = image.getpixel((sx, sy))
    image.paste(colour, (x, y, x + w, y + h))
    image.save(path)
    print(f"skin-picture-fill: {args.picture} {w} x {h} at {x},{y} painted {colour}")


if __name__ == "__main__":
    main()
