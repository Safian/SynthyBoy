# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native MPC LEVEL dial component and generator with Smooth and CompactDial variants."""
import copy
import math
from pathlib import Path

from components.style import (
    focus_ring_data,
    argb as _style_argb,
    native_color as _style_native_color,
    color as _style_color,
    opacity as _style_opacity,
    rgba as _style_rgba,
    rect as _style_rect,
    size as _style_size,
)

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    Image = ImageDraw = ImageFont = None

SIZE = _style_size('dial.diameter')
FRAMES = 127

COMPACT_48_RECTS = {
    "focus": tuple(_style_size('level.compact_48_rects.focus')),
    "knob": tuple(_style_size('level.compact_48_rects.knob')),
    "name": tuple(_style_size('level.compact_48_rects.name')),
    "value": tuple(_style_size('level.compact_48_rects.value')),
}

DEFAULT_DIAL_RECTS = {
    "focus": tuple(_style_size('level.default_dial_rects.focus')),
    "knob": tuple(_style_size('level.default_dial_rects.knob')),
    "name": tuple(_style_size('level.default_dial_rects.name')),
}

DEFAULT_RECTS = {
    "focus": tuple(_style_size('level.default_rects.focus')),
    "knob": tuple(_style_size('level.default_rects.knob')),
    "name": tuple(_style_size('level.default_rects.name')),
}


_SMOOTH_RECTS = {
    "focus": tuple(_style_size('level._smooth_rects.focus')),
    "knob": tuple(_style_size('level._smooth_rects.knob')),
    "name": tuple(_style_size('level._smooth_rects.name')),
    "value": tuple(_style_size('level._smooth_rects.value')),
}
PLAY_SMOOTH_RECTS = {
    "focus": tuple(_style_size('level.play_smooth_rects.focus')),
    "knob": tuple(_style_size('level.play_smooth_rects.knob')),
    "name": tuple(_style_size('level.play_smooth_rects.name')),
    "value": tuple(_style_size('level.play_smooth_rects.value')),
}
_SMOOTH_NAME_HEIGHT = _style_size('smooth.caption.font')
_SMOOTH_VALUE_HEIGHT = _style_size('smooth.value.font')


def value_label(name, rect, height=_style_size('level._value_label.geometry')):
    return {
        "version": 2,
        "componentData": {
            "version": 1,
            "name": name,
            "type": "Label",
            "data": {
                "version": 1,
                "textStyle": {
                    "version": 1,
                    "font": {"version": 1, "name": _style_size('font.family'), "style": _style_size('font.style.semibold'), "height": float(height)},
                    "colour": _style_argb("text.value"),
                    "justification": "horizontallyCentred verticallyCentred",
                    "case": "Original",
                },
                "type": "Value",
                "handleName": "Data",
            },
        },
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "No",
            "showWhenDataModelInvalid": "Show",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": "%d %d %d %d" % tuple(rect),
        },
    }


_value_label = value_label


def default_level_template():
    template = _default_level_template()
    as_dial(template["componentsData"][0])
    return template


def _default_level_template():
    return {
        "version": 2,
        "actions": [],
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": False,
        "backgroundData": {
            "version": 1,
            "focussed": {"version": 1, "colour": _style_native_color("transparent"), "image": ""},
            "unfocussed": {"version": 1, "colour": _style_native_color("transparent"), "image": ""},
        },
        "componentsData": [
            {
                "version": 2,
                "componentData": {
                    "version": 1,
                    "name": "knob",
                    "type": "Knob",
                    "data": {},
                },
                "handle remapping": {"version": 1, "map": []},
                "bounds": {
                    "version": 1,
                    "acceptsHWFocus": "Yes",
                    "showWhenDataModelInvalid": "Show",
                    "whenVisible": "Always",
                    "boundsType": "Absolute",
                    "bounds": _style_rect("level.default_level_template.geometry"),
                },
            },
            {
                "version": 2,
                "componentData": {
                    "version": 1,
                    "name": "name",
                    "type": "Label",
                    "data": {
                        "version": 1,
                        "type": "Name",
                        "handleName": "Caption",
                        "textStyle": {
                            "version": 1,
                            "font": {
                                "version": 1,
                                "name": _style_size('font.family'),
                                "style": _style_size('font.style.semibold'),
                                "height": _style_size('font.caption'),
                            },
                            "colour": _style_argb("text.caption"),
                            "justification": "left verticallyCentred",
                            "case": "Upper Case",
                        },
                    },
                },
                "handle remapping": {"version": 1, "map": []},
                "bounds": {
                    "version": 1,
                    "acceptsHWFocus": "No",
                    "showWhenDataModelInvalid": "Show",
                    "whenVisible": "Always",
                    "boundsType": "Absolute",
                    "bounds": _style_rect("level.default_level_template.geometry.offset1"),
                },
            },
        ],
    }


# The look whose tokens the native artwork follows (the GPU overlay's default look 1).
DIAL_LOOK = "neon"


def dial_text_colour(disabled=False):
    """The ARGB colour of a dial's caption and value: DIAL_TEXT_STYLE, or text.status.off when the dial is disabled / inactive (the one disabled dial text colour)."""
    return _style_argb("text.status.off" if disabled else DIAL_TEXT_STYLE["colour"])


def apply_dial_text_style(text_style, disabled=False):
    """The one text style of a dial's caption and value (DIAL_TEXT_STYLE: font.value, text.value), whatever the screen:
    every dial definition (level, pan, compact, stacked) sets its labels through this function."""
    text_style.setdefault("font", {})["height"] = float(_style_size(DIAL_TEXT_STYLE["font"]))
    text_style["colour"] = dial_text_colour(disabled)
    return text_style


def dial_caption_style(text_style, disabled=False):
    """The name of a dial: the dial text style, upper case (the caption is the same style as the value)."""
    apply_dial_text_style(text_style, disabled)
    text_style["case"] = "Upper Case"
    return text_style


def _inactive_grey(rgb):
    """ui::Pen::inactiveGrey: the luma, darkened to knob.inactive.percent (the drawn off look)."""
    r, g, b = rgb
    value = (r * 30 + g * 59 + b * 11) // 100 * int(_style_size("knob.inactive.percent")) // 100
    return (value, value, value)


# The layers of a dial picture: the static track (with the centre tick of a bipolar dial), the value arc, the pointer with its thumb.
DIAL_PARTS = ("track", "arc", "pointer")


def dial_geometry(diameter):
    """The geometry of a dial of `diameter` px: (radius, value stroke, track stroke) in px."""
    metrics = _style_size("theme." + DIAL_LOOK)
    stroke = max(_style_size("knob.stroke.min"), diameter * metrics["arcValue"])
    track = max(_style_size("knob.track.min"), diameter * metrics["arcTrack"])
    radius = diameter / 2 - stroke / 2 - _style_size("knob.radius.inset")
    return radius, stroke, track


