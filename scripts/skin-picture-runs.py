#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-picture-runs.py PICTURE (--row Y | --col X)... [--min N]
Prints the colour runs of a picture along rows and columns: one line per probe, each run as `start-end:rrggbbaa` (inclusive pixel indexes). Runs shorter than --min
pixels (default 1) are merged into a `~` gap, so the edges of the flat areas (panels, boxes, lines) can be read off. Read only; exit 1 when a probe is outside the picture."""
import argparse
import sys

from PIL import Image


def runs(pixels, minimum):
    out, start = [], 0
    for index in range(1, len(pixels) + 1):
        if index == len(pixels) or pixels[index] != pixels[start]:
            if index - start >= minimum:
                out.append(f"{start}-{index - 1}:{'%02x%02x%02x%02x' % pixels[start]}")
            elif not out or out[-1] != "~":
                out.append("~")
            start = index
    return " ".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("picture")
    parser.add_argument("--row", type=int, action="append", default=[])
    parser.add_argument("--col", type=int, action="append", default=[])
    parser.add_argument("--min", type=int, default=1)
    args = parser.parse_args()
    with Image.open(args.picture) as source:
        image = source.convert("RGBA")
    width, height = image.size
    for y in args.row:
        if not 0 <= y < height:
            print(f"skin-picture-runs: row {y} is outside {width}x{height}", file=sys.stderr)
            return 1
        print(f"row {y}: " + runs([image.getpixel((x, y)) for x in range(width)], args.min))
    for x in args.col:
        if not 0 <= x < width:
            print(f"skin-picture-runs: column {x} is outside {width}x{height}", file=sys.stderr)
            return 1
        print(f"col {x}: " + runs([image.getpixel((x, y)) for y in range(height)], args.min))
    return 0


if __name__ == "__main__":
    sys.exit(main())
