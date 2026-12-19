#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/resize-frame-picture.py PNG WIDTH HEIGHT [--edge N]

Resizes a frame picture (a rounded border around a flat ground, e.g. skin/curve_host_note.png) to WIDTH x HEIGHT without scaling the border: the N-pixel
edges (default 24) are copied and the flat middle rows / columns are repeated. One summary line; exit 1 on a picture smaller than twice the edge."""
import argparse
import sys

from PIL import Image


def stretch(image, width, height, edge):
    w, h = image.size
    if w < 2 * edge + 1 or h < 2 * edge + 1:
        raise SystemExit(f"{w}x{h} is too small for an edge of {edge}")
    out = Image.new(image.mode, (width, height))
    xs = [(0, edge, 0, edge), (edge, w - edge, edge, width - edge), (w - edge, w, width - edge, width)]
    ys = [(0, edge, 0, edge), (edge, h - edge, edge, height - edge), (h - edge, h, height - edge, height)]
    for sx0, sx1, dx0, dx1 in xs:
        for sy0, sy1, dy0, dy1 in ys:
            piece = image.crop((sx0, sy0, sx1, sy1))
            out.paste(piece.resize((dx1 - dx0, dy1 - dy0), Image.NEAREST), (dx0, dy0))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("png")
    parser.add_argument("width", type=int)
    parser.add_argument("height", type=int)
    parser.add_argument("--edge", type=int, default=24)
    args = parser.parse_args()
    image = Image.open(args.png)
    if image.size == (args.width, args.height):
        print(f"{args.png}: already {args.width}x{args.height}")
        return 0
    stretch(image, args.width, args.height, args.edge).save(args.png)
    print(f"{args.png}: {image.size[0]}x{image.size[1]} -> {args.width}x{args.height}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