def render_dial_frame(diameter, value, *, bipolar=False, active=True, value_arc=True, stops=0, parts=DIAL_PARTS):
    """One dial picture from the shared tokens.

    value_arc=False leaves out the gradient value arc (the SteppedDial face); stops=N (>= 2) adds a dot on the track at each of
    N evenly spaced angles. The defaults keep the Pan / Level pictures byte-identical.

    The track arc, the value arc in the four-stop flow gradient along the drawn piece, the
    bipolar centre tick, the pointer and the white thumb on the arc. Supersampled, then reduced.
    """
    import numpy as np
    from components.style import theme_colors

    palette = theme_colors(DIAL_LOOK)
    to_rgb = (lambda name: _inactive_grey(tuple(int(name[i:i + 2], 16) for i in (1, 3, 5)))) if not active \
        else (lambda name: tuple(int(name[i:i + 2], 16) for i in (1, 3, 5)))
    track_rgb, text_rgb, dim_rgb = to_rgb(palette["track"]), to_rgb(palette["text"]), to_rgb(palette["textDim"])
    flow = np.array([to_rgb(c) for c in palette["flow"]], dtype=np.float64)

    ss = int(_style_size("knob.supersample"))
    side = diameter * ss
    radius, stroke, track = (v * ss for v in dial_geometry(diameter))
    centre = side / 2
    start = math.radians(_style_size("knob.start.degrees"))
    sweep = math.radians(_style_size("knob.sweep.degrees"))
    angle_of = lambda v: start + min(max(v, 0.0), 1.0) * sweep

    ys, xs = np.mgrid[0:side, 0:side].astype(np.float64) + 0.5
    dx, dy = xs - centre, ys - centre
    dist = np.hypot(dx, dy)
    theta = np.mod(np.arctan2(dy, dx) - start, 2 * math.pi)   # 0 .. 2 pi from the start angle, clockwise on screen
    rgba = np.zeros((side, side, 4), dtype=np.float64)

    def over(mask_alpha, colour):
        alpha = np.clip(mask_alpha, 0.0, 1.0)[..., None]
        col = np.broadcast_to(np.asarray(colour, dtype=np.float64), rgba.shape[:2] + (3,)) if np.ndim(colour) == 1 else colour
        rgba[..., :3] = col * alpha + rgba[..., :3] * (1 - alpha)
        rgba[..., 3:] = alpha + rgba[..., 3:] * (1 - alpha)

    def arc_mask(a0, a1, width):
        """A round-capped arc from angle a0 to a1 (a0 <= a1, relative to the start), anti-aliased by the supersampling."""
        rel = theta
        inside = (rel >= a0) & (rel <= a1) & (np.abs(dist - radius) <= width / 2)
        mask = inside.astype(np.float64)
        for a in (a0, a1):
            ex, ey = centre + radius * math.cos(start + a), centre + radius * math.sin(start + a)
            mask = np.maximum(mask, (np.hypot(xs - ex, ys - ey) <= width / 2).astype(np.float64))
        return mask

    def segment_mask(r0, r1, a, width):
        ax, ay = centre + r0 * math.cos(a), centre + r0 * math.sin(a)
        bx, by = centre + r1 * math.cos(a), centre + r1 * math.sin(a)
        vx, vy = bx - ax, by - ay
        length2 = vx * vx + vy * vy
        u = np.clip(((xs - ax) * vx + (ys - ay) * vy) / length2, 0.0, 1.0)
        return (np.hypot(xs - (ax + u * vx), ys - (ay + u * vy)) <= width / 2).astype(np.float64)

    # drawStatic: the track over the whole sweep, the centre tick of a bipolar dial
    if "track" in parts:
        over(arc_mask(0.0, sweep, track), track_rgb)
    mid = sweep / 2
    if bipolar and "track" in parts:
        overhang = _style_size("knob.centre.overhang") * ss
        tick = segment_mask(radius - stroke / 2 - overhang, radius + stroke / 2 + overhang, start + mid,
                            _style_size("knob.centre.stroke") * ss)
        over(tick * _style_size("knob.centre.alpha") / 255, dim_rgb)
    # drawLive: the value arc in the flow gradient along the drawn piece (from the start, or from the middle)
    av = angle_of(value) - start
    origin = mid if bipolar else 0.0
    lo, hi = min(origin, av), max(origin, av)
    if stops:
        # stepped dial: a dot on the track at every stop angle (the selected one in the pointer colour, the others dim)
        for index in range(stops):
            sa = start + index * sweep / (stops - 1)
            sx, sy = centre + radius * math.cos(sa), centre + radius * math.sin(sa)
            chosen = abs(sa - (start + av)) < 1e-6
            over((np.hypot(xs - sx, ys - sy) <= stroke / 2 * _style_size("knob.stop.ratio")).astype(np.float64),
                 text_rgb if chosen else dim_rgb)
    if value_arc and "arc" in parts and hi - lo > 0.004:
        if bipolar and av < origin:
            # Run symmetrically outward from 12 o'clock (flow[0] cyan) toward the thumb (flow[3] magenta).
            t = np.clip((hi - theta) / (hi - lo), 0.0, 1.0)
            cap_lo, cap_hi = flow[3], flow[0]
        else:
            t = np.clip((theta - lo) / (hi - lo), 0.0, 1.0)
            cap_lo, cap_hi = flow[0], flow[3]
        s = t * 3.0
        index = np.minimum(s.astype(int), 2)
        u = (s - index)[..., None]
        gradient = flow[index] * (1 - u) + flow[index + 1] * u
        # the round caps take the colour of their own end
        gradient = np.where((theta < lo)[..., None] | (theta > 2 * math.pi - 0.5)[..., None], cap_lo, gradient)
        gradient = np.where(((theta > hi) & (theta <= 2 * math.pi - 0.5))[..., None], cap_hi, gradient)
        over(arc_mask(lo, hi, stroke), gradient)
    # the pointer and the thumb
    a = start + av
    pointer = segment_mask(radius * _style_size("knob.pointer.inner"), radius * _style_size("knob.pointer.outer"), a,
                           _style_size("knob.pointer.stroke") * ss)
    if "pointer" in parts:
        over(pointer * _style_size("knob.pointer.alpha") / 255, text_rgb)
    thumb = max(_style_size("knob.thumb.min") * ss, stroke * _style_size("knob.thumb.ratio"))
    tx, ty = centre + radius * math.cos(a), centre + radius * math.sin(a)
    if "pointer" in parts:
        over((np.hypot(xs - tx, ys - ty) <= thumb).astype(np.float64), text_rgb)

    # reduce the supersampled picture with premultiplied box averaging
    premultiplied = np.concatenate([rgba[..., :3] * rgba[..., 3:], rgba[..., 3:]], axis=2)
    small = premultiplied.reshape(diameter, ss, diameter, ss, 4).mean(axis=(1, 3))
    alpha = small[..., 3:]
    colour = np.where(alpha > 0, small[..., :3] / np.maximum(alpha, 1e-9), 0.0)
    out = np.concatenate([colour, alpha * 255], axis=2)
    return Image.fromarray(np.clip(np.rint(out), 0, 255).astype(np.uint8), "RGBA")


def dial_variants(dial):
    """The size variants of a catalogue dial entry (components/native/<name>/catalog.json "dial"), validated.

    Each variant: id, label, diameter (a shared sizes.json token), file (in the component's img directory), alt.
    Adding another size is adding one entry to "variants"; the picture renderer and the HTML generator both use this.
    """
    keys = {"bipolar", "states", "state_gap", "variants"}
    if not isinstance(dial, dict) or not keys <= set(dial) or not set(dial) <= keys | {"state_images", "text"}:
        raise ValueError(f"dial entry needs the fields {sorted(keys)} and may add state_images, text")
    if not dial["states"] or not all(isinstance(v, (int, float)) and 0 <= v <= 1 for v in dial["states"]):
        raise ValueError("dial states must be a nonempty list of values in 0..1")
    if not dial["variants"] or len({v.get("id") for v in dial["variants"]}) != len(dial["variants"]):
        raise ValueError("dial variants must be nonempty with unique ids")
    result = []
    for variant in dial["variants"]:
        if set(variant) != {"id", "label", "diameter", "file", "alt"}:
            raise ValueError("dial variant needs exactly id, label, diameter, file, alt")
        diameter = _style_size(variant["diameter"])
        if type(diameter) is not int or diameter <= 0:
            raise ValueError(f"dial variant diameter must be a positive integer size token: {variant['diameter']}")
        result.append(dict(variant, token=variant["diameter"], diameter=diameter))
    return result


# The one text style of every labelled catalogue dial: the caption and the value are drawn alike (the "bottom" look,
# the value style text.value). Change the two tokens here to restyle all labelled variants at once.
DIAL_TEXT_STYLE = {"font": "font.value", "colour": "text.value"}
DIAL_TEXT_LAYOUTS = ("right", "bottom", "top", "name_below")


def dial_state_images(dial):
    """One text-free picture per state: [{id, label, state, file, alt}], at the normal size."""
    result = []
    for item in dial.get("state_images", []):
        if set(item) != {"id", "label", "state", "file", "alt"} or not 0 <= item["state"] <= 1:
            raise ValueError("dial state image needs exactly id, label, state (0..1), file, alt")
        result.append(dict(item))
    return result


def dial_text_variants(dial):
    """The labelled layouts of a dial entry: (text, [{id, label, layout, file, alt}]); ([], []) when absent."""
    text = dial.get("text")
    if text is None:
        return None, []
    if set(text) != {"caption", "value", "state", "diameter", "variants"}:
        raise ValueError("dial text needs exactly caption, value, state, diameter, variants")
    diameter = _style_size(text["diameter"])
    if type(diameter) is not int or diameter <= 0:
        raise ValueError(f"dial text diameter must be a positive integer size token: {text['diameter']}")
    result = []
    for item in text["variants"]:
        if set(item) != {"id", "label", "layout", "file", "alt"} or item["layout"] not in DIAL_TEXT_LAYOUTS:
            raise ValueError(f"dial text variant needs id, label, file, alt and layout in {DIAL_TEXT_LAYOUTS}")
        result.append(dict(item))
    if len({v["id"] for v in result}) != len(result):
        raise ValueError("dial text variants need unique ids")
    return dict(text, diameter_px=diameter, token=text["diameter"]), result


