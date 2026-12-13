#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-picture-ink.py PICTURE... [--dir DIR]
One line per picture (a glob in DIR, default skin/): its size, the box of the pixels that are not transparent (x y w h) and the most frequent fully opaque colour (rrggbb).
For reading the text place, the text height and the ink colour of a face picture without opening it. Exit 1 when nothing matches."""
import argparse
import sys
from collections import Counter
from pathlib import Path

from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pictures", nargs="+")
    parser.add_argument("--dir", default="skin")
    args = parser.parse_args()
    paths = sorted({path for pattern in args.pictures for path in Path(args.dir).glob(pattern)})
    for path in paths:
        image = Image.open(path).convert("RGBA")
        box = image.getchannel("A").getbbox()
        opaque = Counter(pixel[:3] for pixel in image.getdata() if pixel[3] == 255)
        ink = "%02x%02x%02x" % opaque.most_common(1)[0][0] if opaque else "none"
        place = "empty" if box is None else f"{box[0]} {box[1]} {box[2] - box[0]} {box[3] - box[1]}"
        print(f"{path.name}  {image.width}x{image.height}  ink box {place}  colour {ink}")
    return 0 if paths else 1


if __name__ == "__main__":
    sys.exit(main())
