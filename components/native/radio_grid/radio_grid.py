# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""RADIO GRID: a group of text buttons in rows x columns, exactly one selected, with an optional group title.

Every cell is the Button recipe (`button.action_art(text=..., look=...)`): unselected = the shaded gradient face
(`control.gradient`, `button.gradient.*`), selected = look "active" (accent fill `accent.cyan` to `radio.active.bottom`,
keyline `radio.active.border`, text `radio.active.text`). Buttons are 32 / 40 / 48 px high and all equally wide; the grid
fills `width`, with `radio_grid.gap` (= `header.gap`, 8 px) between cells. The title is the Label block-title style
(`panel.title` font, `text.caption`), left aligned above the grid. Disabled: `style.dim_artwork`. A grid of 1 x N is a
horizontal row, N x 1 a vertical list. The native MPC definition builders (`create_segmented_radio_button_group`, `titled_radio_grid`, `segmented_radio_entry`)
bind the same cell art (`render_grid_cell_art`) to hit slots. Docs: docs/ui-components/radio_grid.md.
"""
import hashlib
import json
from pathlib import Path

from components.native.button.button import action_art, button, entry
from components.native.label.label import render_label
from components.native.selector.selector import passive_layer, save_png_filter0
from components.style import argb, color as _style_color, dim_artwork, focus_ring_data, size as _style_size

try:
    from PIL import Image
except ImportError:
    Image = None

STATES = ("enabled", "disabled")
HEIGHTS = (32, 40, 48)
SAMPLE_KEYS = {"id", "file", "alt", "caption", "rows", "cols", "items", "selected", "height", "width", "title", "state"}
TITLE_FONT = "panel.title:font"


def _height(token):
    value = token if isinstance(token, int) else _style_size(token)
    if value not in HEIGHTS:
        raise ValueError(f"button height must be one of {HEIGHTS}: {token!r}")
    return value


def _validate_width(width, cols):
    gap = _style_size("radio_grid")["gap"]
    room = width - (cols - 1) * gap
    if room <= 0 or room % cols:
        raise ValueError(f"width {width} does not divide into {cols} equal buttons with {gap} px gaps")
    return room // cols


def layout(sample):
    """Geometry in final pixels: picture size, equal button width, cell origins (row-major), title height."""
    gap, height = _style_size("radio_grid")["gap"], _height(sample["height"])
    rows, cols, width = sample["rows"], sample["cols"], sample["width"]
    cell = _validate_width(width, cols)
    title_h = 0 if not sample["title"] else render_label(sample["title"], TITLE_FONT, "text.caption").height + _style_size("radio_grid")["title_gap"]
    origins = [((i % cols) * (cell + gap), title_h + (i // cols) * (height + gap)) for i in range(rows * cols)]
    return {"size": (width, title_h + rows * height + (rows - 1) * gap), "button": (cell, height), "origins": origins, "title_h": title_h}


def render_sample(sample):
    if Image is None:
        raise RuntimeError("Pillow is required for RadioGrid")
    geo = layout(sample)
    image = Image.new("RGBA", geo["size"])
    if sample["title"]:
        image.alpha_composite(render_label(sample["title"], TITLE_FONT, "text.caption"), (0, 0))
    button_width, height = geo["button"]
    for index, (text, origin) in enumerate(zip(sample["items"], geo["origins"])):
        if index == sample["selected"]:
            face = action_art(text=text, width=button_width, height=height, look="active", colour=_style_color("radio.active.text"))
        else:
            face = action_art(text=text, width=button_width, height=height, look="shaded")
        image.alpha_composite(face, origin)
    return dim_artwork(image) if sample["state"] == "disabled" else image


def sample_size(sample):
    return layout(sample)["size"]


def grid_samples(entry):
    """The samples of a catalogue "radio_grid" entry, validated; a new example is one more entry."""
    if not isinstance(entry, dict) or set(entry) != {"samples"} or not entry["samples"]:
        raise ValueError("radio_grid entry needs a nonempty samples list")
    for item in entry["samples"]:
        if (set(item) != SAMPLE_KEYS or item["state"] not in STATES or type(item["rows"]) is not int or type(item["cols"]) is not int
                or item["rows"] < 1 or item["cols"] < 1 or not isinstance(item["items"], list)
                or len(item["items"]) != item["rows"] * item["cols"] or not 2 <= len(item["items"]) <= 8
                or type(item["selected"]) is not int or not 0 <= item["selected"] < len(item["items"])
                or type(item["width"]) is not int or not (item["title"] is None or isinstance(item["title"], str))):
            raise ValueError(f"radio grid sample needs exactly {sorted(SAMPLE_KEYS)}, state in {STATES}, 2 to 8 items filling rows x cols "
                             "and a selected index among them")
        _height(item["height"])
        _validate_width(item["width"], item["cols"])
    if len({i["id"] for i in entry["samples"]}) != len(entry["samples"]):
        raise ValueError("radio grid sample ids must be unique")
    return entry["samples"]


def catalog_sections(entry):
    samples = grid_samples(entry)
    sections = [{"heading": "Grid", "images": [
        {"presentation": "sample", "file": i["file"], "alt": i["alt"], "caption": i["caption"]} for i in samples if i["state"] == "enabled"]}]
    disabled = [{"presentation": "sample", "file": i["file"], "alt": i["alt"], "caption": i["caption"]} for i in samples if i["state"] == "disabled"]
    if disabled:
        sections.append({"heading": "Disabled", "images": disabled})
    sections.append({"heading": "Space needed", "table": {"head": ["Example", "Size (px)"], "rows": [
        [i["caption"], "{} × {}".format(*sample_size(i))] for i in samples]}})
    return sections


def render_grid_cell_art(label, active, width, height, *, ends=(True, True), vertical=False):
    """One cell of a RadioGrid-style row or column laid over a tiled hit slot: the Button recipe (action_art: shaded face,
    or look "active" for the selected cell), the largest button size that fits the slot, centred across the group, with the
    RadioGrid gap (`radio_grid.gap`) kept between neighbouring cells. `ends` marks the first / last cell of the group."""
    gap = _style_size("radio_grid")["gap"]
    along = height if vertical else width
    left = 0 if ends[0] else gap // 2
    right = 0 if ends[1] else gap - gap // 2
    extent = along - left - right
    across = width if vertical else height
    limit = extent if vertical else across
    sizes = (_style_size("height.small"), _style_size("height.intermediate"), _style_size("height.medium"))
    if limit < sizes[0]:
        raise ValueError(f"Radio cell slot ({limit} px) is smaller than minimum button height ({sizes[0]} px)")
    box = max(size for size in sizes if size <= limit)
    kind = {"look": "active", "colour": _style_color("radio.active.text")} if active else {}
    if vertical:
        face = action_art(text=label, width=width, height=box, **kind)
        top = left + (extent - box) // 2
        slot = Image.new("RGBA", (width, height))
        slot.alpha_composite(face, (0, top))
        return slot
    face = action_art(text=label, width=extent, height=box, **kind)
    slot = Image.new("RGBA", (width, height))
    slot.alpha_composite(face, (left, (height - box) // 2))
    return slot


def _clean_name(name):
    return "".join(c if c.isalnum() else "_" for c in name.lower()).strip("_")


def segmented_radio_entry(name, label, rect, index, count, handle, skins_dir, *, gates=(), focus="Yes", grid="row"):
    """Bind one choice using the RadioGrid / Button recipe."""
    width, height = rect[2:]
    digest = hashlib.sha256(label.encode("utf-8")).hexdigest()[:16]
    mode = grid or "row"
    stem = f"choice_grid_{mode}_{_clean_name(label)}_{digest}_{width}x{height}_{int(index == 0)}{int(index == count - 1)}"
    skins = Path(skins_dir)
    skins.mkdir(parents=True, exist_ok=True)
    on, off = stem + "_on.png", stem + "_off.png"
    for selected, file in ((True, on), (False, off)):
        face = render_grid_cell_art(label, selected, width, height, ends=(index == 0, index == count - 1), vertical=(mode == "column"))
        save_png_filter0(face, skins / file)
    remaps = (("Data", handle),) if handle is not None else ()
    item = button(name, rect, on, off, index=index, count=count, remaps=remaps, gates=gates)
    item["bounds"]["acceptsHWFocus"] = focus
    return item


def titled_radio_grid(skins_dir, labels, rects, *, size, caption_rect, caption_height):
    """A focusable group of native radio choices with a parameter-bound title."""
    from components.native.name_value.name_value import _label_component

    if len(labels) != len(rects) or len(labels) < 2:
        raise ValueError("A radio grid needs one cell for each of at least two choices")
    focus = entry("focus", "Focus", focus_ring_data(), (0, 0, *size), focus="No")
    focus["bounds"]["whenVisible"] = "WhenFocussed"
    caption = _label_component("name", "Name", "Caption", caption_rect, caption_height,
                               argb("text.caption"), "horizontallyCentred verticallyCentred")
    return passive_layer([focus, caption, *[
        segmented_radio_entry(f"row {index}", label, rect, index, len(labels), None, skins_dir)
        for index, (label, rect) in enumerate(zip(labels, rects))
    ]])


def create_segmented_radio_button_group(name, rect, labels, handle, skins_dir, *, gates=(), focus="Yes", vertical=False, grid=False):
    """Tile the available width or height, including the last remainder pixel."""
    count = len(labels)
    if count < 2:
        raise ValueError("Choice group must have at least 2 choices")
    x, y, width, height = rect
    extent = height if vertical else width
    items = []
    for i, label in enumerate(labels):
        start, end = extent * i // count, extent * (i + 1) // count
        cell = (x, y + start, width, end - start) if vertical else (x + start, y, end - start, height)
        items.append(segmented_radio_entry(f"{name} {label}", label, cell, i, count,
                                           handle, skins_dir, gates=gates, focus=focus,
                                           grid=("column" if vertical else "row") if grid else None))
    return items


def render_catalog(output_dir=None):
    directory = Path(__file__).resolve().parent
    out = Path(output_dir) if output_dir is not None else directory / "img"
    for stale in out.glob("*.png"):
        stale.unlink()
    out.mkdir(parents=True, exist_ok=True)
    entry = json.loads((directory / "catalog.json").read_text(encoding="utf-8"))["radio_grid"]
    written = []
    for sample in grid_samples(entry):
        target = out / sample["file"]
        render_sample(sample).save(target)
        written.append(target)
    return tuple(written)


__all__ = [
    "STATES",
    "HEIGHTS",
    "SAMPLE_KEYS",
    "TITLE_FONT",
    "layout",
    "render_sample",
    "sample_size",
    "grid_samples",
    "catalog_sections",
    "render_grid_cell_art",
    "segmented_radio_entry",
    "titled_radio_grid",
    "create_segmented_radio_button_group",
    "render_catalog",
]


if __name__ == "__main__":
    render_catalog()
