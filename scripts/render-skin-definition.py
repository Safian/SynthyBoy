#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/render-skin-definition.py OUT.png DEFINITION... [--hide REGEX] [--off PARAMETER,...] [--set PARAMETER=STEP,...] [--size 1280x628]
A flat picture of skin definitions as the host lays them out: images, fixed texts and captions, a ring for every film strip, one definition below the other.
Gates are not evaluated unless --set names their parameter: everything is drawn in file order; --hide leaves out the parts whose name matches (e.g. ' off$' for the dimmed twins),
--set the parts whose gate on that parameter does not hold at this step (342=3), --off the parts whose gate reads one of the given host parameter numbers (the variants of a control that are not chosen). For looking at a layout before a device build. "tab:NAME" is the page of that tab."""
import argparse
import json
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from components.native.button.button import bold  # noqa: E402


def definitions():
    found = {}
    for path in sorted((ROOT / "skin").glob("defs_*.json")):
        for item in json.loads(path.read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]:
            found[item["key"]] = item["value"]
    for tab in json.loads((ROOT / "skin" / "TUI.json").read_text(encoding="utf-8"))["pageData"]["tabs"]:
        found["tab:" + tab["tabName"]] = tab["componentDefinition"]
    return found


def caption(names, look):
    """The fixed name of a caption, a dot for a live value."""
    text = names.get(look.get("handleName"), "")
    return "·" if look.get("type") == "Value" else "" if re.search(r"Parameter \d+$", text) else text


def closed(gate, steps, names):
    """The gate (`IndexedEnabling/step/count/Parameter N`, `RangedEnabling/first/last/count/Parameter N`) reads a parameter of `steps` and does not hold."""
    m = re.fullmatch(r"(Indexed|Ranged)Enabling/([\d/]+)/Parameter (\d+)", names.get(gate, gate))
    if not m or m[3] not in steps:
        return False
    numbers = [int(n) for n in m[2].split("/")]
    return not numbers[0] <= steps[m[3]] <= numbers[0 if m[1] == "Indexed" else 1]


def paint(image, defs, key, origin, size, names, hide, off, steps):
    pen = ImageDraw.Draw(image)
    colour = defs[key]["backgroundData"]["unfocussed"].get("colour", "0")
    if len(colour) == 8 and colour[:2] == "ff":
        pen.rectangle((*origin, origin[0] + size[0] - 1, origin[1] + size[1] - 1), fill=f"#{colour[2:]}")
    for part in defs[key]["componentsData"]:
        data, bounds = part["componentData"], part["bounds"]["bounds"]
        gates = {str(gate).rsplit("Parameter ", 1)[-1] for gate in part["bounds"].get("additionalInvalidatingHandles") or []}
        if gates & off or hide and hide.search(data["name"]) or any(closed(gate, steps, names) for gate in part["bounds"].get("additionalInvalidatingHandles") or []):
            continue
        scale = size if part["bounds"].get("boundsType") == "Proportional" else (1, 1)
        x, y, w, h = (round(float(n) * scale[i % 2]) for i, n in enumerate(bounds.split()))
        x, y = x + origin[0], y + origin[1]
        kind, look = data["type"], data["data"]
        if kind in defs:
            handed = {row["key"]: row["value"] for row in part["handle remapping"]["map"]}
            texts = {name: m[1] if (m := re.match(r"WithName\[(.*?)\]", value)) else names.get(value, value) for name, value in handed.items()}   # an alias stands for the text or the gate of the level above
            paint(image, defs, kind, (x, y), (w, h), {**names, **texts}, hide, off, steps)
        elif kind == "Label":
            style = look.get("textStyle", {})
            text = look.get("text") if look.get("type") == "Text" else caption(names, look)
            height = style.get("font", {}).get("height", 16)
            just = json.dumps(style)
            anchor, at = ("lm", x) if "left" in just else ("rm", x + w) if "right " in just else ("mm", x + w / 2)
            pen.text((at, y + h / 2), text or "", fill=(220, 220, 220, 255), font=bold(round(float(height) * 0.66)), anchor=anchor)
        elif look.get("imageType") == "FilmStrip":
            m = min(6, w // 4, h // 4)
            pen.ellipse((x + m, y + m, x + w - m, y + h - m), outline=(90, 160, 200, 255), width=3)
        elif look.get("image") or look.get("offImage"):
            picture = ROOT / "skin" / (look.get("image") or look["offImage"])
            if picture.is_file():
                with Image.open(picture) as face:
                    image.alpha_composite(face.convert("RGBA").resize((w, h)), (x, y))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out")
    parser.add_argument("definition", nargs="+")
    parser.add_argument("--hide", type=re.compile)
    parser.add_argument("--off", type=lambda text: set(text.split(",")), default=set())
    parser.add_argument("--set", type=lambda text: {name: int(step) for name, step in (row.split("=") for row in text.split(","))}, default={})
    parser.add_argument("--size", default="1280x628")
    args = parser.parse_args()
    width, height = map(int, args.size.split("x"))
    defs = definitions()
    missing = [key for key in args.definition if key not in defs]
    if missing:
        parser.error(f"no such definition: {', '.join(missing)}")
    sheet = Image.new("RGBA", (width, (height + 12) * len(args.definition) - 12), (70, 70, 70, 255))
    for index, key in enumerate(args.definition):
        page = Image.new("RGBA", (width, height), (14, 18, 24, 255))
        paint(page, defs, key, (0, 0), (width, height), {}, args.hide, args.off, args.set)
        sheet.paste(page, (0, index * (height + 12)))
    sheet.convert("RGB").save(args.out)
    print(f"{args.out}: {len(args.definition)} definitions")


if __name__ == "__main__":
    main()
