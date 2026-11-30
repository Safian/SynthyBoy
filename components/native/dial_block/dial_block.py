# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""DIAL BLOCK: a compact fixed-size block (310 x 120) with a small title at its top left, one or two 56 px dials with their caption and value at their side
(both labels left aligned at one x) and, for a block with a choice, the name of the current choice as a text line that is itself the touch target of the choice's list.

Variants: "dial" (one dial + caption / value), "dial_choice" (one dial + caption / value + the choice text), "dial2_choice" (two dials + the choice text), "pair" (two dials under
one title, no choice). A block whose dial does not apply keeps its place and shows the dial in the disabled look (style.dim_artwork); it is never hidden. The choice text is drawn
by a Label and opened by a transparent Button that is the LAST child of the block: a Label above a control takes its touch on the device (docs/dsp-knowledge/skin-host-behaviour.md).
Geometry only from components/sizes.json (dial_block.*), colours from colors.json. The skin definitions (skin/defs_osc.json: oscNativeBlock_*) are hand written; this recipe
draws the catalogue pictures. Docs: docs/ui-components/dial_block.md.
"""
from pathlib import Path

from components.native.button.button import semibold
from components.native.level.level import render_dial_frame
from components.style import dim_artwork, native_font_em, rgb as _rgb, size as _style_size

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

VARIANTS = ("dial", "dial_choice", "dial2_choice", "pair")
STATES = ("enabled", "disabled")
EXAMPLE_KEYS = {"id", "file", "alt", "caption", "variant", "title", "dials", "choice", "state"}
DIAL_KEYS = {"caption", "value", "position"}


def geometry():
    """The places (block-relative) of the title, the dials, their texts and the choice text line."""
    g = {k: _style_size(f"dial_block.{k}") for k in ("width", "height", "title_row", "dial", "text_x", "text_width", "second_x", "choice_y", "choice_height")}
    return g


def _text_rows(variant):
    """Caption row y, value row y, knob y of the dials of a variant (the pair has no choice line: its dials stand lower)."""
    g = geometry()
    if variant in ("dial_choice", "dial2_choice"):
        return g["title_row"] + 6, g["title_row"] + 28, g["title_row"]
    return g["title_row"] + 16, g["title_row"] + 38, g["title_row"] + 10


def render_block(variant, title, dials, choice=None, *, state="enabled"):
    """One block on a transparent picture of dial_block.width x dial_block.height. dials: [{caption, value, position 0..1}]; choice: the text of the choice line."""
    if Image is None:
        raise RuntimeError("Pillow is required for DialBlock")
    if variant not in VARIANTS or state not in STATES:
        raise ValueError(f"variant in {VARIANTS}, state in {STATES}")
    want = 2 if variant in ("dial2_choice", "pair") else 1
    if len(dials) != want or (choice is not None) != (variant in ("dial_choice", "dial2_choice")):
        raise ValueError(f"{variant}: {want} dial(s){' and a choice' if variant.endswith('choice') else ' and no choice'}")
    g = geometry()
    image = Image.new("RGBA", (g["width"], g["height"]))
    pen = ImageDraw.Draw(image)
    title_font = semibold(round(native_font_em(_style_size("dial_block.font.title"))))
    text_font = semibold(round(native_font_em(_style_size("dial_block.font.text"))))
    if title_font is None or text_font is None:
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")
    pen.text((_style_size("gap.field"), g["title_row"] // 2), title.upper(), font=title_font, fill=_rgb("text.caption"), anchor="lm")
    caption_y, value_y, knob_y = _text_rows(variant)
    part_w = g["second_x"] if want == 2 else g["width"]
    for i, d in enumerate(dials):
        x0 = i * g["second_x"]
        part = Image.new("RGBA", (part_w, g["height"]))
        part.alpha_composite(render_dial_frame(g["dial"], d["position"]), (2, knob_y))
        ppen = ImageDraw.Draw(part)
        ppen.text((g["text_x"], caption_y + 10), d["caption"].upper(), font=text_font, fill=_rgb("text.value"), anchor="lm")
        ppen.text((g["text_x"], value_y + 11), d["value"], font=text_font, fill=_rgb("text.value"), anchor="lm")
        if state == "disabled":
            part = dim_artwork(part)
        image.alpha_composite(part, (x0, 0))
    if choice is not None:
        pen.text((g["text_x"], g["choice_y"] + g["choice_height"] // 2), choice, font=text_font, fill=_rgb("text.value"), anchor="lm")
    return image


def render_example(example):
    return render_block(example["variant"], example["title"], example["dials"], example["choice"], state=example["state"])


def dial_block_examples(entry):
    if not isinstance(entry, dict) or set(entry) != {"examples"} or not entry["examples"]:
        raise ValueError("dial_block entry needs a nonempty examples list")
    for e in entry["examples"]:
        if set(e) != EXAMPLE_KEYS or e["variant"] not in VARIANTS or e["state"] not in STATES or any(set(d) != DIAL_KEYS or not 0 <= d["position"] <= 1 for d in e["dials"]):
            raise ValueError(f"dial_block example needs exactly {sorted(EXAMPLE_KEYS)}, a known variant and state, dials {sorted(DIAL_KEYS)}")
    if len({e["id"] for e in entry["examples"]}) != len(entry["examples"]):
        raise ValueError("dial_block example ids must be unique")
    return entry["examples"]


def render_catalog():
    import json
    directory = Path(__file__).resolve().parent
    out = directory / "img"
    out.mkdir(parents=True, exist_ok=True)
    for e in dial_block_examples(json.loads((directory / "catalog.json").read_text(encoding="utf-8"))["dial_block"]):
        render_example(e).save(out / e["file"])


def catalog_sections(entry):
    g = geometry()
    return [{"heading": f"Változatok ({g['width']} x {g['height']} px, a tárcsák {g['dial']} px-esek)", "images": [
        {"presentation": "sample", "file": e["file"], "alt": e["alt"], "caption": e["caption"]} for e in dial_block_examples(entry)]}]


__all__ = [
    "VARIANTS",
    "STATES",
    "EXAMPLE_KEYS",
    "DIAL_KEYS",
    "geometry",
    "render_block",
    "render_example",
    "dial_block_examples",
    "render_catalog",
    "catalog_sections",
]


if __name__ == "__main__":
    render_catalog()
