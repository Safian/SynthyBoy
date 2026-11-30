# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""FILTER SELECTOR: the Filter routing/chain selector component.

Variants:
- 56 x 48 chain chip of the Filter page (`filterNativeChain`, tokens `filter.chain.*`): drawn by `selector.filter_chain_definition`
  ("CHAIN" on `render_dropdown_face(..., chevron=False)`, plus two power lamps for Filter 1 and Filter 2).
- 150 x 40 route cell of the Oscillator header (`filterSelectorRoute_150x40`, tokens `filter.route.*`): the same dropdown face without
  a chevron (`render_dropdown_face(..., chevron=False)`), centred Value Label (`Data`), Focus ring, and `list open` Button (`ListOpen`),
  plus a dimmed `NativeInactive` twin.
Docs: docs/ui-components/filter_selector.md.
"""
import tempfile
from pathlib import Path

from components.native.button.button import TRANSPARENT_HIT, write_transparent_hit
from components.native.selector.selector import (
    filter_chain_definition,
    render_dropdown_face,
    save_png_filter0,
    semibold,
)
from components.style import (
    argb as _style_argb,
    color as _style_color,
    dim_artwork,
    focus_ring_data,
    host_font_height,
    native_color as _style_native_color,
    size as _style_size,
)

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

# id, Filter 1 on, Filter 2 on, picture, caption (shown in the HTML, never in the picture)
STATES = (
    ("f1-on-f2-off", True, False, "filter-selector-f1-on-f2-off.png", "F1 be, F2 ki"),
    ("both-on", True, True, "filter-selector-both-on.png", "F1 be, F2 be"),
    ("both-off", False, False, "filter-selector-both-off.png", "Mindkét szűrő ki"),
    ("f1-off-f2-on", False, True, "filter-selector-f1-off-f2-on.png", "F1 ki, F2 be"),
)

ROUTE_STATES = (
    ("route-on", True, "Filter 1", "filter-selector-route-150x40.png", "Aktív útvonal (Filter 1)"),
    ("route-off", False, "Filter 1", "filter-selector-route-150x40-off.png", "Kikapcsolt oszcillátor"),
)


def render_state(f1_on, f2_on):
    """The 56 x 48 chip for one lamp state, composed from the images of the real definition (first face frame, lamp frames)."""
    geometry = _style_size("filter.chain")
    with tempfile.TemporaryDirectory() as tmp:
        definition = filter_chain_definition(tmp, "catalog choice menu")
        chip = Image.new("RGBA", (geometry["width"], geometry["height"]))
        for child in definition["componentsData"]:
            item = child["componentData"]
            if item.get("type") != "Image" or not item.get("data", {}).get("image"):
                continue
            x, y, w, h = map(int, child["bounds"]["bounds"].split())
            on = {"F1 power": f1_on, "F2 power": f2_on}.get(item["name"], False)
            with Image.open(Path(tmp) / item["data"]["image"]) as strip:
                frame = h if on else 0
                chip.alpha_composite(strip.convert("RGBA").crop((0, frame, w, frame + h)), (x, y))
    return chip


def render_route_face(*, active=True):
    """The 150 x 40 textless face of the route variant: `render_dropdown_face(..., chevron=False)`, dimmed when inactive."""
    g = _style_size("filter.route")
    face = render_dropdown_face(g["width"], g["height"], chevron=False)
    return face if active else dim_artwork(face)


def render_route_sample(active=True, value="Filter 1"):
    """Catalogue preview of the 150 x 40 route cell (face + centred value text)."""
    g = _style_size("filter.route")
    face = render_route_face(active=active)
    draw = ImageDraw.Draw(face)
    font = semibold(g["font"])
    if font is None:
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")
    colour = _style_color("theme.neon.text") if active else _style_color("inactive.preview.light")
    draw.text((g["width"] / 2, g["height"] / 2), value, font=font, fill=colour, anchor="mm")
    return face


def filter_selector_route_definition(skins_dir, *, active=True):
    """The 150 x 40 route cell definition (`filterSelectorRoute_150x40` / `NativeInactive filterSelectorRoute_150x40`)."""
    g = _style_size("filter.route")
    w, h, pad = g["width"], g["height"], g["pad_x"]
    skins = Path(skins_dir)
    skins.mkdir(parents=True, exist_ok=True)
    face_file = "filter_selector_route_150x40.png" if active else "filter_selector_route_150x40_off.png"
    save_png_filter0(render_route_face(active=active), skins / face_file)
    if active:
        write_transparent_hit(skins)
    font_h = host_font_height(g["font"])
    text_colour = _style_argb("theme.neon.text") if active else _style_argb("inactive.preview.light")
    items = []
    if active:
        items.append({
            "version": 2,
            "componentData": {"version": 1, "name": "focus", "type": "Focus", "data": focus_ring_data()},
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show",
                       "whenVisible": "WhenFocussed", "boundsType": "Absolute", "bounds": f"0 0 {w} {h}"},
        })
    items.extend([
        {
            "version": 2,
            "componentData": {
                "version": 1, "name": "Selector face", "type": "Image",
                "data": {"version": 2, "imageType": "Regular", "colour": _style_native_color("transparent"), "image": face_file},
            },
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show",
                       "whenVisible": "Always", "boundsType": "Absolute", "bounds": f"0 0 {w} {h}"},
        },
        {
            "version": 2,
            "componentData": {
                "version": 1, "name": "Title", "type": "Label",
                "data": {
                    "version": 1,
                    "textStyle": {
                        "version": 1,
                        "font": {"version": 1, "name": _style_size("font.family"),
                                 "style": _style_size("font.style.semibold"), "height": font_h},
                        "colour": text_colour,
                        "justification": "horizontallyCentred verticallyCentred",
                        "case": "Original",
                    },
                    "type": "Value",
                    "handleName": "Data",
                },
            },
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show",
                       "whenVisible": "Always", "boundsType": "Absolute", "bounds": f"{pad} 0 {w - 2 * pad} {h}"},
        },
    ])
    if active:
        items.append({
            "version": 2,
            "componentData": {
                "version": 1, "name": "list open", "type": "Button",
                "data": {
                    "version": 2, "onImage": TRANSPARENT_HIT, "offImage": TRANSPARENT_HIT,
                    "buttonId": 1, "numButtonsInGroup": 2, "handleName": "ListOpen", "gestureBehaviour": "Instant",
                },
            },
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": "Yes", "showWhenDataModelInvalid": "Hide",
                       "whenVisible": "Always", "boundsType": "Proportional", "bounds": "0 0 1 1"},
        })
    return {
        "version": 2,
        "actions": [],
        "backgroundData": {
            "version": 1,
            "focussed": {"version": 1, "colour": _style_native_color("transparent"), "image": ""},
            "unfocussed": {"version": 1, "colour": _style_native_color("transparent"), "image": ""},
        },
        "ignoreMousePresses": not active,
        "disableCoarseDataWheel": not active,
        "componentsData": items,
    }


def catalog_sections():
    """The catalogue sections: the 56 x 48 chain chip states and the 150 x 40 route header variant."""
    rg = _style_size("filter.route")
    return [
        {"heading": "Állapotok: a gomb arca a láncot jelzi, a felső kétszegmenses lámpasáv a két szűrő be/ki állapotát (cián = be, halvány = ki)",
         "images": [{"presentation": "sample", "file": file, "alt": f"FilterSelector: {caption}",
                     "caption": f"{caption} · {_style_size('filter.chain')['width']} × {_style_size('filter.chain')['height']} px"}
                    for _, _, _, file, caption in STATES]},
        {"heading": f"Útvonalválasztó fejléc-változat ({rg['width']} × {rg['height']} px, nyíl nélkül, középre zárt értékkel)",
         "images": [{"presentation": "sample", "file": file, "alt": f"FilterSelector útvonal: {caption}",
                     "caption": f"{caption} · {rg['width']} × {rg['height']} px"}
                    for _, _, _, file, caption in ROUTE_STATES]},
    ]


__all__ = [
    "STATES",
    "ROUTE_STATES",
    "render_state",
    "render_route_face",
    "render_route_sample",
    "filter_selector_route_definition",
    "catalog_sections",
]
