# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Radio button group entries rendered with the Button / RadioGrid recipe."""

import hashlib
from pathlib import Path

from components.native.button.button import action_art, button
from components.style import color as _style_color, size as _style_size
from PIL import Image

VARIANT_SEGMENTED = "segmented"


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
        face.save(skins / file)
    remaps = (("Data", handle),) if handle is not None else ()
    item = button(name, rect, on, off, index=index, count=count, remaps=remaps, gates=gates)
    item["bounds"]["acceptsHWFocus"] = focus
    return item


def titled_radio_grid(skins_dir, labels, rects, *, size, caption_rect, caption_height):
    """A focusable group of native radio choices with a parameter-bound title."""
    from components.native.button.button import entry
    from components.native.name_value.name_value import _label_component
    from components.native.selector.selector import passive_layer
    from components.style import argb, focus_ring_data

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


def build_radio_button_entries(name, rect, labels, variant, handle, skins_dir, *, gates=(), focus="Yes"):
    if variant != VARIANT_SEGMENTED:
        raise ValueError(f"Unknown choice group variant: {variant!r}")
    return create_segmented_radio_button_group(name, rect, labels, handle, skins_dir, gates=gates, focus=focus)


__all__ = [
    "VARIANT_SEGMENTED",
    "render_grid_cell_art",
    "segmented_radio_entry",
    "titled_radio_grid",
    "create_segmented_radio_button_group",
    "build_radio_button_entries",
]
