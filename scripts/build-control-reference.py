#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Render the user manual's control plates and cross-references from one index."""

import argparse
import io
import json
import re
from collections import defaultdict
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from play_screen_preparator import prepare as prepare_play
from screen_images import CATALOG, DIRECTORY, MPC_SCREEN_SIZE, ROOT, draw_corner_numbers, screen_path

MANUAL = ROOT / "docs/usermanual"
REFERENCE = MANUAL / "controls"
SOURCE = REFERENCE / "controls.json"
FONT = ROOT / "shell-mpc/overlay/fonts/TitilliumWeb-Bold.ttf"
SCREEN_PREPARATORS = {"play": prepare_play}


def heading_anchor(title):
    return re.sub(r"[^a-z0-9 _-]", "", title.lower()).replace(" ", "-")


def read_data(catalog_rows=None, photo_overrides=()):
    data = json.loads(SOURCE.read_text(encoding="utf-8"))
    rows = catalog_rows if catalog_rows is not None else json.loads(CATALOG.read_text(encoding="utf-8"))["screens"]
    catalog = {row["name"]: row.get("status", "") for row in rows}
    pending = {row["name"] for row in rows if row.get("pending") is True}
    if any(row.get("pending") is True and "capture" in row for row in rows):
        raise ValueError("A pending screen must not carry a capture receipt")
    screens = data["screens"]
    names = set()
    mentioned_images = set()
    for screen in screens:
        key = screen["id"]
        if not re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", key) or key in names:
            raise ValueError(f"Invalid or duplicate screen identifier: {key}")
        names.add(key)
        chapter_file = MANUAL / "en" / f'{screen["chapter"]}.md'
        chapter = chapter_file.read_text(encoding="utf-8")
        section = screen.get("section")
        if section:
            anchors = {
                heading_anchor(title)
                for title in re.findall(r"^#+ (.+)$", chapter, re.MULTILINE)
            }
            if section not in anchors:
                raise ValueError(f"{key}: no chapter section {section!r}")
        if f"../controls/{key}.md" not in chapter:
            raise ValueError(f"{key}: missing backlink from {chapter_file.name}")
        image = screen["image"]
        if image and (image not in catalog or image not in pending and image not in photo_overrides and not screen_path(image).is_file()):
            raise ValueError(f"{key}: missing canonical photo {image!r}")
        screen["photo_pending"] = image in pending and image not in photo_overrides
        if image:
            mentioned_images.add(image)
        authored = screen.get("authored", False)
        if authored:
            article = (REFERENCE / f"{key}.md").read_text(encoding="utf-8")
            headings = re.findall(r"^### ((\d+)\. .+)$", article, re.MULTILINE)
            if [int(number) for _, number in headings] != list(range(1, len(screen["controls"]) + 1)):
                raise ValueError(f"{key}: authored headings must match the numbered controls")
            screen["control_anchors"] = [heading_anchor(title) for title, _ in headings]
            # An authored page can use its own layout illustration instead of a numbered hardware photo.
            screen["numbered_photo"] = f"](images/{key}.jpg)" in article
            for plate in screen.get("plates", ()):
                filename = plate["file"]
                if not re.fullmatch(rf"{key}-[a-z0-9-]+\.jpg", filename) or f"](images/{filename})" not in article:
                    raise ValueError(f"{key}: invalid or unlinked panel image {filename!r}")
        if screen.get("plates") and (not image or not authored or key not in SCREEN_PREPARATORS):
            raise ValueError(f"{key}: panels need an authored screen, a photo and a preparator")
        if not screen["controls"]:
            raise ValueError(f"{key}: empty list")
        points = set()
        for func, label, meaning, x, y in screen["controls"]:
            if not re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", func) or not label or (not authored and not meaning):
                raise ValueError(f"{key}: invalid control {label!r}")
            if x is None and y is None:
                continue
            if not image or not (isinstance(x, int) and isinstance(y, int) and 0 <= x < MPC_SCREEN_SIZE[0] and 0 <= y < MPC_SCREEN_SIZE[1]):
                raise ValueError(f"{key}: invalid photo coordinates for {label!r}")
            if (x, y) in points:
                raise ValueError(f"{key}: duplicate marker at {x},{y}")
            points.add((x, y))
        if image and not points:
            raise ValueError(f"{key}: source photo without control markers")
    if unused := sorted(catalog.keys() - mentioned_images):
        raise ValueError("Catalog photos without a control reference: " + ", ".join(unused))
    return screens, catalog, data.get("function_names", {})


