# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native MPC dial drawn by the host from layers instead of a 127-frame film strip per size.

The dial of components/native/level has three layers: the static track (with the centre tick of a bipolar dial), the value arc that
grows with the value, and the pointer with its thumb, which only rotates about the centre. This component ships each layer once:

  face     `rotary_face_<uni|bi>[_disabled].png`     the static track, the `backgroundImage` of a `RotatingImage` knob
  pointer  `rotary_pointer[_disabled].png`           the pointer and the thumb, the `foregroundImage` the host rotates with the value
  arc      `rotary_arc_<uni|bi>[_disabled]_<N>f.png` the value arc alone as a short film strip (an `Image` under the knob): its content
                                                     changes shape, so it cannot be a rotated picture; the thumb covers the step between frames

Every picture is drawn at ONE reference size (`rotary.reference`, the largest dial of the skin, so the host only ever reduces it) by the
level recipe (`render_dial_frame`, one layer at a time); a cell of any size uses the same pictures and the host scales them to the knob bounds
(SDK ui-reference 6.2 `imageScale`, 6.6 "Images are scaled to the entry bounds"). The disabled look is the enabled picture through `style.dim_artwork`,
the one disabled look of every control face.

SDK: ui-reference.md 6.2 Knob (`RotatingImage`: `foregroundImage`, `backgroundImage`, `imageScale`; `GenericNoLabel`: `polarity`), 6.6 Image.
"""
from pathlib import Path

from components.style import native_color as _native_color, size as _size

try:
    from PIL import Image
except ImportError:
    Image = None

REFERENCE = _size("rotary.reference")
ARC_FRAMES = _size("rotary.arc.frames")
POLARITIES = ("UniPolar", "BiPolar")


def _family(polarity):
    if polarity not in POLARITIES:
        raise ValueError(f"Unsupported native dial polarity: {polarity}")
    return "bi" if polarity == "BiPolar" else "uni"


def face_name(polarity="UniPolar", disabled=False):
    return f"rotary_face_{_family(polarity)}{'_disabled' if disabled else ''}.png"


def pointer_name(disabled=False):
    return f"rotary_pointer{'_disabled' if disabled else ''}.png"


def arc_name(polarity="UniPolar", disabled=False):
    return f"rotary_arc_{_family(polarity)}{'_disabled' if disabled else ''}_{ARC_FRAMES}f.png"


def _layer(value, polarity, part, disabled):
    from components.native.level.level import render_dial_frame
    from components.style import dim_artwork
    if Image is None:
        raise RuntimeError("Pillow is required to render the dial layers")
    picture = render_dial_frame(REFERENCE, value, bipolar=polarity == "BiPolar", parts=(part,))
    return dim_artwork(picture) if disabled else picture


def render_face(polarity="UniPolar", disabled=False):
    """The static layer: the track over the whole sweep and, bipolar, the centre tick."""
    return _layer(0.0, polarity, "track", disabled)


def render_pointer(disabled=False):
    """The rotating layer: the pointer and its thumb, drawn at the value where the host leaves the picture unrotated (`rotary.rest.value`)."""
    return _layer(_size("rotary.rest.value"), "UniPolar", "pointer", disabled)


def render_arc_strip(polarity="UniPolar", disabled=False):
    """The value arc alone, ARC_FRAMES frames from the minimum (top) to the maximum."""
    strip = Image.new("RGBA", (REFERENCE, REFERENCE * ARC_FRAMES))
    for index in range(ARC_FRAMES):
        strip.paste(_layer(index / (ARC_FRAMES - 1), polarity, "arc", disabled), (0, index * REFERENCE))
    return strip


def render_composed(value, polarity="UniPolar", disabled=False, *, diameter=None, arc=True):
    """What the host shows for `value`: face, the nearest arc frame, the pointer rotated about the centre; reduced to `diameter` (catalogue and tests)."""
    value = min(max(float(value), 0.0), 1.0)
    out = render_face(polarity, disabled)
    if arc:
        out.alpha_composite(_layer(round(value * (ARC_FRAMES - 1)) / (ARC_FRAMES - 1), polarity, "arc", disabled))
    turn = (value - _size("rotary.rest.value")) * _size("knob.sweep.degrees")
    out.alpha_composite(render_pointer(disabled).rotate(-turn, resample=Image.Resampling.BICUBIC))
    if diameter is not None and diameter != REFERENCE:
        out = out.resize((diameter, diameter), Image.Resampling.LANCZOS)
    return out


def write_pictures(skins_dir, *, arc=True):
    """Every picture of the component into `skins_dir`: 2 faces, 1 pointer, (arc) 2 arc strips, each enabled and disabled. Returns the file names."""
    names = []
    for disabled in (False, True):
        render_pointer(disabled).save(Path(skins_dir) / pointer_name(disabled))
        names.append(pointer_name(disabled))
        for polarity in POLARITIES:
            render_face(polarity, disabled).save(Path(skins_dir) / face_name(polarity, disabled))
            names.append(face_name(polarity, disabled))
            if arc:
                render_arc_strip(polarity, disabled).save(Path(skins_dir) / arc_name(polarity, disabled))
                names.append(arc_name(polarity, disabled))
    return names


def knob_data(polarity="UniPolar", *, disabled=False, handle="Data", image_scale=1.0):
    """Knob data of the rotated-image dial (SDK 6.2, version 4): the host rotates the pointer over the face. A disabled dial does not follow a drag."""
    return {
        "version": 4,
        "knobType": "RotatingImage",
        "foregroundImage": pointer_name(disabled),
        "backgroundImage": face_name(polarity, disabled),
        "imageScale": float(image_scale),
        "dragOrientation": "None" if disabled else "Vertical",
        "handleName": handle,
    }


def host_arc_knob_data(polarity="UniPolar", *, handle="Data"):
    """Knob data of the host's own arc dial (SDK 6.2 `GenericNoLabel`, version 5): the host draws it in its own colours, the skin cannot set them."""
    _family(polarity)
    return {"version": 5, "knobType": "GenericNoLabel", "polarity": polarity, "dragOrientation": "Vertical", "handleName": handle}


