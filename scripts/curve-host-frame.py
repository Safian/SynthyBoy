#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/curve-host-frame.py OUT.png WIDTH HEIGHT [--radius N] [--border N]
Writes the host curve frame picture (the ground and the keyline of a curve window, transparent corners) in the colours of the tokens `surface.canvas` (fill) and `panel.border` (line).
The edges are anti-aliased (drawn at 4x and reduced). Safe to run twice."""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from components.style import color  # noqa: E402


def frame(width, height, radius, border):
    scale = 4
    big = Image.new("RGBA", (width * scale, height * scale), (0, 0, 0, 0))
    ink = ImageDraw.Draw(big)
    ink.rounded_rectangle((0, 0, width * scale - 1, height * scale - 1), radius=radius * scale, fill=color("panel.border"))
    ink.rounded_rectangle((border * scale, border * scale, (width - border) * scale - 1, (height - border) * scale - 1), radius=max(0, radius - border) * scale, fill=color("surface.canvas"))
    return big.resize((width, height), Image.LANCZOS)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out")
    parser.add_argument("width", type=int)
    parser.add_argument("height", type=int)
    parser.add_argument("--radius", type=int, default=8)
    parser.add_argument("--border", type=int, default=2)
    args = parser.parse_args()
    frame(args.width, args.height, args.radius, args.border).save(args.out)
    print(f"curve-host-frame: wrote {args.out} ({args.width}x{args.height})")


if __name__ == "__main__":
    main()
