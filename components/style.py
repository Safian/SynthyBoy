# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Shared native-family design data; bundle this module and its two JSON files together."""
import copy
from functools import lru_cache
import json
from pathlib import Path
import re

DIRECTORY = Path(__file__).resolve().parent


@lru_cache(maxsize=2)
def _data(filename):
    path = DIRECTORY / filename
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise ValueError(f"Cannot load native style data {path}: {error}") from error
    if not isinstance(data, dict) or type(data.get("version")) is not int or data["version"] != 1:
        raise ValueError(f"Expected native style data version 1 in {path}")
    return data


def _token(filename, group, name):
    try:
        return _data(filename)[group][name]
    except KeyError as error:
        raise ValueError(f"Missing native style token {name!r} in {DIRECTORY / filename} ({group})") from error


def color(name):
    value = _token("colors.json", "colors", name)
    if not isinstance(value, str) or not re.fullmatch(r"#[0-9a-fA-F]{6}", value):
        raise ValueError(f"Native color {name!r} must be #RRGGBB in colors.json")
    return value.lower()


CONTROL_LOOKS = ("shaded", "flat")


def control_look():
    """The look of the skin's controls (buttons, dropdowns, segmented faces): the token `control.look`
    ("shaded": the old gradient/bubble design, the owner's decision of 2026-11-27), or "flat" for the A/B
    comparison via the environment variable SYNTHYBOY_CONTROL_LOOK=flat."""
    import os
    look = os.environ.get("SYNTHYBOY_CONTROL_LOOK") or size("control.look")
    if look not in CONTROL_LOOKS:
        raise ValueError(f"control look must be one of {CONTROL_LOOKS}: {look!r}")
    return look


def rgb(name):
    value = color(name)
    return tuple(int(value[index:index + 2], 16) for index in (1, 3, 5))


def rgba(name, alpha=None):
    return rgb(name) + (opacity("opaque") if alpha is None else alpha,)


def argb(name, alpha=None):
    alpha = opacity("opaque") if alpha is None else alpha
    return f"{alpha:02x}" + color(name)[1:]


def size(name):
    def resolve(value, seen):
        if isinstance(value, dict) and set(value) == {"ref"}:
            target = value["ref"]
            if target in seen:
                raise ValueError(f"Cyclic native size token reference: {target}")
            return resolve(_token("sizes.json", "sizes", target), seen | {target})
        if isinstance(value, list):
            return [resolve(item, seen) for item in value]
        if isinstance(value, dict):
            return {key: resolve(item, seen) for key, item in value.items()}
        return value
    return resolve(_token("sizes.json", "sizes", name), {name})


def host_font_height(em):
    """The TUI Font height that makes the MPC host draw glyphs of `em` px (the inverse of native_font_em), one decimal."""
    return round(float(em) * size("font.host.height.per.em"), 1)


def native_font_em(height):
    """The em size in px the MPC host draws for a TUI font `height`.

    The host is JUCE: a Font height is ascent + descent (Titillium Web: 1133 + 388 per 1000
    em = font.host.height.per.em), so a TUI height of 15 draws 9.9 px em glyphs. The GPU
    overlay and Pillow take the size as the em. Previews of native labels use this to show
    the device size; measured on the Key 61.
    """
    return float(height) / size("font.host.height.per.em")


def palette():
    return copy.deepcopy(_data("colors.json")["palette"])


def named_sizes():
    return copy.deepcopy(_data("sizes.json")["named_sizes"])


def opacity(name):
    return _token("colors.json", "opacity", name)


def rect(name):
    return " ".join(map(str, size(name)))


def native_color(name):
    return _token("colors.json", "native", name)


def focus_ring_data():
    return {
        "version": 1,
        "backgroundColour": argb("text.white", opacity("focus")),
        "outlineColour": argb("focus.cyan"),
        "backgroundInset": size("focus.ring.inset"),
        "outlineThickness": size("focus.ring.stroke"),
    }


def _dim_artwork(image):
    from PIL import ImageOps
    grey = ImageOps.colorize(image.convert("L"), color("inactive.preview.dark"), color("inactive.preview.light"))
    grey.putalpha(image.convert("RGBA").getchannel("A"))
    return grey


def dim_artwork(image):
    """The disabled look of a rendered control face (public form of the one apply_control_state uses)."""
    return _dim_artwork(image)


def apply_control_state(definition, skins_dir, *, active):
    """Style the original native widgets; never replace controls with Images.

    Input authority remains with the bound UI bank. The MPC schema has no
    general enabled flag: remove actions/focus and knob drags in this state.
    """
    if active:
        return definition
    from PIL import Image

    result = copy.deepcopy(definition)
    result.update(actions=[], ignoreMousePresses=True, disableCoarseDataWheel=True)
    result["componentsData"] = [c for c in result["componentsData"] if c["componentData"]["type"] != "Focus"]
    for child in result["componentsData"]:
        child["bounds"]["acceptsHWFocus"] = "No"
        widget = child["componentData"]
        data = widget.get("data", {})
        if widget["type"] == "Knob":
            data["dragOrientation"] = "None"
        for key in ("image", "filmStrip", "onImage", "offImage", "foregroundImage", "backgroundImage"):
            if not data.get(key):
                continue
            asset = Path(data[key])
            disabled = asset.with_name(asset.stem + "_disabled.png")
            data[key] = str(disabled)
            if skins_dir is not None:
                target = Path(skins_dir) / disabled
                if not target.exists():
                    with Image.open(Path(skins_dir) / asset) as image:
                        _dim_artwork(image).save(target)
        if widget["type"] == "Label":
            data["textStyle"]["colour"] = argb("text.status.off")
    return result


def theme_colors(name):
    """Resolve a named C++ graph theme from the shared color token family."""
    result = {}
    for key, value in _token("colors.json", "themes", name).items():
        result[key] = [color(token) for token in value] if isinstance(value, list) else color(value)
    return result