def arc_image_data(polarity="UniPolar", *, disabled=False, handle="Data"):
    """Image data of the value arc film strip (SDK 6.6, version 2); it lies under the knob and follows the same handle."""
    return {"version": 2, "imageType": "FilmStrip", "colour": _native_color("transparent"), "image": arc_name(polarity, disabled),
            "numFrames": ARC_FRAMES, "handleName": handle}


def definition_key(polarity="UniPolar", disabled=False):
    return f"rotaryDial_{_family(polarity)}{'_disabled' if disabled else ''}"


def dial_definition(polarity="UniPolar", *, disabled=False, arc=True):
    """The dial as ONE component type a cell places where it placed its `Knob`: the arc strip (when `arc`) and the rotated-image knob, both over the
    whole instance (proportional bounds), bound to the instance's `Data`. An instance of any size scales both layers. The focus ring stays the cell's."""
    def part(name, kind, data, focus):
        return {
            "version": 2,
            "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                       "boundsType": "Proportional", "bounds": "0 0 1 1"},
        }

    clear = {"version": 1, "colour": _native_color("transparent"), "image": ""}
    parts = [part("arc", "Image", arc_image_data(polarity, disabled=disabled), "No")] if arc else []
    parts.append(part("knob", "Knob", knob_data(polarity, disabled=disabled), "No" if disabled else "Yes"))
    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)},
            "ignoreMousePresses": bool(disabled), "disableCoarseDataWheel": bool(disabled), "componentsData": parts}


def build_skin_definitions(skins_dir, *, arc=True):
    """The four dial types (`rotaryDial_<uni|bi>[_disabled]`) for skin/defs_common.json, with the pictures written into `skins_dir`."""
    if skins_dir is not None:
        write_pictures(skins_dir, arc=arc)
    return {definition_key(polarity, disabled): dial_definition(polarity, disabled=disabled, arc=arc)
            for polarity in POLARITIES for disabled in (False, True)}


def dial_part(name, rect, polarity="UniPolar", *, disabled=False, handle="Data"):
    """A cell's dial entry at `rect` (x, y, w, h): an instance of the dial type. `handle` other than Data is passed as the instance's Data."""
    remap = [] if handle == "Data" else [{"key": "Data", "value": handle}]
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": definition_key(polarity, disabled), "data": {"version": 1, "handleName": "Data"}},
        "handle remapping": {"version": 1, "map": remap},
        "bounds": {"version": 1, "acceptsHWFocus": "No" if disabled else "Children", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                   "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(rect)},
    }


def knob_part(name, rect, polarity="UniPolar", *, disabled=False, handle="Data"):
    """A cell's dial entry at `rect` as a plain `Knob` (the rotated pointer over the face, no value arc)."""
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": "Knob", "data": knob_data(polarity, disabled=disabled, handle=handle)},
        "handle remapping": {"version": 1, "map": []},
        "bounds": {"version": 1, "acceptsHWFocus": "No" if disabled else "Yes", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                   "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(rect)},
    }


def render_catalog(path, *, values=(0.0, 0.5, 1.0)):
    """The catalogue picture: the composed dial at the three states, enabled then disabled, unipolar above bipolar, at the reference size."""
    gap = _size("dial.preview.strip.gap")
    columns = [(value, disabled) for disabled in (False, True) for value in values]
    sheet = Image.new("RGBA", (len(columns) * REFERENCE + (len(columns) - 1) * gap, 2 * REFERENCE + gap))
    for row, polarity in enumerate(POLARITIES):
        for column, (value, disabled) in enumerate(columns):
            sheet.alpha_composite(render_composed(value, polarity, disabled), (column * (REFERENCE + gap), row * (REFERENCE + gap)))
    sheet.save(path)


__all__ = [
    "REFERENCE", "ARC_FRAMES", "POLARITIES", "face_name", "pointer_name", "arc_name", "render_face", "render_pointer", "render_arc_strip",
    "render_composed", "write_pictures", "knob_data", "host_arc_knob_data", "arc_image_data", "definition_key", "dial_definition",
    "build_skin_definitions", "dial_part", "knob_part", "render_catalog",
]
