# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native MPC dial with one reference size for all instances.

The active dial combines a short track and value arc film strip with a rotating pointer knob.
The knob background is transparent so that the track underneath remains visible. A disabled
dial uses a single passive Image strip with the pointer drawn in each frame. A native Knob
can still write its handle even when its drag orientation is None.

The level recipe draws all layers at rotary.reference. Proportional bounds fit each cell.
The disabled face uses style.dim_artwork on the complete dial.

Host facts this relies on (docs/dsp-knowledge/skin-host-behaviour.md, "Rotated-image knob"): the host rotates the foreground about the centre of the knob bounds
through 311 degrees, symmetric about 12 o'clock, unrotated at `rotary.rest.value`: the dial tokens `knob.start.degrees` and `knob.sweep.degrees` hold that range, so the ring fits;
both knob pictures and an `Image` film strip frame are scaled to the bounds; `imageScale` multiplies that fit and stays 1.

SDK: ui-reference.md 6.2 Knob (`RotatingImage`: `foregroundImage`, `backgroundImage`, `imageScale`), 6.6 Image (`FilmStrip`).
"""
from pathlib import Path

from components.style import native_color as _native_color, size as _size

try:
    from PIL import Image
except ImportError:
    Image = None

REFERENCE = _size("rotary.reference")
SWEEP = _size("knob.sweep.degrees")
REST = _size("rotary.rest.value")
RING_FRAMES = _size("rotary.ring.frames")
DISABLED_FRAMES = _size("rotary.disabled.frames")
POLARITIES = ("UniPolar", "BiPolar")
CLEAR_NAME = "rotary_clear.png"


def _family(polarity):
    if polarity not in POLARITIES:
        raise ValueError(f"Unsupported native dial polarity: {polarity}")
    return "bi" if polarity == "BiPolar" else "uni"


def frame_count(disabled=False):
    return DISABLED_FRAMES if disabled else RING_FRAMES


def ring_name(polarity="UniPolar", disabled=False):
    return f"rotary_ring_{_family(polarity)}{'_disabled' if disabled else ''}_{frame_count(disabled)}f.png"


def pointer_name():
    return "rotary_pointer.png"


def _layers(value, polarity, parts, disabled):
    from components.native.level.level import render_dial_frame
    from components.style import dim_artwork
    if Image is None:
        raise RuntimeError("Pillow is required to render the dial layers")
    picture = render_dial_frame(REFERENCE, value, bipolar=polarity == "BiPolar", parts=parts)
    return dim_artwork(picture) if disabled else picture


def ring_frame_value(index, lag=None):
    """The value whose arc frame `index` shows. The host shows the frame nearest to the value, so each frame is drawn `rotary.ring.lag.frames` of a step short:
    the arc end never runs ahead of the thumb, it stays under it."""
    lag = _size("rotary.ring.lag.frames") if lag is None else lag
    return min(max((index - lag) / (RING_FRAMES - 1), 0.0), 1.0)


def ring_frame_index(value, disabled=False):
    """The frame the host shows for `value` (the nearest one)."""
    last = frame_count(disabled) - 1
    return min(last, int(min(max(float(value), 0.0), 1.0) * last + 0.5))


def render_ring_frame(index, polarity="UniPolar", disabled=False, lag=None):
    if disabled:
        # The pointer and arc share a frame, so neither needs a lag.
        return _layers(index / (DISABLED_FRAMES - 1), polarity, ("track", "arc", "pointer"), True)
    return _layers(ring_frame_value(index, lag), polarity, ("track", "arc"), False)


def render_ring_strip(polarity="UniPolar", disabled=False, lag=None):
    """The active ring or complete disabled face, from the minimum (top) to the maximum."""
    frames = frame_count(disabled)
    strip = Image.new("RGBA", (REFERENCE, REFERENCE * frames))
    for index in range(frames):
        strip.paste(render_ring_frame(index, polarity, disabled, lag), (0, index * REFERENCE))
    return strip


def render_pointer():
    """The rotating layer: the pointer and its thumb, drawn at the value where the host leaves the picture unrotated."""
    return _layers(REST, "UniPolar", ("pointer",), False)


def render_clear():
    from components.style import opacity, rgba
    return Image.new("RGBA", (REFERENCE, REFERENCE), rgba("ink.black", opacity("transparent")))


def render_composed(value, polarity="UniPolar", disabled=False, *, diameter=None):
    """Preview the nearest strip frame with host rotation only on an active dial."""
    value = min(max(float(value), 0.0), 1.0)
    out = render_ring_frame(ring_frame_index(value, disabled), polarity, disabled)
    if not disabled:
        out.alpha_composite(render_pointer().rotate(-(value - REST) * SWEEP, resample=Image.Resampling.BICUBIC))
    if diameter is not None and diameter != REFERENCE:
        out = out.resize((diameter, diameter), Image.Resampling.LANCZOS)
    return out


def write_pictures(skins_dir):
    """Write the active knob layers and both families of strips. Return their file names."""
    render_clear().save(Path(skins_dir) / CLEAR_NAME)
    render_pointer().save(Path(skins_dir) / pointer_name())
    names = [CLEAR_NAME, pointer_name()]
    for disabled in (False, True):
        for polarity in POLARITIES:
            render_ring_strip(polarity, disabled).save(Path(skins_dir) / ring_name(polarity, disabled))
            names.append(ring_name(polarity, disabled))
    return names


def knob_data(*, handle="Data"):
    """Knob data of the rotated pointer (SDK 6.2, version 4)."""
    return {
        "version": 4,
        "knobType": "RotatingImage",
        "foregroundImage": pointer_name(),
        "backgroundImage": CLEAR_NAME,
        "imageScale": 1.0,
        "dragOrientation": "Vertical",
        "handleName": handle,
    }


def ring_image_data(polarity="UniPolar", *, disabled=False, handle="Data"):
    """The Image follows the Data handle for either dial state (SDK 6.6, version 2)."""
    return {"version": 2, "imageType": "FilmStrip", "colour": _native_color("transparent"), "image": ring_name(polarity, disabled),
            "numFrames": frame_count(disabled), "handleName": handle}


def definition_key(polarity="UniPolar", disabled=False):
    return f"rotaryDial_{_family(polarity)}{'_disabled' if disabled else ''}"


def dial_definition(polarity="UniPolar", *, disabled=False):
    """Bind the face to Data. Only an active dial has an interactive pointer."""
    def part(name, kind, data, focus):
        return {
            "version": 2,
            "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                       "boundsType": "Proportional", "bounds": "0 0 1 1"},
        }

    parts = [part("ring", "Image", ring_image_data(polarity, disabled=disabled), "No")]
    if not disabled:
        parts.append(part("knob", "Knob", knob_data(), "Yes"))
    clear = {"version": 1, "colour": _native_color("transparent"), "image": ""}
    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)},
            "ignoreMousePresses": bool(disabled), "disableCoarseDataWheel": bool(disabled),
            "componentsData": parts}


def build_skin_definitions(skins_dir):
    """The four dial types (`rotaryDial_<uni|bi>[_disabled]`) of skin/defs_common.json, with the pictures written into `skins_dir`."""
    if skins_dir is not None:
        write_pictures(skins_dir)
    return {definition_key(polarity, disabled): dial_definition(polarity, disabled=disabled) for polarity in POLARITIES for disabled in (False, True)}


def dial_part(name, rect, polarity="UniPolar", *, disabled=False, handle="Data"):
    """A cell's dial entry at `rect` (x, y, w, h): an instance of the dial type. A `handle` other than Data is passed in as the instance's Data."""
    remap = [] if handle == "Data" else [{"key": "Data", "value": handle}]
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": definition_key(polarity, disabled), "data": {"version": 1, "handleName": "Data"}},
        "handle remapping": {"version": 1, "map": remap},
        "bounds": {"version": 1, "acceptsHWFocus": "No" if disabled else "Children", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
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
    "REFERENCE", "SWEEP", "REST", "RING_FRAMES", "DISABLED_FRAMES", "frame_count", "POLARITIES", "CLEAR_NAME", "ring_name", "pointer_name", "ring_frame_value", "ring_frame_index",
    "render_ring_frame", "render_ring_strip", "render_pointer", "render_clear", "render_composed", "write_pictures", "knob_data", "ring_image_data",
    "definition_key", "dial_definition", "build_skin_definitions", "dial_part", "render_catalog",
]