def photo_plate(screen, font, replacement=None):
    source = io.BytesIO(replacement) if replacement is not None else DIRECTORY / f'{screen["image"]}.jpg'
    with Image.open(source) as photo:
        plate = photo.convert("RGB")
    scale_x = plate.width / MPC_SCREEN_SIZE[0]
    scale_y = plate.height / MPC_SCREEN_SIZE[1]
    markers = [(number, round(x * scale_x), round(y * scale_y))
               for number, (_, _, _, x, y) in enumerate(screen["controls"], 1) if x is not None]
    if screen.get("corner_numbers"):
        draw_corner_numbers(plate, markers, font)
    else:
        radius = max(9, round(12 * min(scale_x, scale_y)))
        draw_callouts(screen["id"], plate, markers, font, radius)
    with io.BytesIO() as output:
        plate.save(output, format="JPEG", quality=88, optimize=True)
        return output.getvalue()


def draw_callouts(screen_id, plate, markers, font, radius):
    draw = ImageDraw.Draw(plate)
    centers = []
    points = [(x, y) for _, x, y in markers]
    for x, y in points:
        # the number alone, no leader line: up and left of the control's point first (towards its top left corner), then the other places around it
        offsets = [(-2, -2), (0, -2), (2, -2), (-2, 0), (-2, 2), (2, 0), (0, 2), (2, 2), (0, 0)]
        for ring in range(2, 7):
            offsets.extend((u * ring, v * ring) for u, v in ((0, -1), (1, 0), (-1, 0), (0, 1)))
        for dx, dy in offsets:
            cx = min(max(x + dx * radius, radius + 1), plate.width - radius - 2)
            cy = min(max(y + dy * radius, radius + 1), plate.height - radius - 2)
            overlap = any(
                (cx - seen_x) ** 2 + (cy - seen_y) ** 2 < (2 * radius + 2) ** 2
                for seen_x, seen_y in centers
            )
            other_control = any(
                (cx - px) ** 2 + (cy - py) ** 2 < radius ** 2
                for px, py in points if (px, py) != (x, y)
            )
            if not overlap and not other_control:
                centers.append((cx, cy))
                break
        else:
            raise ValueError(f'{screen_id}: no room for marker at {(x, y)}')

    for (number, _, _), (cx, cy) in zip(markers, centers):
        draw.ellipse(
            (cx - radius, cy - radius, cx + radius, cy + radius),
            fill="#ffc437", outline="#181300", width=2,
        )
        draw.text((cx, cy), str(number), font=font, anchor="mm", fill="#181300")

def markdown(lines):
    return ("\n".join(lines).rstrip() + "\n").encode("utf-8")


def chapter_link(screen):
    chapter = f'../en/{screen["chapter"]}.md'
    if section := screen.get("section"):
        chapter += "#" + section
    return chapter


def photo_caption(status):
    parts = status.split(" · ")
    return " · ".join(part for part in parts if not re.fullmatch(
        r"(?:(?:ARMv7|AArch64)(?: [0-9a-f]{7,40})?|[0-9a-f]{7,40}|\d{4}-\d{2}-\d{2})", part))


