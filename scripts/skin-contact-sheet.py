#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-contact-sheet.py OUT.png PATTERN... [--dir DIR] [--ground RRGGBB] [--max-height N] [--columns N]
One picture that shows every skin picture matching the glob PATTERNs (in DIR, default skin/) with its file name and size, on the page ground: for looking at faces side by side.
A picture taller than --max-height (default 240) shows only its top part (film strips). Prints one summary line; exit 1 when nothing matches."""
import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out")
    parser.add_argument("patterns", nargs="+")
    parser.add_argument("--dir", default=str(ROOT / "skin"))
    parser.add_argument("--ground", default="0c0f18")
    parser.add_argument("--max-height", type=int, default=240)
    parser.add_argument("--columns", type=int, default=3)
    args = parser.parse_args()
    files = sorted({path for pattern in args.patterns for path in Path(args.dir).glob(pattern)})
    if not files:
        print(f"skin-contact-sheet: nothing matches in {args.dir}", file=sys.stderr)
        return 1
    cells = []
    for path in files:
        image = Image.open(path).convert("RGBA")
        label = f"{path.name}  {image.width}x{image.height}"
        cells.append((label, image.crop((0, 0, image.width, min(image.height, args.max_height)))))
    column_width = max(max(image.width, 7 * len(label)) for label, image in cells) + 16
    rows = [cells[index:index + args.columns] for index in range(0, len(cells), args.columns)]
    heights = [max(image.height for _, image in row) + 28 for row in rows]
    sheet = Image.new("RGBA", (column_width * args.columns, sum(heights)), "#" + args.ground)
    pen = ImageDraw.Draw(sheet)
    top = 0
    for row, height in zip(rows, heights):
        for column, (label, image) in enumerate(row):
            pen.text((column * column_width + 8, top + 2), label, fill="#ffffff")
            sheet.alpha_composite(image, (column * column_width + 8, top + 18))
        top += height
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    sheet.save(args.out)
    print(f"skin-contact-sheet: {len(cells)} pictures -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