def render_dial_labelled(diameter, state, caption, value, layout, *, bipolar=False, active=True, gap=0,
                         text_style=None, disabled=False):
    """One dial (render_dial_frame at its real size) with its caption and value text, for the catalogue only.

    layout: "right"  caption, with the value under it, to the right of the dial;
            "bottom" only the value under the dial;
            "top"    caption above, the dial, the value below;
            "name_below" the dial, its NAME under it and the VALUE under the name, both centred (the Osc page: names osc.font_em.dial_name,
                     values osc.font_em.dial_value; the skin cell is `dial_below_children`).
    The caption and the value use the same text_style (default DIAL_TEXT_STYLE: font and colour tokens).
    disabled: the inactive dial look (inactiveGrey, no gradient arc) with the text colour dimmed like every other
    disabled control (style.dim_artwork); off by default.
    """
    if Image is None:
        raise RuntimeError("Pillow is required to render dial previews")
    if layout not in DIAL_TEXT_LAYOUTS:
        raise ValueError(f"unknown dial text layout: {layout!r}")
    from components.style import native_font_em, shared_font_path
    text_style = text_style or DIAL_TEXT_STYLE
    font_file = shared_font_path()
    if not font_file.is_file():
        raise FileNotFoundError(f"Font file not found: {font_file}")
    font = ImageFont.truetype(str(font_file), round(native_font_em(_style_size(text_style["font"]))))
    colour = _style_color(text_style["colour"])
    if disabled:
        from components.style import dim_artwork
        colour = dim_artwork(Image.new("RGBA", (1, 1), colour)).getpixel((0, 0))
    diameter, gap = int(diameter), int(gap)
    dial = render_dial_frame(diameter, state, bipolar=bipolar, active=active and not disabled)
    probe = ImageDraw.Draw(Image.new("RGBA", (1, 1)))
    boxes = {text: probe.textbbox((0, 0), text, font=font) for text in (caption, value)}
    size = {text: (box[2] - box[0], box[3] - box[1]) for text, box in boxes.items()}

    def put(canvas, text, x, y):
        box = boxes[text]
        ImageDraw.Draw(canvas).text((x - box[0], y - box[1]), text, font=font, fill=colour)

    cw, ch = size[caption]
    vw, vh = size[value]
    if layout == "right":
        block_h = ch + gap + vh
        canvas = Image.new("RGBA", (diameter + gap + max(cw, vw), max(diameter, block_h)))
        top = (canvas.height - block_h) // 2
        canvas.alpha_composite(dial, (0, (canvas.height - diameter) // 2))
        put(canvas, caption, diameter + gap, top)
        put(canvas, value, diameter + gap, top + ch + gap)
    elif layout == "bottom":
        canvas = Image.new("RGBA", (max(diameter, vw), diameter + gap + vh))
        canvas.alpha_composite(dial, ((canvas.width - diameter) // 2, 0))
        put(canvas, value, (canvas.width - vw) // 2, diameter + gap)
    elif layout == "name_below":
        em = _style_size("osc.font_em")
        name_font = ImageFont.truetype(str(font_file), em["dial_name"])
        value_font = ImageFont.truetype(str(font_file), em["dial_value"])
        name = caption.upper()
        nb = probe.textbbox((0, 0), name, font=name_font)
        vb = probe.textbbox((0, 0), value, font=value_font)
        nw, nh, vw2, vh2 = nb[2] - nb[0], nb[3] - nb[1], vb[2] - vb[0], vb[3] - vb[1]
        row_name, row_value = _style_size("osc.dial")["name_height"], _style_size("osc.dial")["value_height"]
        canvas = Image.new("RGBA", (max(diameter, nw, vw2), diameter + row_name + row_value))
        canvas.alpha_composite(dial, ((canvas.width - diameter) // 2, 0))
        pen = ImageDraw.Draw(canvas)
        pen.text((canvas.width / 2, diameter + row_name / 2), name, font=name_font, fill=colour, anchor="mm")
        pen.text((canvas.width / 2, diameter + row_name + row_value / 2), value, font=value_font, fill=colour, anchor="mm")
    else:
        canvas = Image.new("RGBA", (max(diameter, cw, vw), ch + gap + diameter + gap + vh))
        put(canvas, caption, (canvas.width - cw) // 2, 0)
        canvas.alpha_composite(dial, ((canvas.width - diameter) // 2, ch + gap))
        put(canvas, value, (canvas.width - vw) // 2, ch + gap + diameter + gap)
    return canvas


def render_dial_preview(diameter, states, *, bipolar=False, active=True, gap=0, caption=False, value_text=None):
    """Catalogue picture of one dial size: the dial graphic only, one render_dial_frame per state side by side.

    Every state is drawn at its real `diameter` (no resampling) with `gap` px between the states. The caption
    and the value text are switched off by the `caption` / `value_text` parameters; anything but False/None is
    refused, because this picture is the text-free catalogue preview.
    """
    if Image is None:
        raise RuntimeError("Pillow is required to render dial previews")
    if caption is not False or value_text is not None:
        raise ValueError("render_dial_preview draws the dial graphic only")
    diameter = int(diameter)
    width = len(states) * diameter + (len(states) - 1) * int(gap)
    canvas = Image.new("RGBA", (width, diameter))
    for i, state in enumerate(states):
        canvas.alpha_composite(render_dial_frame(diameter, state, bipolar=bipolar, active=active),
                               (i * (diameter + int(gap)), 0))
    return canvas


def write_strip(path, frame_size=SIZE, bipolar=False, active=True):
    """A dial as ONE 127-frame film strip (render_dial_frame per frame, minimum at the top). No skin cell uses it: the skin's dials are the layered dial
    type (`dial_entry`); the macro card preview draws its own strip with it."""
    if Image is None:
        raise RuntimeError("Pillow is required to generate dial filmstrips")
    strip = Image.new("RGBA", (int(frame_size), int(frame_size) * FRAMES))
    for i in range(FRAMES):
        strip.paste(render_dial_frame(int(frame_size), i / (FRAMES - 1), bipolar=bool(bipolar), active=bool(active)), (0, i * int(frame_size)))
    strip.save(path, format="PNG")


def dial_entry(name, rect, polarity="UniPolar", *, disabled=False, handle="Data", focus=None):
    """A cell's dial at `rect` (x, y, w, h): an instance of the layered dial type of components/native/rotary (the ring film strip under the host-rotated pointer),
    whatever its size. `handle`: the cell's handle the dial follows; `focus`: the instance's acceptsHWFocus when the cell needs another one than the type's default
    (Children; No when disabled)."""
    from components.native.rotary.rotary import dial_part
    part = dial_part(name, [int(v) for v in rect], polarity, disabled=disabled, handle=handle)
    if focus is not None:
        part["bounds"]["acceptsHWFocus"] = focus
    return part


def as_dial(item, polarity="UniPolar", *, disabled=False):
    """Make the entry `item` of a cell template the dial (`dial_entry`) at the item's own bounds; its name and gates stay."""
    part = dial_entry(item["componentData"]["name"], item["bounds"]["bounds"].split(), polarity, disabled=disabled)
    item["componentData"] = part["componentData"]
    item["handle remapping"] = part["handle remapping"]
    item["bounds"]["acceptsHWFocus"] = part["bounds"]["acceptsHWFocus"]
    return item


def sub_dial_definition(template, skins_dir, *, bipolar=False):
    definition = copy.deepcopy(template)
    for item in definition["componentsData"]:
        if item["componentData"].get("type") == "Focus":
            item["componentData"]["data"] = focus_ring_data()
    controls = {item["componentData"]["name"]: item for item in definition["componentsData"]}
    as_dial(controls["knob"], "BiPolar" if bipolar else "UniPolar")
    caption = controls["name"]
    caption["bounds"]["bounds"] = _style_rect("level.sub_dial_definition.caption.bounds.bounds")
    style = caption["componentData"]["data"]["textStyle"]
    dial_caption_style(style)
    style["justification"] = "left verticallyCentred"
    value = _value_label("value", _style_size("level.sub_dial_definition.value.rect"))
    value_style = value["componentData"]["data"]["textStyle"]
    apply_dial_text_style(value_style)
    value_style.update(justification="left verticallyCentred")
    definition["componentsData"] = [
        c for c in definition["componentsData"] if c["componentData"]["name"] != "value"
    ]
    definition["componentsData"].append(value)
    return definition


def dial_definition(template=None, skins_dir=None, rects=None, *, bipolar=False):
    """The shared Play sub dial (LEVEL, or PAN when bipolar): knob, upper case caption, value under it."""
    if template is None:
        template = default_level_template()
    dial_rects = copy.deepcopy(rects if rects is not None else DEFAULT_DIAL_RECTS)
    definition = copy.deepcopy(template)

    for state in ("focussed", "unfocussed"):
        if state in definition.get("backgroundData", {}):
            definition["backgroundData"][state].update(colour=_style_native_color("transparent"), image="")

    for item in definition["componentsData"]:
        control = item["componentData"]
        name = control["name"]
        if name in dial_rects:
            item["bounds"]["bounds"] = "%d %d %d %d" % tuple(dial_rects[name])
        if name == "name":
            control["data"]["handleName"] = "Caption"
            dial_caption_style(control["data"].setdefault("textStyle", {}))

    definition["actions"] = [
        a for a in definition.get("actions", []) if a.get("handler") != "Show Overlay"
    ]

    return sub_dial_definition(definition, skins_dir, bipolar=bipolar)


def level_definition(template=None, skins_dir=None, rects=None):
    return dial_definition(template, skins_dir, rects, bipolar=False)


def compact_side_dial_definition(template=None, skins_dir=None, *, bipolar=False):
    """The 48 px side-label dial (knob left, caption and value at its side): LEVEL, or PAN when bipolar."""
    if template is None:
        template = default_level_template()
    definition = copy.deepcopy(template)
    for state in ("focussed", "unfocussed"):
        if state in definition.get("backgroundData", {}):
            definition["backgroundData"][state].update(colour=_style_native_color("transparent"), image="")

    rects = copy.deepcopy(COMPACT_48_RECTS)
    for item in definition["componentsData"]:
        control = item["componentData"]
        if control.get("type") == "Focus":
            control["data"] = focus_ring_data()
        name = control["name"]
        if name in rects:
            item["bounds"]["bounds"] = "%d %d %d %d" % tuple(rects[name])
        if name == "name":
            control["data"]["handleName"] = "Caption"
            dial_caption_style(control["data"].setdefault("textStyle", {}))
        elif name == "value":
            control["data"]["handleName"] = "Data"
            apply_dial_text_style(control["data"].setdefault("textStyle", {}))
            control["data"]["textStyle"]["justification"] = "left verticallyCentred"

    definition["actions"] = [
        a for a in definition.get("actions", []) if a.get("handler") != "Show Overlay"
    ]

    controls = {item["componentData"]["name"]: item for item in definition["componentsData"]}
    as_dial(controls["knob"], "BiPolar" if bipolar else "UniPolar")
    if "value" not in controls:
        val = _value_label("value", COMPACT_48_RECTS["value"])
        apply_dial_text_style(val["componentData"]["data"]["textStyle"])
        val["componentData"]["data"]["textStyle"]["justification"] = "left verticallyCentred"   # side-label dial: the value stands under the caption, left aligned
        definition["componentsData"].append(val)
    return definition


def compact_level_definition(template=None, skins_dir=None):
    return compact_side_dial_definition(template, skins_dir, bipolar=False)


# -------------------------------------------------------------------------
# CompactDial variant API
# -------------------------------------------------------------------------

def compact_dial_definition(template, rects=None, polarity="UniPolar", height=None, *, skins_dir=None):
    definition = copy.deepcopy(template)
    for state in ("focussed", "unfocussed"):
        if state in definition.get("backgroundData", {}):
            definition["backgroundData"][state].update(colour=_style_native_color("transparent"), image="")

    if rects is None:
        if height == _style_size('level.compact_dial_definition.geometry'):
            rects = copy.deepcopy(COMPACT_48_RECTS)
        else:
            rects = copy.deepcopy(DEFAULT_RECTS)

    has_value_target = "value" in rects
    if not has_value_target:
        definition["componentsData"] = [
            c for c in definition["componentsData"] if c["componentData"]["name"] != "value"
        ]

    for item in definition["componentsData"]:
        control = item["componentData"]
        if control.get("type") == "Focus":
            control["data"] = focus_ring_data()
        name = control["name"]
        if name in rects:
            item["bounds"]["bounds"] = "%d %d %d %d" % tuple(rects[name])
        if name == "knob":
            as_dial(item, polarity)
        elif name == "name":
            control["data"]["handleName"] = "Caption"
            dial_caption_style(control["data"].setdefault("textStyle", {}))
        elif name == "value":
            control["data"]["handleName"] = "Data"
            apply_dial_text_style(control["data"].setdefault("textStyle", {}))

    definition["actions"] = [
        a for a in definition.get("actions", []) if a.get("handler") != "Show Overlay"
    ]
    return definition


def labelled_dial_definition(rects, *, polarity="UniPolar", skins_dir=None, focus=True, justification="left verticallyCentred"):
    """A dial with its upper case caption and left aligned value beside it (the compact side-label cell): focus ring (when `focus`), knob, name, value;
    `rects` maps those names to (x, y, w, h); the knob strip is the frame size of the knob rect. The skin's compact dials are this builder with their cell rects."""
    background = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}

    def part(name, kind, data, rect, hw_focus, when_visible="Always"):
        return {
            "version": 2,
            "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 1, "acceptsHWFocus": hw_focus, "showWhenDataModelInvalid": "Show", "whenVisible": when_visible,
                       "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(rect)},
        }

    def label(label_type, handle, style):
        apply_dial_text_style(style)
        return {"version": 1, "textStyle": style, "type": label_type, "handleName": handle}

    def text_style(case):
        return {"version": 1, "font": {"version": 1, "name": _style_size('font.family'), "style": _style_size('font.style.semibold')},
                "colour": None, "justification": justification, "case": case}

    parts = []
    if focus:
        parts.append(part("focus", "Focus", focus_ring_data(), rects["focus"], "Yes", "WhenFocussed"))
    parts += [
        dial_entry("knob", rects["knob"], polarity),
        part("name", "Label", label("Name", "Caption", text_style("Upper Case")), rects["name"], "No"),
        part("value", "Label", label("Value", "Data", text_style("Original")), rects["value"], "No"),
    ]
    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": dict(background), "unfocussed": dict(background)},
            "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": parts}


def host_template_key_order(definition):
    """The key order of the MPC's own dial template (`ignoreMousePresses` and `disableCoarseDataWheel` before `backgroundData`, the Name label's `type` and `handleName`
    before its `textStyle`). The skin carries the dial cells of the filter, LFO, mixer and osc pages in this order and the cells of `_dial_cell` in the order of
    `labelled_dial_definition`; the host reads both alike. A cell row of `level.skin_labelled_dials` is built in the template order to keep the skin's bytes."""
    ordered = {key: definition[key] for key in ("version", "actions", "ignoreMousePresses", "disableCoarseDataWheel", "backgroundData", "componentsData")}
    for item in ordered["componentsData"]:
        data = item["componentData"]["data"]
        if data.get("type") == "Name":
            item["componentData"]["data"] = {key: data[key] for key in ("version", "type", "handleName", "textStyle")}
    return ordered


def dial_label_justification(rects):
    """The justification of a dial's caption and value from the cell layout: labels that start right of the knob are left aligned at the same x (the side-label rule),
    labels above or below the knob are centred."""
    knob_x, _, knob_w, _ = rects["knob"]
    return "left verticallyCentred" if rects["name"][0] >= knob_x + knob_w else "horizontallyCentred verticallyCentred"


def number_menu_actions():
    """A double tap or Enter on the dial cell opens the number menu of its value."""
    return [{"version": 1, "onAction": trigger, "handler": "Show Overlay", "handleName": "Data", "additionalData": "fx editor number menu"}
            for trigger in ("Double Click", "Enter Pressed")]


def labelled_dial_cells(skins_dir, file):
    """The dial cells of `level.skin_labelled_dials` that live in skin/`file`: {definition key: definition}; one row = polarity and the three rects, `number_menu` when a
    double tap or Enter opens the number menu. The labels follow the layout: beside the knob left aligned, above or below it centred (`dial_label_justification`)."""
    cells = {}
    for key, row in _style_size("level.skin_labelled_dials").items():
        if row["file"] == file:
            rects = {name: tuple(row[name]) for name in ("knob", "name", "value")}
            cells[key] = host_template_key_order(labelled_dial_definition(rects, polarity=row["polarity"], skins_dir=skins_dir, focus=False,
                                                                          justification=dial_label_justification(rects)))
            if row.get("number_menu"):
                cells[key]["actions"] = number_menu_actions()
            if "inactive" in row:   # the disabled twin of the cell, named by the row
                cells[row["inactive"]] = inactive_dial_definition(cells[key])
    return cells


def _dial_types():
    from components.native.rotary.rotary import POLARITIES, definition_key
    return {definition_key(polarity): definition_key(polarity, True) for polarity in POLARITIES}


_DIAL_TYPES = _dial_types()   # the enabled dial type -> its disabled twin


def inactive_dial_definition(definition):
    """The `NativeInactive` face of a dial definition: no focus ring, no touch, no coarse wheel, the disabled dial type and the disabled text colour."""
    inactive = copy.deepcopy(definition)
    inactive["ignoreMousePresses"] = True
    inactive["disableCoarseDataWheel"] = True
    inactive["componentsData"] = [c for c in inactive["componentsData"] if c["componentData"]["type"] != "Focus"]
    for item in inactive["componentsData"]:
        item["bounds"]["acceptsHWFocus"] = "No"
        kind, data = item["componentData"]["type"], item["componentData"]["data"]
        if kind in _DIAL_TYPES:
            item["componentData"]["type"] = _DIAL_TYPES[kind]
        elif kind == "Label":
            data["textStyle"]["colour"] = dial_text_colour(True)
    return inactive


def state_pair_definition(row):
    """A state pair of `level.skin_state_pairs` (components/sizes.json): the wrapper of a control whose disabled face (`inactive`) and live face (`active`) are two definitions; the host
    shows the one whose gate handle is valid. Gates: `gate` (a handle name ending in its number, default `NativeActiveGate0`) for the disabled face, the next number for the live face.
    Row defaults: `inactive` = "NativeInactive " + `active`, `active_focus` Children, layer `name` State, `coarse` false (disableCoarseDataWheel). The `NativeActive ...` keys are
    the dials' and cells' wrappers; the `lfoEditOptional...` keys (gate `NativeOptionalGate0`) are the LFO edit page's optional controls."""
    background = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}
    stem, number = row.get("gate", "NativeActiveGate0")[:-1], int(row.get("gate", "NativeActiveGate0")[-1])

    def layer(kind, focus, gate):
        return {
            "version": 2,
            "componentData": {"version": 1, "name": row.get("name", "State"), "type": kind, "data": {"version": 1, "handleName": "Data"}},
            "handle remapping": {"version": 1, "map": []},
            "bounds": {"version": 2, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Hide", "whenVisible": "Always",
                       "boundsType": "Proportional", "bounds": "0 0 1 1", "additionalInvalidatingHandles": [f"{stem}{gate}"]},
        }

    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": dict(background), "unfocussed": dict(background)},
            "ignoreMousePresses": True, "disableCoarseDataWheel": row.get("coarse", False),
            "componentsData": [layer(row.get("inactive", "NativeInactive " + row["active"]), "No", number),
                               layer(row["active"], row.get("active_focus", "Children"), number + 1)]}


def state_pairs(skins_dir, file):
    """The state pairs of `level.skin_state_pairs` that live in skin/`file`: {definition key: definition}."""
    return {key: state_pair_definition(row) for key, row in _style_size("level.skin_state_pairs").items() if row["file"] == file}


def dial_below_definition(skins_dir, polarity):
    """The cell with the NAME under the dial and the VALUE under the name (`oscNativeDialBelow_level` / `_pan`): knob, name, value, all centred."""
    definition = bare_dial_definition(skins_dir, _style_size("osc.dial")["diameter"], polarity=polarity)
    definition["componentsData"], _ = dial_below_children(0, 0, _style_size("level.skin_dial_below_width"), polarity=polarity)
    definition["ignoreMousePresses"] = False
    return definition


def osc_pair_panels(skins_dir, file):
    """The Osc panels with two dials side by side (`oscPanelPair_*` of `level.skin_pair_panels`) that live in skin/`file`: {definition key: definition}; one row = the panel `size`, the left
    edges `cells` of the two dial cells (`level.skin_dial_below_width` wide, from `osc.panel.content_y`) and `second_off` (the second dial disabled: the Osc page's inactive sub-oscillator)."""
    from components.native.panel.panel import framed_definition
    y, width = _style_size("osc.panel")["content_y"], _style_size("level.skin_dial_below_width")
    panels = {}
    for key, row in _style_size("level.skin_pair_panels").items():
        if row["file"] == file:
            first, _ = dial_below_children(row["cells"][0], y, width)
            second, _ = dial_below_children(row["cells"][1], y, width, handle="Data2", caption_handle="Caption2", disabled=row.get("second_off", False), suffix="2")
            panels[key] = framed_definition(tuple(row["size"]), first + second, title_handle="Title")
    return panels


def osc_position_panels(skins_dir, file):
    """The Osc FRAME panels (`oscPosPanel_*` of `level.skin_position_panels`) that live in skin/`file`: {definition key: definition}; one row = the panel `size`, the `knob` and `value`
    rects ([x, y, w, h]), `polarity`, and `disabled` (the inactive oscillator's grey). The title is bound to the owner's Caption."""
    from components.native.panel.panel import framed_definition
    em = _style_size("osc.font_em")
    panels = {}
    for key, row in _style_size("level.skin_position_panels").items():
        if row["file"] == file:
            disabled = row.get("disabled", False)
            parts = [_osc_dial_knob("knob", tuple(row["knob"]), "Data", row["polarity"], disabled),
                     _osc_dial_label("value", "Value", "Data", tuple(row["value"]), em["dial_value"], "left verticallyCentred", disabled=disabled)]
            panels[key] = framed_definition(tuple(row["size"]), parts, title_handle="Caption")
    return panels


OSC_LAYER_CELLS = (("Osc A", "osc1"), ("Osc B", "osc2"), ("Osc C", "osc3"), ("Osc D", "osc4"), ("Noise", "noise"))   # the Osc page's dial owners, in the page's order
OSC_LAYER_ENABLE = "kOscBase"   # handle whose `IndexedEnabling/<owner>/<owners>` gate shows the cell of the selected owner


def osc_layers(skins_dir, file):
    """The Osc dial layers (`oscNativePanLayer`, `oscNativeLevelLayer` of `level.skin_osc_layers`) that live in skin/`file` and their `NativeInactive` twins: {definition key: definition}.
    A layer holds one dial cell per oscillator and the Noise (the compact one) at the same place, each shown only while its owner is selected; one row = the
    parameter (`level` / `pan`: engine key `<owner>.<parameter>`, dial cell `oscNativeDialBelow_<parameter>` / `oscNativeCompact<Parameter>`), the `rect` of the oscillator cells and the `noise_rect`."""
    from components.native.host_params import host_params
    rows = {key: row for key, row in _style_size("level.skin_osc_layers").items() if row["file"] == file}
    keys = [f"{owner}.{row['parameter']}" for row in rows.values() for _, owner in OSC_LAYER_CELLS]
    numbers = host_params.engine_parameters(*keys)
    gate = host_params.parameter(OSC_LAYER_ENABLE)
    background = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}
    layers = {}
    for key, row in rows.items():
        parameter, title = row["parameter"], row["parameter"].upper()
        cells = []
        for index, (owner_name, owner) in enumerate(OSC_LAYER_CELLS):
            noise = owner == "noise"
            handle = numbers[f"{owner}.{parameter}"]
            cells.append({
                "version": 2,
                "componentData": {"version": 1, "name": f"Osc Native {parameter.title()} {owner_name}",
                                  "type": f"oscNativeCompact{parameter.title()}" if noise else f"oscNativeDialBelow_{parameter}",
                                  "data": {"version": 1, "handleName": "Data"}},
                "handle remapping": {"version": 1, "map": [{"key": "Data", "value": handle}, {"key": "Caption", "value": f"WithName[{title}]/{handle}"}]},
                "bounds": {"version": 2, "acceptsHWFocus": "Yes", "showWhenDataModelInvalid": "Hide", "whenVisible": "Always", "boundsType": "Absolute",
                           "bounds": " ".join(str(v) for v in row["noise_rect" if noise else "rect"]),
                           "additionalInvalidatingHandles": [f"IndexedEnabling/{index}/{len(OSC_LAYER_CELLS)}/{gate}"]},
            })
        layer = {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": dict(background), "unfocussed": dict(background)},
                 "ignoreMousePresses": True, "disableCoarseDataWheel": False, "componentsData": cells}
        layers[key] = layer
        inactive = copy.deepcopy(layer)
        inactive["disableCoarseDataWheel"] = True
        for cell in inactive["componentsData"]:
            cell["componentData"]["type"] = "NativeInactive " + cell["componentData"]["type"]
            cell["bounds"]["acceptsHWFocus"] = "No"
        layers["NativeInactive " + key] = inactive
    return layers


def _dial_cell(key, polarity="UniPolar", *, skins_dir, focus=True):
    return labelled_dial_definition({name: tuple(rect) for name, rect in _style_size("level.skin_cells")[key].items()},
                                    polarity=polarity, skins_dir=skins_dir, focus=focus)


def _skin_dials(skins_dir, family):
    out = {}
    if family == "play":
        for key in ("compactNativeDial56", "compactNativeRiseDial56", "playOscLevel56", "playOscFilterDial56"):
            out[key] = _dial_cell(key, skins_dir=skins_dir)
        out["playOscPan56"] = _dial_cell("playOscPan56", "BiPolar", skins_dir=skins_dir)
        for key in ("playOscLevel56", "playOscPan56", "playOscFilterDial56"):
            out["NativeInactive " + key] = inactive_dial_definition(out[key])
        smooth = dict(rects=PLAY_SMOOTH_RECTS, on_image="on_off_smooth_110x22_on.png", off_image="on_off_smooth_110x22_off.png",
                      handle_name="Active", value_height=_style_size("smooth.play.value.font"),
                      value_style=_style_size("font.style.semibold"), skins_dir=skins_dir)
        _write_smooth_title_images(skins_dir, smooth["on_image"], smooth["off_image"])
        out["compactNativeSmoothWithIndicator56"] = build_native_smooth_dial_with_indicator_definition(**smooth)
        out["compactNativeSmoothReadout56"] = build_native_smooth_dial_with_indicator_definition(active=False, **smooth)
    elif family == "osc":
        out["oscNativeCompactLevel"] = _dial_cell("oscNativeCompactLevel", skins_dir=skins_dir, focus=False)
        out["NativeInactive oscNativeCompactLevel"] = inactive_dial_definition(out["oscNativeCompactLevel"])
        for polarity, name in (("UniPolar", "level"), ("BiPolar", "pan")):
            out["oscNativeDialBelow_" + name] = dial_below_definition(skins_dir, polarity)
            out["NativeInactive oscNativeDialBelow_" + name] = inactive_dial_definition(out["oscNativeDialBelow_" + name])
        out.update(labelled_dial_cells(skins_dir, "defs_osc.json"))
    elif family in ("filter", "lfo", "mixer", "env"):
        out.update(labelled_dial_cells(skins_dir, f"defs_{family}.json"))
    elif family == "voice":
        out["voiceNativeStepLevel"] = bare_dial_definition(skins_dir, _style_size("level.skin_step_level_diameter"), polarity="BiPolar")
    if family == "common":
        from components.native.rotary.rotary import build_skin_definitions as dial_types
        out.update(dial_types(skins_dir))
    return out


def build_skin_definitions_common(skins_dir):
    """The level-owned part of `skin/defs_common.json`: the four dial types (`rotaryDial_*` of components/native/rotary) every dial cell places, with their pictures."""
    return _skin_dials(skins_dir, "common")


def build_skin_definitions_play(skins_dir):
    """The level-owned definitions of `skin/defs_play.json`: the 56 px dials and the SMOOTH pair (the caption stays two pictures on a Button)."""
    return _skin_dials(skins_dir, "play")


def build_skin_definitions_osc(skins_dir):
    """The level-owned definitions of `skin/defs_osc.json`: the compact Noise level and the dials with name and value below."""
    return _skin_dials(skins_dir, "osc")


def build_skin_definitions_env(skins_dir):
    """The level-owned dial cells of `skin/defs_env.json` (rows of `level.skin_labelled_dials`): the envelope dial and the bipolar curve dial."""
    return _skin_dials(skins_dir, "env")


def build_skin_definitions_filter(skins_dir):
    """The level-owned dial cells of `skin/defs_filter.json` (rows of `level.skin_labelled_dials`)."""
    return _skin_dials(skins_dir, "filter")


def build_skin_definitions_lfo(skins_dir):
    """The level-owned dial cells of `skin/defs_lfo.json` (rows of `level.skin_labelled_dials`)."""
    return _skin_dials(skins_dir, "lfo")


def build_skin_definitions_mixer(skins_dir):
    """The level-owned dial cells of `skin/defs_mixer.json` (rows of `level.skin_labelled_dials`)."""
    return _skin_dials(skins_dir, "mixer")


def build_skin_definitions_voice(skins_dir):
    """The level-owned definition of `skin/defs_voice.json`: the Voice step-level knob."""
    return _skin_dials(skins_dir, "voice")


def expected_smooth_instance(entry, index):
    """What `build_native_smooth_dual_state_pair` makes of a skin `Play LFO Smooth` / `... Off` entry (index 0: the active one, 1: the passive one):
    its own name, type, rect and extra gates (the pair's own switch gate comes first), the time and switch parameters of its remap."""
    handles = {item["key"]: item["value"] for item in entry["handle remapping"]["map"]}
    bounds = entry["bounds"]
    name, kind = entry["componentData"]["name"], entry["componentData"]["type"]
    gates = list(bounds["additionalInvalidatingHandles"])
    active, passive = build_native_smooth_dual_state_pair(
        int(handles["Data"].rsplit(" ", 1)[1]), int(handles["State"].rsplit(" ", 1)[1]), bounds["bounds"],
        active_type=kind, passive_type=kind, name_prefix=name[:-len(" Off")] if name.endswith(" Off") else name,
        extra_gates=gates[1:])
    result = passive if name.endswith(" Off") else active
    result["componentData"]["name"] = name
    return result


# -------------------------------------------------------------------------
# Smooth variant API
# -------------------------------------------------------------------------

def clone(template, name, parameter, rect):
    """Clone an MPC component template into an independent entry."""
    entry = copy.deepcopy(template)
    if isinstance(entry, dict):
        if "componentData" in entry and isinstance(entry["componentData"], dict):
            entry["componentData"]["name"] = name
        bounds_str = "%d %d %d %d" % tuple(rect) if isinstance(rect, (tuple, list)) else str(rect)
        if "bounds" in entry and isinstance(entry["bounds"], dict):
            entry["bounds"]["bounds"] = bounds_str
        else:
            entry["bounds"] = {
                "version": 1,
                "acceptsHWFocus": "Yes",
                "showWhenDataModelInvalid": "Show",
                "whenVisible": "Always",
                "boundsType": "Absolute",
                "bounds": bounds_str,
            }
        if parameter is not None:
            remap = entry.setdefault("handle remapping", {"version": 1, "map": []})
            remap_list = remap.setdefault("map", [])
            for m in remap_list:
                if isinstance(m, dict) and m.get("key") in ("Value", "Data"):
                    m["value"] = "Parameter %d" % parameter
                    break
            else:
                remap_list.append({"key": "Value", "value": "Parameter %d" % parameter})
    return entry


def is_smooth_applicable(instance):
    """Returns True if the LFO instance supports waveform smoothing (standard LFO 1..10).

    Random LFOs (RND 1..4 / instances 11..14) do not have a smoothing filter or parameter.
    """
    if isinstance(instance, str):
        inst_lower = instance.strip().lower()
        if inst_lower.startswith(("r", "rnd")):
            return False
        digits = "".join(c for c in inst_lower if c.isdigit())
        if digits:
            return 1 <= int(digits) <= 10
        return False
    elif isinstance(instance, (int, float)):
        return 1 <= int(instance) <= 10
    return False


def lfo_smooth_param_key(instance):
    """The engine parameter key for LFO smooth switch: 'lfoN.smooth' (N = 1..10).

    Returns None for random LFOs as smoothing is not applicable.
    """
    if not is_smooth_applicable(instance):
        return None
    num = int(instance) if isinstance(instance, (int, float)) else int("".join(c for c in instance if c.isdigit()))
    return "lfo%d.smooth" % num


def smooth_binding(toggle_template, clone_fn, proxy_indices, led_rect):
    """Smooth on/off UI component binding for compact LFO Play proxy."""
    cloner = clone_fn if clone_fn is not None else clone
    return cloner(toggle_template, "Smooth", proxy_indices[4], led_rect)


def build_standalone_smooth(toggle_template, instance_num, param_idx, rect, clone_fn=None, overlay_param=-1, last_visible_frame=18):
    """Build a standalone native LFO Smooth toggle component with correct per-instance remapping.

    Only applicable for standard LFOs 1..10. Returns None if not applicable.
    Ensures:
    1. Correct per-instance binding (lfoN.smooth -> Parameter <param_idx>).
    2. Operability:
       - No self-disabling condition (strips 'Enable' mapping and IndexedEnabling handles).
       - Toggle remains touchable and visible (showWhenDataModelInvalid='Show', whenVisible='Always').
    3. Overlay precedence:
       - In overlay skin variant, optionally adds RangedEnabling on overlay_param so the host widget
         hides while the plugin's GPU overlay is active (frame 24) and remains visible during frames 0..18.
    """
    if not is_smooth_applicable(instance_num):
        return None
    cloner = clone_fn if clone_fn is not None else clone
    instance = lfo_smooth_param_key(instance_num).split(".")[0][3:]
    name = f"LFO {instance} Smooth Native"
    entry = cloner(toggle_template, name, param_idx, rect)

    # Invalidate / remapping safety: strip self-disabling handles
    if "handle remapping" in entry:
        entry["handle remapping"]["map"] = [
            m for m in entry["handle remapping"].get("map", [])
            if m.get("from") != "Enable" and m.get("key") != "Enable"
        ]
        caption_map = next((m for m in entry["handle remapping"]["map"] if m.get("key") == "Caption"), None)
        if caption_map:
            caption_map["value"] = "WithName[Smooth]/Parameter %d" % param_idx
        else:
            entry["handle remapping"]["map"].append({"key": "Caption", "value": "WithName[Smooth]/Parameter %d" % param_idx})

    bounds = entry.setdefault("bounds", {})
    bounds["acceptsHWFocus"] = toggle_template.get("bounds", {}).get("acceptsHWFocus", "Yes") if isinstance(toggle_template, dict) else "Yes"
    bounds["showWhenDataModelInvalid"] = "Show"
    bounds["whenVisible"] = "Always"

    # Remove any IndexedEnabling handles on its own smooth parameter
    handles = list(bounds.get("additionalInvalidatingHandles", []))
    handles = [h for h in handles if not h.endswith("Parameter %d" % param_idx)]

    # Overlay hiding precedence (if overlay_param is supplied)
    if overlay_param >= 0:
        overlay_handle = "RangedEnabling/0/%d/33/Parameter %d" % (last_visible_frame, overlay_param)
        if overlay_handle not in handles:
            handles.append(overlay_handle)

    if handles:
        bounds["version"] = 2
    bounds["additionalInvalidatingHandles"] = handles
    return entry


def instantiate_standalone_smooth_for_tab(tab, instance_num, param_idx, rect, template=None, clone_fn=None):
    """Instantiate and append native Smooth toggle component to tab's componentsData, only when applicable."""
    if not is_smooth_applicable(instance_num):
        return None
    comp = build_standalone_smooth(template or {}, instance_num, param_idx, rect, clone_fn=clone_fn)
    if comp is not None and isinstance(tab, dict):
        comps = tab.setdefault("componentDefinition", {}).setdefault("componentsData", [])
        comps.append(comp)
    return comp


def _get_pil():
    try:
        from PIL import Image, ImageDraw, ImageFont
        return Image, ImageDraw, ImageFont
    except ImportError:
        raise RuntimeError("Pillow is required for rendering dial artwork")


def _get_font(size):
    from components.style import shared_font_path
    _, _, ImageFont = _get_pil()
    font_path = shared_font_path()
    if not font_path.is_file():
        raise FileNotFoundError(f"Font file not found: {font_path}")
    return ImageFont.truetype(str(font_path), size)


def _render_smooth_caption(on, scale=_style_size('level._render_smooth_caption.geometry')):
    """The exact bright/dim caption artwork used by the native state control."""
    Image, ImageDraw, _ = _get_pil()
    _, _, width, height = _SMOOTH_RECTS["name"]
    image = Image.new("RGBA", (width * scale, height * scale), _style_rgba("ink.black", _style_opacity("transparent")))
    draw = ImageDraw.Draw(image)
    draw.text((0, height * scale / 2), "SMOOTH", anchor="lm",
              font=_get_font(_SMOOTH_NAME_HEIGHT * scale),
              fill=_style_color("accent.cyan") if on else _style_color("smooth.caption.off"))
    return image






def _write_smooth_title_images(skins_dir, on_name, off_name):
    """The SMOOTH title of the Play cell as two pictures (a Button: bright = the smoothing is on, dim = off): left aligned text on the rectangle of the
    name, the same place and size as the title Label of the RISE dial (title above, value below)."""
    if skins_dir is None:
        return
    Image, ImageDraw, _ = _get_pil()
    _, _, width, height = PLAY_SMOOTH_RECTS["name"]
    scale = _style_size("sampling.standard")
    pad = _style_size("smooth.play.caption.pad")
    for name, on in ((on_name, True), (off_name, False)):
        image = Image.new("RGBA", (width * scale, height * scale), _style_rgba("ink.black", _style_opacity("transparent")))
        ImageDraw.Draw(image).text((pad * scale, height * scale / 2), "SMOOTH", anchor="lm",
                                   font=_get_font(_style_size("smooth.play.caption.font") * scale),
                                   fill=_style_color("accent.cyan") if on else _style_color("active_text.off"))
        image.resize((width, height), Image.Resampling.LANCZOS).save(Path(skins_dir) / name, format="PNG")


def build_native_smooth_dial_with_indicator_definition(
    unipolar_template=None,
    rects=None,
    on_image="smooth_caption_on.png",
    off_image="smooth_caption_off.png",
    interactive_toggle=True,
    handle_name="State",
    skins_dir=None,
    active=True,
    value_height=None,
    value_style=None,
):
    """Construct a native dial whose bright/dim SMOOTH caption is its state control.

    Layout within typical 116 x 72 cell:
    - focus: (0, 0, 116, 72)
    - knob: (2, 6, 60, 60)
    - name: (64, 16, 50, 24) - bright/dim 'SMOOTH' caption and toggle surface
    - value: (64, 42, 50, 24) - value readout

    Handles exposed:
    - Data: maps to smoothing time parameter
    - State / Active: maps to smoothing enable/switch parameter (feeds the caption Button/Indicator)
    """
    if rects is None:
        rects = _SMOOTH_RECTS

    background = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}

    focus_comp = {
        "version": 2,
        "componentData": {
            "version": 1,
            "name": "focus",
            "type": "Focus",
            "data": focus_ring_data(),
        },
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "Yes" if active else "No",
            "showWhenDataModelInvalid": "Show",
            "whenVisible": "WhenFocussed",
            "boundsType": "Absolute",
            "bounds": "%d %d %d %d" % tuple(rects["focus"]),
        },
    }

    knob_comp = dial_entry("knob", rects["knob"], disabled=not active, focus="No")   # the focus ring above is the cell's focus stop

    if interactive_toggle:
        caption_data = {
            "version": 2,
            "onImage": on_image,
            "offImage": off_image,
            "buttonId": 1,
            "numButtonsInGroup": 1,
            "handleName": handle_name,
            "gestureBehaviour": "Instant",
        }
        caption_type = "Button"
    else:
        caption_data = {
            "version": 1,
            "onImage": on_image,
            "offImage": off_image,
            "indicatorId": 1,
            "numIndicatorsInGroup": 1,
            "handleName": handle_name,
        }
        caption_type = "Indicator"

    name_comp = {
        "version": 2,
        "componentData": {"version": 1, "name": "name", "type": caption_type, "data": caption_data},
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "No",
            "showWhenDataModelInvalid": "Show",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": "%d %d %d %d" % tuple(rects["name"]),
        },
    }

    value_comp = {
        "version": 2,
        "componentData": {
            "version": 1,
            "name": "value",
            "type": "Label",
            "data": {
                "version": 1,
                "textStyle": {
                    "version": 1,
                    "font": {"version": 1, "name": _style_size('font.family'), "style": _style_size('font.style.regular') if value_style is None else value_style, "height": float(_SMOOTH_VALUE_HEIGHT if value_height is None else value_height)},
                    "colour": _style_argb("smooth.value.on" if active else "smooth.value.off"),
                    "justification": "left verticallyCentred",
                    "case": "Original",
                },
                "type": "Value",
                "handleName": "Data",
            },
        },
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "No",
            "showWhenDataModelInvalid": "Show",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": "%d %d %d %d" % tuple(rects["value"]),
        },
    }

    return {
        "version": 2,
        "actions": [],
        "backgroundData": {
            "version": 1,
            "focussed": background.copy(),
            "unfocussed": background,
        },
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": not active,
        "componentsData": [focus_comp, knob_comp, name_comp, value_comp],
    }


def build_native_smooth_dual_state_pair(
    time_param_idx,
    switch_param_idx,
    rect=(1064, 546, 196, 72),
    active_type="compactNativeSmoothWithIndicator",
    passive_type="compactNativeSmoothReadout",
    name_prefix="Play LFO Smooth",
    extra_gates=(),
):
    """Build a pair of active and passive native entries gated via IndexedEnabling.

    When switch_param_idx is 1: active component is shown (knob is active, SMOOTH caption bright).
    When switch_param_idx is 0: passive component is shown (readout only, knob inactive, SMOOTH caption dim).
    """
    bounds_str = "%d %d %d %d" % tuple(rect) if isinstance(rect, (tuple, list)) else str(rect)
    remap = [
        {"key": "Data", "value": f"Parameter {time_param_idx}"},
        {"key": "Caption", "value": f"WithName[SMOOTH]/Parameter {time_param_idx}"},
        {"key": "State", "value": f"Parameter {switch_param_idx}"},
        {"key": "Active", "value": f"Parameter {switch_param_idx}"},
    ]

    active_entry = {
        "version": 2,
        "componentData": {"version": 1, "name": f"{name_prefix} Active", "type": active_type, "data": {"version": 1, "handleName": "Data"}},
        "handle remapping": {"version": 1, "map": copy.deepcopy(remap)},
        "bounds": {
            "version": 2,
            "acceptsHWFocus": "Yes",
            "showWhenDataModelInvalid": "Hide",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": bounds_str,
            "additionalInvalidatingHandles": [f"IndexedEnabling/1/2/Parameter {switch_param_idx}", *extra_gates],
        },
    }

    passive_entry = {
        "version": 2,
        "componentData": {"version": 1, "name": f"{name_prefix} Off", "type": passive_type, "data": {"version": 1, "handleName": "Data"}},
        "handle remapping": {"version": 1, "map": copy.deepcopy(remap)},
        "bounds": {
            "version": 2,
            "acceptsHWFocus": "No",
            "showWhenDataModelInvalid": "Hide",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": bounds_str,
            "additionalInvalidatingHandles": [f"IndexedEnabling/0/2/Parameter {switch_param_idx}", *extra_gates],
        },
    }

    return active_entry, passive_entry


__all__ = [
    # Level API
    "SIZE",
    "FRAMES",
    "COMPACT_48_RECTS",
    "DEFAULT_DIAL_RECTS",
    "value_label",
    "_value_label",
    "default_level_template",
    "write_strip",
    "sub_dial_definition",
    "dial_definition",
    "level_definition",
    "compact_side_dial_definition",
    "compact_level_definition",
    # CompactDial API
    "DEFAULT_RECTS",
    "compact_dial_definition",
    "bare_dial_definition",
    "stacked_dial_definition",
    "dial_text_colour",
    "dial_below_children",
    # Smooth API
    "PLAY_SMOOTH_RECTS",
    "clone",
    "is_smooth_applicable",
    "lfo_smooth_param_key",
    "smooth_binding",
    "build_standalone_smooth",
    "instantiate_standalone_smooth_for_tab",
    "build_native_smooth_dial_with_indicator_definition",
    "build_native_smooth_dual_state_pair",
    # Skin generation
    "labelled_dial_definition",
    "inactive_dial_definition",
    "state_pair_definition",
    "state_pairs",
    "dial_below_definition",
    "dial_entry",
    "as_dial",
    "build_skin_definitions_common",
    "build_skin_definitions_play",
    "build_skin_definitions_osc",
    "build_skin_definitions_voice",
    "expected_smooth_instance",
]


def bare_dial_definition(skins_dir, diameter, *, polarity):
    """A focused, draggable native knob without a caption or value."""
    from components.native.button.button import entry
    from components.native.selector.selector import passive_layer

    rect = (0, 0, diameter, diameter)
    focus = entry("focus", "Focus", focus_ring_data(), rect, focus="No")
    focus["bounds"]["whenVisible"] = "WhenFocussed"
    knob = dial_entry("knob", rect, polarity)
    return passive_layer([focus, knob])


def stacked_dial_definition(skins_dir, size, *, diameter, caption_height,
                            polarity="UniPolar", alternate_caption=None):
    """Caption above an editable dial and host-formatted value below it.

    alternate_caption is (normal gate, alternate gate, alternate text).
    """
    from components.native.name_value.name_value import _label_component

    width, height = size
    rects = {"focus": (0, 0, width, height),
             "knob": ((width - diameter) // 2, caption_height, diameter, diameter),
             "name": (0, 0, width, caption_height),
             "value": (0, caption_height + diameter, width, height - caption_height - diameter)}
    if min(rects["value"][3], caption_height, diameter) <= 0 or diameter > width:
        raise ValueError("Stacked dial needs space for its caption, knob and value")

    definition = bare_dial_definition(skins_dir, diameter, polarity=polarity)
    focus, knob = definition["componentsData"]
    focus["bounds"]["bounds"] = " ".join(map(str, rects["focus"]))
    knob["bounds"]["bounds"] = " ".join(map(str, rects["knob"]))
    centre = "horizontallyCentred verticallyCentred"
    caption = _label_component("name", "Name", "Caption", rects["name"],
                               _style_size("font.caption"), _style_argb("text.caption"), centre)
    dial_caption_style(caption["componentData"]["data"]["textStyle"])
    value = _label_component("value", "Value", "Data", rects["value"],
                             _style_size("font.value"), _style_argb("text.value"), centre)
    apply_dial_text_style(value["componentData"]["data"]["textStyle"])
    definition["componentsData"].extend([caption, value])
    if alternate_caption:
        normal_gate, alt_gate, alt_text = alternate_caption
        caption["bounds"].update(version=2, showWhenDataModelInvalid="Hide", additionalInvalidatingHandles=[normal_gate])
        alternate = copy.deepcopy(caption)
        alternate["bounds"]["additionalInvalidatingHandles"] = [alt_gate]
        alternate["componentData"]["name"] = "alternate caption"
        alternate["componentData"]["data"].update(type="Text", text=alt_text)
        definition["componentsData"].append(alternate)
    definition["ignoreMousePresses"] = False
    definition["actions"] = number_menu_actions()
    return definition


def card_dial_definition(skins_dir, row):
    """The dial card of the Mod page (`level.skin_card_dials`): a card that lights up in `mod_row.focus` while focussed, with the caption (`name`), the 90 px dial (`knob`, `polarity`)
    and the value below (`value`, all rects as [x, y, w, h]); every part is hidden while the data model is invalid (the Mod instance owns the gate)."""
    from components.native.button.button import entry
    from components.native.name_value.name_value import _label_component
    centre = "horizontallyCentred verticallyCentred"
    caption = _label_component("name", "Name", "Caption", row["name"], _style_size("font.caption"), _style_argb("text.caption"), centre)
    dial_caption_style(caption["componentData"]["data"]["textStyle"])
    knob = dial_entry("knob", row["knob"], row["polarity"])
    value = _label_component("value", "Value", "Data", row["value"], _style_size("font.value"), _style_argb("text.value"), centre)
    apply_dial_text_style(value["componentData"]["data"]["textStyle"])
    parts = [caption, knob, value]
    for part in parts:
        part["bounds"]["showWhenDataModelInvalid"] = "Hide"
    clear = _style_native_color("transparent")
    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": _style_argb("mod_row.focus"), "image": ""},
                                                           "unfocussed": {"version": 1, "colour": clear, "image": ""}},
            "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": parts}


def card_dials(skins_dir, file):
    """The dial cards of `level.skin_card_dials` that live in skin/`file`: {definition key: definition}."""
    return {key: card_dial_definition(skins_dir, row) for key, row in _style_size("level.skin_card_dials").items() if row["file"] == file}


def stacked_dials(skins_dir, file):
    """The stacked dials (caption above, 90 px knob, value below) of `level.skin_stacked_dials` that live in skin/`file`: {definition key: definition}; one row = size, polarity; the caption row is `level.stacked_caption_height` high in every cell."""
    return {key: stacked_dial_definition(skins_dir, tuple(row["size"]), diameter=_style_size("level.skin_step_level_diameter"), caption_height=_style_size("level.stacked_caption_height"), polarity=row["polarity"])
            for key, row in _style_size("level.skin_stacked_dials").items() if row["file"] == file}


def _osc_dial_label(name, kind, handle, rect, em, justification, upper=False, disabled=False):
    from components.native.name_value.name_value import _label_component
    from components.style import host_font_height
    label = _label_component(name, kind, handle, rect, host_font_height(em), dial_text_colour(disabled), justification)
    if upper:
        label["componentData"]["data"]["textStyle"]["case"] = "Upper Case"
    return label


def _osc_dial_knob(name, rect, handle, polarity, disabled):
    return dial_entry(name, rect, polarity, disabled=disabled, handle=handle)   # the cell is a definition: its parent instance owns the gate (the dial carries Show)


def dial_below_children(x, y, width, *, handle="Data", caption_handle="Caption", polarity="UniPolar",
                        disabled=False, suffix=""):
    """The parts of a dial with its NAME under the dial and its VALUE under the name, all centred in a cell `width` wide at (x, y):
    knob (osc.dial.diameter), name (osc.font_em.dial_name, upper case), value (osc.font_em.dial_value). Returns (children, height)."""
    d = _style_size("osc.dial")
    em = _style_size("osc.font_em")
    diameter, name_h, value_h = d["diameter"], d["name_height"], d["value_height"]
    centre = "horizontallyCentred verticallyCentred"
    parts = [
        _osc_dial_knob("knob" + suffix, (x + (width - diameter) // 2, y, diameter, diameter), handle, polarity, disabled),
        _osc_dial_label("name" + suffix, "Name", caption_handle, (x, y + diameter, width, name_h), em["dial_name"],
                        centre, upper=True, disabled=disabled),
        _osc_dial_label("value" + suffix, "Value", handle, (x, y + diameter + name_h, width, value_h), em["dial_value"],
                        centre, disabled=disabled),
    ]
    return parts, diameter + name_h + value_h