def render(screens, catalog, function_names, photo_overrides=None):
    regenerate_all = photo_overrides is None
    photo_overrides = photo_overrides or {}
    files = {}
    occurrences = defaultdict(list)
    definitions = {}
    overview = [
        "# Screen controls", "",
        "Match a picture's numbers to its control list. Pages without a picture use the editor layout. "
        "FX subpages share the [rack and effect header controls](fx-rack.md).",
        "", "[Find a control by function](functions.md) · [User manual](../README.md)", "",
        "| Screen | Picture |", "| --- | --- |",
    ]
    font = ImageFont.truetype(str(FONT), 18)
    for screen in screens:
        key, title, image = (screen[field] for field in ("id", "title", "image"))
        page = [
            f"# {title} controls", "",
            f'[Manual chapter]({chapter_link(screen)}) · [All screens](README.md) · [Function index](functions.md)', "",
        ]
        if screen.get("plates"):
            if regenerate_all or image in photo_overrides:
                photo = screen_path(image).read_bytes() if regenerate_all else photo_overrides[image]
                for filename, content in SCREEN_PREPARATORS[key](screen, photo, font).items():
                    files[REFERENCE / "images" / filename] = content
        elif screen.get("photo_pending"):
            page.extend(["Hardware photograph pending. The controls below describe the current screen; the numbered image is added after a verified capture.", ""])
        elif image and screen.get("numbered_photo", True):
            page.extend([f"![Numbered {title} controls](images/{key}.jpg)", "", photo_caption(catalog[image]), ""])
            files[REFERENCE / "images" / f"{key}.jpg"] = photo_plate(screen, font, photo_overrides.get(image))
        if note := screen.get("note"):
            page.extend([note, ""])
        for number, (func, label, meaning, x, _) in enumerate(screen["controls"], 1):
            anchors = screen.get("control_anchors")
            anchor = anchors[number - 1] if anchors else f"control-{number}"
            target = f"{key}.md#{anchor}"
            occurrences[func].append(f"[{title} {number}]({target})")
            definition = (func, label, meaning)
            if screen.get("authored"):
                if meaning:
                    definitions.setdefault(definition, target)
                continue
            description = meaning
            if definition in definitions:
                description = f"[Description]({definitions[definition]})"
            else:
                definitions[definition] = target
            visibility = " Outside reference photo." if image and x is None and not screen.get("photo_pending") else ""
            page.extend([f"### Control {number}", "", f"**{label}**. {description}{visibility}", ""])
        picture = ("Hardware photo pending" if screen.get("photo_pending") else "Numbered panels" if screen.get("plates") else
                   "Numbered image" if image and screen.get("numbered_photo", True) else "Layout reference")
        overview.append(f"| [{title}]({key}.md) | {picture} |")
        if not screen.get("authored"):
            files[REFERENCE / f"{key}.md"] = markdown(page)
    overview.extend(["", "## Updating the reference", "",
                     "Edit `controls.json` and keep the original screenshots in the screen collection. The script updates the generated plates, screen lists and function links. Update the Play crop bounds and marker positions in the control data when the layout changes. The Play preparator uses the canonical Play photo for all three panels. It requires Python and Pillow.",
                     "", "`python3 scripts/build-control-reference.py`", "",
                     "[Control data](controls.json) · [Original screenshots](../../screens/) · [Capture evidence](../../../scripts/screen-catalog.json)"])
    files[REFERENCE / "README.md"] = markdown(overview)
    name = lambda key: function_names.get(key, key.replace("-", " ").capitalize())
    index = [
        "# Control functions", "",
        "Each link gives the screen and control number. Open it for the control's description.",
        "", "[All screens](README.md) · [User manual](../README.md)", "",
        "| Function | Screen and control number |", "| --- | --- |",
    ]
    for key in sorted(occurrences, key=lambda key: name(key).casefold()):
        index.append(f"| {name(key)} | {', '.join(occurrences[key])} |")
    files[REFERENCE / "functions.md"] = markdown(index)
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="compare generated files with the checked-in reference")
    args = parser.parse_args()
    screens, catalog, function_names = read_data()
    outputs = render(screens, catalog, function_names)
    stale = []
    for path, content in outputs.items():
        if path.is_file() and path.read_bytes() == content:
            continue
        if args.check:
            stale.append(path.relative_to(ROOT))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
    if stale:
        parser.exit(1, "Stale control reference files:\n" + "\n".join(map(str, stale)) + "\n")
    print(f'{len(screens)} screens, {sum(len(s["controls"]) for s in screens)} controls, {len(outputs)} reference files')


if __name__ == "__main__":
    main()
