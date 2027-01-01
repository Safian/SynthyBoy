# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native MPC button construction, action-button components and Filter tab navigation."""
import copy
import hashlib
import json
import math
import re
from pathlib import Path

from components.style import (
    action_button_actions,
    focus_ring_part,
    list_open_actions,
    list_opener_button,
    argb as _style_argb,
    host_font_height,
    color as _style_color,
    rgb as _style_rgb,
    rgba as _style_rgba,
    size as _style_size,
    shared_font_path as _shared_font_path,
)

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    Image = ImageDraw = ImageFont = None

COMPONENT_DIR = Path(__file__).resolve().parent
IMG_DIR = COMPONENT_DIR / "img"
FONT_FILE = _shared_font_path()
REGULAR_FONT_FILE = _shared_font_path("regular")


TRANSPARENT_HIT = "native_button_hit.png"
STATE_HIT = "native_state_hit.png"   # the same picture under a toggle whose state another component draws: focus_stops tells it from a button that only acts by this name
HIT_ALPHA = 3   # the least alpha the host gives a touch area (Open MPC SDK-PORTING.md section 10)


def write_transparent_hit(directory, name=TRANSPARENT_HIT):
    """The touch picture of a Button that draws nothing: one pixel of alpha 3. A fully transparent picture has no touch area, alpha 3 is enough and invisible (Open MPC `docs/SDK-PORTING.md` section 10 "Skin: tapping a display")."""
    path = Path(directory) / name
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.new("RGBA", (1, 1), (0, 0, 0, HIT_ALPHA)).save(path)
    return name


def gradient_face(size, *, inset, radius, frame, fill, line, span):
    """The shared Play-panel control box: a rounded box with a vertical gradient fill and a keyline, drawn at the size given.

    fill and line are (top, bottom) RGB pairs: the fill is constant down to span["start"] (a fraction of the box
    height), darkens linearly to span["end"] and is constant below; the keyline follows the same ramp when its two
    colours differ. Used by the dropdown (selector.render_dropdown_face) and the button look "shaded" (action_art),
    so both share control.gradient. `size`, `inset`, `radius` and `frame` are in the caller's (supersampled) pixels.
    """
    mask = Image.new("L", size)
    box = (inset, inset, size[0] - inset - 1, size[1] - inset - 1)
    ImageDraw.Draw(mask).rounded_rectangle(box, radius, fill=255)
    face = Image.new("RGBA", size)
    pen = ImageDraw.Draw(face)
    top, bottom = fill
    line_top, line_bottom = line

    def blend(y):
        return min(1., max(0., ((y - inset) / max(1, box[3] - inset) - span["start"]) / (span["end"] - span["start"])))

    for y in range(box[1], box[3] + 1):
        t = blend(y)
        pen.line((box[0], y, box[2], y), fill=tuple(round(lo + t * (hi - lo)) for lo, hi in zip(top, bottom)))
    face.putalpha(mask)
    if line_top == line_bottom:
        pen.rounded_rectangle(box, radius, outline="#%02x%02x%02x" % tuple(line_top), width=frame)
    else:
        # The keyline darkens down the box with the fill (bright top edge, dark bottom edge).
        outline = Image.new("L", size)
        ImageDraw.Draw(outline).rounded_rectangle(box, radius, outline=255, width=frame)
        ramp = Image.new("RGBA", size)
        ramp_pen = ImageDraw.Draw(ramp)
        for y in range(box[1], box[3] + 1):
            t = blend(y)
            ramp_pen.line((0, y, size[0], y), fill=tuple(round(lo + t * (hi - lo)) for lo, hi in zip(line_top, line_bottom)) + (255,))
        face.paste(ramp, (0, 0), outline)
    return face, pen


def regular(size):
    if ImageFont is None or not REGULAR_FONT_FILE.is_file():
        return None
    return ImageFont.truetype(str(REGULAR_FONT_FILE), size)


def bold(size):
    if ImageFont is None or not FONT_FILE.is_file():
        return None
    # Reference artwork uses FreeType's basic layout. Select it explicitly
    # so optional system RAQM cannot alter the generated label pixels.
    return ImageFont.truetype(str(FONT_FILE), size, layout_engine=ImageFont.Layout.BASIC)


def shaded_box(size, *, radius, frame, inset=0, active=False, accent=None):
    """Render a shared shaded or active gradient button box using button.gradient.* / radio.active.* tokens."""
    if active:
        fill = (_style_rgb("accent.cyan"), _style_rgb("radio.active.bottom"))
        line = (_style_rgb("radio.active.border"),) * 2
    else:
        fill = (_style_rgb("button.gradient.top"), _style_rgb("button.gradient.bottom"))
        line = (_style_rgb(accent),) * 2 if accent is not None else (
            _style_rgb("button.gradient.border"), _style_rgb("button.gradient.border.bottom"))
    return gradient_face(size, inset=inset, radius=radius, frame=frame, span=_style_size("control.gradient"),
                         fill=fill, line=line)


LOOKS = ("shaded", "active", "ghost")


def action_art(*, icon=None, text=None, width=None, colour=None, height=None, look=None, accent=None, weight="bold"):
    """A native action button face: a text label or an icon (power, close, trash, move_left, move_right, fit, expand) on its box.

    height: None keeps the 48 px face every skin button uses; 32 / 40 / 48 / 56 take their `button.size.<px>`
            tokens (font, radius, text padding) and scale the icon about the box centre.
    weight: "bold" (a plain or active label) or "regular" (the label of an inactive state of a button that has an on and an off picture).
    look:   None / "shaded" the default shaded face: the control.gradient fill and keyline (button.gradient.* colours);
            "active" the shaded gradient shape filled with the accent (accent.cyan to radio.active.bottom, keyline
                     radio.active.border); the caller passes colour=radio.active.text (a selected button of a group);
            "ghost"  no face at all (no fill, no keyline): the icon or text only, on a transparent picture.
    """
    if Image is None:
        raise RuntimeError("Pillow is required for action_art")
    if bool(icon) == bool(text):
        raise ValueError("Supply exactly one icon or text label")
    colour = _style_color("accent.red" if icon == "trash" else "text.icon") if colour is None else colour   # the trash is red on every page
    look = "shaded" if look is None else look
    if look not in LOOKS:
        raise ValueError(f"look must be one of {LOOKS}: {look!r}")
    art = _style_size('button.art')
    scale = art['scale']
    measures = dict(art) if height is None else dict(art, **_style_size(f"button.size.{height}"))
    box_height, factor = measures['height'], measures['height'] / art['height']
    if icon:
        font = None
        minimum = box_height
    else:
        font = (regular if weight == "regular" else bold)(measures['font'] * scale)
        if font is None:
            raise FileNotFoundError(f"Font file not found: {FONT_FILE}")
        minimum = math.ceil(font.getlength(text) / scale) + measures['padding']
    width = minimum if width is None else width
    wave_icon = icon in ("wave_single", "wave_stack")
    if width < minimum or (icon and not wave_icon and width != box_height):
        raise ValueError("Button width does not fit its content")
    size = (width * scale, box_height * scale)
    if look in ("shaded", "active"):
        image, pen = shaded_box(size, radius=measures['radius'] * scale, frame=art['outline'] * scale,
                                active=(look == "active"), accent=accent)
    else:
        image = Image.new("RGBA", size)
        pen = ImageDraw.Draw(image)

    def stroke(points, stroke_width):
        ox, oy = art['origin']
        if height is None:
            points = [(round((x - ox) * scale), round((y - oy) * scale)) for x, y in points]
        else:
            # The 48 px icon geometry, scaled about the box centre.
            half, centre = art['height'] / 2, box_height / 2
            points = [(round(((x - ox - half) * factor + centre) * scale), round(((y - oy - half) * factor + centre) * scale))
                      for x, y in points]
            stroke_width = stroke_width * factor
        if wave_icon:
            inset = round((width - box_height) * scale / 2)
            points = [(x + inset, y) for x, y in points]
        pen.line(points, fill=colour, width=round(stroke_width * scale), joint="curve")
        radius = stroke_width * scale / 2
        for x, y in (points[0], points[-1]):
            pen.ellipse((x - radius, y - radius, x + radius, y + radius), fill=colour)

    if icon == "power":
        geometry = art['power']
        cx, cy = geometry['center']
        radius = geometry['radius']
        arc = [(cx + radius * math.cos(math.radians(a)), cy + radius * math.sin(math.radians(a)))
               for a in range(*geometry['arc'])]
        stroke(arc, geometry['stroke'])
        stroke(geometry['stem'], geometry['stroke'])
    elif icon == "close":
        # An X: two diagonals, each `half` (40% of the 48 px button height, in all) around the centre.
        geometry = art['close']
        cx, cy = geometry['center']
        half = geometry['half']
        stroke([(cx - half, cy - half), (cx + half, cy + half)], geometry['stroke'])
        stroke([(cx + half, cy - half), (cx - half, cy + half)], geometry['stroke'])
    elif icon == "trash":
        geometry = art['trash']
        stroke(geometry['lid'], geometry['stroke'])
        stroke(geometry['handle'], geometry['stroke'])
        stroke(geometry['body'], geometry['stroke'])
        for rib in geometry['ribs']:
            stroke(rib, geometry['stroke'])
    elif icon in ("move_left", "move_right"):
        geometry = art[icon]
        stroke(geometry['points'], geometry['stroke'])
    elif icon in ("fit", "expand"):
        # fit: the two edges of the plot and an arrow from one to the other, the view fits its content; expand: the four corners of the full editor.
        geometry = art[icon]
        for points in geometry['strokes']:
            stroke(points, geometry['stroke'])
    elif icon == "frame_map":   # a remap: a column of dots at the left, one at the right, the lines between them cross (frame 1 goes to 2, 2 to 1, 3 stays)
        geometry = art["map"]
        cx, cy = geometry["center"]
        dx, pitch, dot = geometry["half_width"], geometry["pitch"], geometry["dot"]
        rows = [(i - 1) * pitch for i in range(3)]
        for left, right in ((0, 1), (1, 0), (2, 2)):
            stroke([(cx - dx, cy + rows[left]), (cx + dx, cy + rows[right])], geometry["stroke"])
        for row in rows:
            for side in (-dx, dx):
                stroke([(cx + side, cy + row), (cx + side, cy + row)], dot)
    elif wave_icon:
        geometry = art["wave"]
        cx, cy = geometry["center"]
        stack = icon == "wave_stack"
        shape = geometry["stack" if stack else "single"]
        samples = geometry["samples"]
        profile = [(shape["width"] * (i / (samples - 1) - 0.5),
                    -shape["amplitude"] * math.sin(math.tau * geometry["cycles"] * i / (samples - 1)))
                   for i in range(samples)]
        offsets = (i - (shape["count"] - 1) / 2 for i in range(shape["count"])) if stack else (0,)
        for offset in offsets:
            x = cx + offset * shape.get("dx", 0)
            y = cy + offset * shape.get("dy", 0)
            stroke([(x + u, y + v) for u, v in profile], shape["stroke"])
    elif text:
        pen.text((image.width / 2, image.height / 2), text, font=font, fill=colour, anchor="mm")
    else:
        raise ValueError(icon)
    return image.resize((width, box_height), Image.Resampling.LANCZOS)


def in_slot(face, size, top=None, align="centre"):
    """The face in its touch cell; `top`: the distance of the face from the top of the cell (default centred); `align` "right": on the right edge of the cell."""
    if Image is None:
        raise RuntimeError("Pillow is required for in_slot")
    w, h = size
    if w < face.width or h < face.height:
        raise ValueError("Button exceeds its slot")
    image = Image.new("RGBA", size)
    image.alpha_composite(face, (w - face.width if align == "right" else (w - face.width) // 2, (h - face.height) // 2 if top is None else top))
    return image


def entry(name, kind, data, rect, remaps=(), gates=(), focus="Yes"):
    bounds = {
        "version": 2 if gates else 1,
        "acceptsHWFocus": focus,
        "showWhenDataModelInvalid": "Hide",
        "whenVisible": "Always",
        "boundsType": "Absolute",
        "bounds": " ".join(map(str, rect)),
    }
    if gates:
        bounds["additionalInvalidatingHandles"] = list(gates)
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": kind, "data": data},
        "handle remapping": {"version": 1, "map": [{"key": a, "value": b} for a, b in remaps]},
        "bounds": bounds,
    }


def button(name, rect, on, off=None, index=1, count=1, remaps=(), gates=()):
    return entry(
        name,
        "Button",
        {
            "version": 2,
            "onImage": on,
            "offImage": off or on,
            "buttonId": index,
            "numButtonsInGroup": count,
            "handleName": "Data",
            "gestureBehaviour": "Instant",
        },
        rect,
        remaps,
        gates,
    )


def action_face(variant, text, size, *, on=False, icon=None, stateful=False, top=None):
    """The face picture of an action cell of `size` (w, h): the look is the named variant of `button.skin_action_variants`.
    recipe "box": the button box of `height` (null: the 48 px face) with the text, as wide as the cell, or (`slot`) as wide as its text and centred in the cell (`fill`: as wide as the cell and centred in its height); with
    `on_look` "active" the on picture is the accent-filled box, with "alarm" its text is red. Recipes "text" and "led" use Active Text artwork.
    The LED face keeps the entire cell tappable."""
    look = _style_size("button.skin_action_variants")[variant]
    width, height = size
    if look["recipe"] in ("text", "led"):
        from components.native.active_text.active_text import render_active_text_art
        led = look["recipe"] == "led"
        face = render_active_text_art(text, on, width, height, font_size=look["font"],
                                      anchor=look.get("anchor", "mm"), dot=led)
        if led or look.get("hit"):
            hit = Image.new("RGBA", (width, height), _style_rgba("ink.black", HIT_ALPHA))
            hit.alpha_composite(face)
            return hit
        return face
    weight = "regular" if stateful and not on else "bold"   # a cell with an on and an off picture: off is Regular, on is Bold
    active = on and look.get("on_look") == "active"
    ink = {"look": "active", "colour": _style_color("radio.active.text")} if active else {}
    if on and look.get("on_look") == "alarm":
        ink = {"colour": _style_color("accent.red")}
    face = action_art(icon=icon, text=None if icon else text, height=look.get("height"),
                      width=None if look.get("slot") and not look.get("fill") else width, weight=weight, **ink)
    return in_slot(face, (width, height), top) if look.get("slot") else face


def action_pictures(row):
    """{state: (file name, picture)} of an action cell row, states "on" and "off" (one picture for both when the cell has one look). The one naming rule:
    `btn_<variant>_<text>_<w>x<h>[_on|_off].png`, the text in lower case with `_` for everything that is no letter or digit."""
    look = _style_size("button.skin_action_variants")[row["variant"]]
    size = tuple(row["size"][-2:])
    slug = lambda text: re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")
    top = _style_size("button.header_face_top") if row.get("header") else None   # a cell of the header line
    icon = row.get("icon", look.get("icon"))   # a variant can be an icon button (its look names the icon)
    stem = f"btn_{row['variant']}_{slug(icon or row['text'])}_{size[0]}x{size[1]}"
    if look["recipe"] == "box" and "on_look" not in look and "on_text" not in row:
        one = (f"{stem}.png", action_face(row["variant"], row["text"], size, icon=icon, top=top))
        return {"on": one, "off": one}
    return {"on": (f"{stem}_on.png", action_face(row["variant"], row.get("on_text", row["text"]), size, on=True, icon=icon, stateful=True, top=top)),
            "off": (f"{stem}_off.png", action_face(row["variant"], row["text"], size, icon=icon, stateful=True, top=top))}


def disabled_button_cell(enabled):
    """The disabled twin of a cell that is one Button, derived from the ENABLED definition: same place and handle; no action, no touch, no data wheel, no hardware focus; each
    picture is its `_disabled` twin (`style.dim_artwork` of the enabled picture, `write_disabled_pictures`)."""
    disabled = copy.deepcopy(enabled)
    disabled["actions"] = []
    disabled["ignoreMousePresses"] = disabled["disableCoarseDataWheel"] = True
    for part in disabled["componentsData"]:
        part["bounds"]["acceptsHWFocus"] = "No"
        data = part["componentData"]["data"]
        if part["componentData"]["type"] == "Label":
            continue
        for state in ("onImage", "offImage"):
            data[state] = data[state].replace(".png", "_disabled.png")
    return disabled


def write_pictures(skins_dir, pictures, *, disabled=False):
    """Saves the `{state: (file name, picture)}` pictures into `skins_dir`; `disabled`: their `_disabled` twins (`style.dim_artwork`)."""
    from components.style import dim_artwork, veil_artwork
    if not skins_dir:
        return
    for name, picture in pictures.values():
        if disabled == "veil":   # the off look of the Osc page: the page ground over the face (`style.veil_artwork`), clearly dimmer than the grey of `dim_artwork`
            veil_artwork(picture).save(Path(skins_dir) / name.replace(".png", "_disabled.png"))
        elif disabled:
            dim_artwork(picture).save(Path(skins_dir) / name.replace(".png", "_disabled.png"))
        else:
            picture.save(Path(skins_dir) / name)


def action_cell_definition(row, pictures=None):
    """One action cell of the skin (`button.skin_action_cells`, components/sizes.json): the whole `size` ([w, h] at the origin or a full [x, y, w, h] rect; `proportional`: the whole
    instance) is one Button (`name`) with the pictures of `action_pictures`, `button_id` of `button_count` (default 1 of 1), handle `handle` (default Data), hardware `focus`
    (default Yes) and `show` when the data model is invalid (default Hide). `passive` takes no touch and no data wheel (an indicator with the enabled look); `no_wheel` only no data
    wheel. No action of its own: the page's remap binds Data. A variant with `opens_list` is a list cell without a value (`style.list_open_actions`): its Button writes `ListOpen`, the cell is the focus stop."""
    clear = {"version": 1, "colour": "0", "image": ""}
    size = row["size"]
    pictures = pictures or action_pictures(row)
    rect = (0, 0, 1, 1) if row.get("proportional") else tuple(size) if len(size) == 4 else (0, 0) + tuple(size)
    child = button(row["name"], rect, pictures["on"][0], pictures["off"][0], row.get("button_id", 1), row.get("button_count", 1))
    child["componentData"]["data"]["handleName"] = row.get("handle", "Data")
    child["bounds"]["acceptsHWFocus"] = row.get("focus", "Yes")
    child["bounds"]["showWhenDataModelInvalid"] = row.get("show", "Hide")
    if row.get("proportional"):
        child["bounds"]["boundsType"] = "Proportional"
    passive = row.get("passive", False)
    opens_list = _style_size("button.skin_action_variants")[row["variant"]].get("opens_list")
    parts = [list_opener_button(name=row["name"], on=pictures["on"][0], off=pictures["off"][0]), focus_ring_part()] if opens_list else [child]
    return {"version": 2, "actions": list_open_actions() if opens_list else action_button_actions(), "backgroundData": {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)},
            "ignoreMousePresses": passive, "disableCoarseDataWheel": passive or row.get("no_wheel", False), "componentsData": parts}


def action_cells(skins_dir, file):
    """The action cells of `button.skin_action_cells` that live in skin/`file`: {definition key: definition}, the pictures drawn into `skins_dir`. A row holds the variant, the
    text, the size and the binding; `inactive` names the disabled twin (derived: `disabled_button_cell`)."""
    cells = {}
    for key, row in _style_size("button.skin_action_cells").items():
        if row["file"] != file:
            continue
        pictures = action_pictures(row)
        cells[key] = action_cell_definition(row, pictures)
        write_pictures(skins_dir, pictures)
        if row.get("inactive"):
            write_pictures(skins_dir, pictures, disabled=True)
            cells[row["inactive"]] = disabled_button_cell(cells[key])
    return cells


def skin_faces(skins_dir):
    """The button pictures of hand-placed skin parts (`button.skin_faces`: file name -> row), so that every colour variant draws them from its own tokens. A row holds `text` or `icon`,
    the `size` of the picture, the `height` token of the face (default 48), its `top` (default centred), its `align` ("right": on the right edge), the `colour` token, `active` (the lit look), `disabled` (`style.dim_artwork`) and
    `frames` ("off" / "on" per frame of a vertical film strip). No definition of its own."""
    from components.style import dim_artwork
    for name, row in _style_size("button.skin_faces").items():
        width, height = row["size"]
        faces = {}
        for lit in (False, True):
            look = {"look": "active", "colour": _style_color("radio.active.text")} if lit else {"colour": _style_color(row["colour"]) if "colour" in row else None}
            face = action_art(icon=row.get("icon"), text=row.get("text"), width=None if row.get("icon") else width, height=row.get("height"), **look)
            faces["on" if lit else "off"] = in_slot(face, (width, height), row.get("top"), row.get("align", "centre"))
        frames = row.get("frames", ["on" if row.get("active") else "off"])
        sheet = Image.new("RGBA", (width, height * len(frames)))
        for index, frame in enumerate(frames):
            sheet.paste(faces[frame], (0, index * height))
        (dim_artwork(sheet) if row.get("disabled") else sheet).save(Path(skins_dir) / name)
    return {}


def label_cell_definition(variant, skins_dir):
    """A cell that is its own tap target and shows the name of a handle (`button.skin_label_variants`): `list`: a list cell (`style.list_open_actions`), else a tap
    toggles Data; `face`: the empty button box under the label, with `fill_face` for a box that fills the slot (the instances then have the size of `face`) and `disabled_twin` for a read-only number box; `ground`: the host-filled colours (focussed, unfocussed); the label: `handle`, `font`,
    `colour` (a token), `justification`, `rect` (proportional); `no_wheel`: the data wheel does not reach the cell."""
    look = _style_size("button.skin_label_variants")[variant]
    grounds = [_style_argb(token) for token in look["ground"]] if "ground" in look else ["0", "0"]
    part = lambda name, kind, data, rect: {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data}, "handle remapping": {"version": 1, "map": []},
                                           "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Hide", "whenVisible": "Always", "boundsType": "Proportional", "bounds": rect}}
    image = ""
    if "face" in look:
        width, height = look["face"]
        size = {"width": width, "height": height} if look.get("fill_face") else {}
        if "box_height" in look:   # a lower box in the middle of the tap target
            size = {"width": width, "height": look["box_height"]}
        if look.get("header"):   # a cell of the header line
            size["top"] = _style_size("button.header_face_top")
        image = _store_action_face(skins_dir, (0, 0, width, height), text=" ", **size)
    style = {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Bold", "height": look["font"]}, "colour": _style_argb(look["colour"]),
             "justification": look["justification"], "case": "Original"}
    label = part("name", "Label", {"version": 1, "textStyle": style, "type": "Name", "handleName": look["handle"]}, look["rect"])
    parts = [label, focus_ring_part()]
    if look.get("list"):
        write_transparent_hit(skins_dir)
        parts.append(list_opener_button())
    return {"version": 2, "actions": list_open_actions() if look.get("list") else action_button_actions(touch=True),
            "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": grounds[0], "image": image}, "unfocussed": {"version": 1, "colour": grounds[1], "image": image}},
            "ignoreMousePresses": False, "disableCoarseDataWheel": look.get("no_wheel", False), "componentsData": parts}


def label_cells(skins_dir, file):
    """The label cells of `button.skin_label_cells` (key -> file, variant) that live in skin/`file`: {definition key: definition}."""
    from components.native.name_value.name_value import disabled_cell_definition, write_number_box
    cells = {}
    for key, row in _style_size("button.skin_label_cells").items():
        if row["file"] != file:
            continue
        cells[key] = label_cell_definition(row["variant"], skins_dir)
        look = _style_size("button.skin_label_variants")[row["variant"]]
        if look.get("disabled_twin"):
            inactive = disabled_cell_definition(cells[key])
            off = write_number_box(skins_dir, *look["face"], disabled=True)
            for state in ("focussed", "unfocussed"):
                inactive["backgroundData"][state]["image"] = off
            cells[key + "Inactive"] = inactive
    return cells


PZ_LAYOUT = COMPONENT_DIR.parents[2] / "shell-mpc/ui/pz_native_layout.h"
PZ_DRAFT = "pz_draft_tools.png"


def pz_page(skins_dir):
    """The native page of the PZ curve editor (`filterNativePzToolbar`): the window, BACK, RESET, DELETE POINT, APPLY, the title (alias Title) and the hint; the places are pz_native_layout.h.
    DELETE POINT and APPLY are one film strip of the draft state under two transparent Buttons (`nativeui::pz::Availability`: none, remove, both, apply): DELETE POINT is dimmed and
    APPLY is lit only while the plugin takes it. The instance maps Data, the four command aliases, Title, Draft and the two gates."""
    from components.native.tabs.tabs import _places
    from components.style import dim_artwork
    places = _places(PZ_LAYOUT.read_text(encoding="utf-8"))
    skins = Path(skins_dir)

    def face(text, place, lit=False):
        width = places[place][2]
        ink = {"look": "active", "colour": _style_color("radio.active.text")} if lit else {}
        return action_art(text=text, width=width, height=40, **ink)

    def save(name, image):
        image.save(skins / name)
        return name

    scale = _style_size("button.art")["scale"]
    width, height = places["Window"][2:]
    window, _ = gradient_face((width * scale, height * scale), inset=0, radius=_style_size("theme.neon")["rBlock"] * scale, frame=scale, span={"start": 0.0, "end": 1.0},
                              fill=(_style_rgb("theme.neon.panel0"), _style_rgb("theme.neon.panel1")), line=(_style_rgb("theme.neon.keyline"),) * 2)
    window_name = save(f"pz_window_{width}x{height}.png", window.resize((width, height), Image.Resampling.LANCZOS))

    remove, apply_, strip = places["Remove"], places["Apply"], places["Draft"]
    delete_on, delete_off = face("DELETE POINT", "Remove"), dim_artwork(face("DELETE POINT", "Remove"))
    apply_on, apply_off = face("APPLY", "Apply", lit=True), dim_artwork(face("APPLY", "Apply"))
    states = Image.new("RGBA", (strip[2], strip[3] * 4))
    for frame, (first, second) in enumerate(((delete_off, apply_off), (delete_on, apply_off), (delete_on, apply_on), (delete_off, apply_on))):
        states.alpha_composite(first, (remove[0] - strip[0], frame * strip[3]))
        states.alpha_composite(second, (apply_[0] - strip[0], frame * strip[3]))
    save(PZ_DRAFT, states)
    write_transparent_hit(skins_dir)

    def part(name, kind, data, place, remap=(), focus="No"):
        return entry(name, kind, data, places[place], remap, focus=focus)

    def gated(cell, gate):
        cell["bounds"].update(version=2, additionalInvalidatingHandles=[gate])
        return cell

    def image(name, file, place, handle=None, frames=1):
        data = {"version": 2, "imageType": "FilmStrip", "image": file, "colour": "0", "numFrames": frames, "handleName": "Data"} if handle else {"version": 2, "imageType": "Regular", "image": file, "colour": "0"}
        return part(name, "Image", data, place, [("Data", handle)] if handle else ())

    def command(name, file, place, handle):
        data = button(name, (0, 0, 1, 1), file)["componentData"]["data"]
        return part(f"Filter Native PZ {name}", "Button", data, place, [("Data", handle)], "Yes")

    def label(name, kind, text, font, colour, justification, place, remap=()):
        style = {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Bold", "height": host_font_height(_style_size(font))}, "colour": _style_argb(colour),
                 "justification": justification, "case": "Original"}
        data = {"version": 1, "textStyle": style, "type": kind, "handleName": "Data"}
        if text:
            data["text"] = text
        return part(f"Filter Native PZ {name}", "Label", data, place, remap)

    def picture(text, place):
        x, y, w, h = places[place]
        slot = Image.new("RGBA", (w, h))
        slot.alpha_composite(face(text, place), (0, _style_size("button.header_face_top")))
        return save(f"pz_{text.lower()}.png", slot)

    parts = [image("Filter Native PZ window", window_name, "Window"),
             image("Filter Native PZ draft state", PZ_DRAFT, "Draft", "Draft", 4),
             command("Back", picture("BACK", "Back"), "Back", "Back"),
             command("Reset", picture("RESET", "Reset"), "Reset", "Reset"),
             gated(command("Delete Point", TRANSPARENT_HIT, "Remove", "Delete"), "DeleteGate"),
             gated(command("Apply", TRANSPARENT_HIT, "Apply", "Apply"), "ApplyGate"),
             label("Title", "Value", None, "font.page_title", "theme.neon.text", "left verticallyCentred", "Title", [("Data", "Title")]),
             label("Hint", "Text", "TAP TO ADD A POINT", "font.body", "theme.neon.textDim", "horizontallyCentred verticallyCentred", "Hint")]
    clear = {"version": 1, "colour": "0", "image": ""}
    return {"filterNativePzToolbar": {"version": 2, "componentsData": parts, "actions": [], "ignoreMousePresses": True, "disableCoarseDataWheel": True,
                                      "backgroundData": {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)}}}


def joined_radio_pictures(row, icons):
    """Two icon segments share one rounded button frame and a centre rule."""
    if len(icons) != 2 or not all(icons):
        raise ValueError("A joined radio needs two icons")
    width, height = row["size"]
    art = _style_size("button.art")
    scale = art["scale"]
    metrics = _style_size(f"button.size.{height}")
    size = (2 * width * scale, height * scale)
    radius = metrics["radius"] * scale
    frame = art["outline"] * scale
    base, _ = shaded_box(size, radius=radius, frame=frame)
    selected, _ = shaded_box(size, radius=radius, frame=frame, active=True)
    plates = [face.resize((2 * width, height), Image.Resampling.LANCZOS) for face in (base, selected)]
    items = []
    for index, (label, icon) in enumerate(zip(row["texts"], icons)):
        x = index * width
        images = {}
        for active, plate in enumerate(plates):
            face = plate.crop((x, 0, x + width, height))
            if index:
                ImageDraw.Draw(face).line((0, art["outline"], 0, height - 1 - art["outline"]),
                                          fill=_style_color("button.border"), width=art["outline"])
            colour = _style_color("radio.active.text") if active else _style_color("text.icon")
            face.alpha_composite(action_art(icon=icon, width=width, height=height, colour=colour, look="ghost"))
            state = "on" if active else "off"
            images[state] = (f"btn_radio_joined_{icon}_{width}x{height}_{state}.png", face)
        items.append((label, images))
    return items


def radio_row_pictures(row):
    """Pairs each native button label with its art, optionally using an icon for the face."""
    icons = row.get("icons", [None] * len(row["texts"]))
    if len(icons) != len(row["texts"]):
        raise ValueError("Radio row needs one icon per label")
    led_layout = row.get("led_layout")
    if led_layout is not None and (led_layout not in ("vertical", "vertical_large", "text_row") or any(icons) or row.get("joined")):
        raise ValueError("LED radio groups need a vertical layout, or text_row, and text labels")
    if row.get("joined"):
        return joined_radio_pictures(row, icons)
    variant = f"radio_led_{led_layout}" if led_layout else "radio_tall" if row.get("tall") else "radio"
    return [(label, action_pictures({"variant": variant, "text": label, "size": row["size"], "icon": icon}))
            for label, icon in zip(row["texts"], icons)]


def radio_row_layout(row, height):
    """The (x, y) position of each option in a native radio group."""
    width, _ = row["size"]
    count = len(row["texts"])
    led_layout = row.get("led_layout")
    if led_layout == "text_row":   # the names side by side, no dot and no frame: the 40 px header of a panel
        gap, columns = 0, count
    elif led_layout:
        gap_key = "large_led_gap" if led_layout == "vertical_large" else "led_gap"
        gap = _style_size("button.skin_radio_row")[gap_key]
        columns = row.get("columns", 1)
    else:
        gap = 0 if row.get("joined") else _style_size("button.skin_radio_row")["gap"]
        columns = row.get("columns", count)
    return [(column * (width + gap), line * (height + gap))
            for line, column in (divmod(index, columns) for index in range(count))]


def radio_row_definition(row, *, hit_height=None):
    """One native Button per option. Its index is the button id, on the shared Data handle.
    The optional hit twin keeps the same ids and uses transparent hit faces at `hit_height`."""
    clear = {"version": 1, "colour": "0", "image": ""}
    width, height = row["size"]
    height = hit_height or height
    pictures_by_option = radio_row_pictures(row)
    count = len(pictures_by_option)
    positions = radio_row_layout(row, height)
    parts = []
    top = 0
    if row.get("caption"):
        from components.native.selector.selector import cell_caption
        spec = _style_size("selector.skin_list_variants")[row["caption"]]["caption"]
        top = spec["box"]
        parts.append(cell_caption(spec, width, (0, 0, width, top)))
    for index, ((text, pictures), (x, y)) in enumerate(zip(pictures_by_option, positions)):
        on, off = (TRANSPARENT_HIT, TRANSPARENT_HIT) if hit_height else (pictures["on"][0], pictures["off"][0])
        parts.append(button(text, (x, top + y, width, height), on, off, index, count))
    return {"version": 2, "actions": action_button_actions(), "backgroundData": {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)},
            "ignoreMousePresses": row.get("pass_through", False), "disableCoarseDataWheel": False, "componentsData": parts}


def switch_row_pictures(row):
    """The pictures of a `switches` row: the text switches of `active_text.skin_cells`."""
    from components.native.active_text.active_text import active_text_cell_pictures
    width, height = row["size"]
    return [(text, active_text_cell_pictures(f"active_text_{text.lower()}_{width}x{height}", text, row["size"])) for text in row["texts"]]


def switch_row_definition(row):
    """Text switches one under the other of which at most one is on: the value 0 = all off, n = the switch n. Every switch has one button per value, so exactly one takes the tap:
    the lit one writes 0, the others n. The caller maps `Selected<value>` to the gate of the value on the parameter of Data."""
    clear = {"version": 1, "colour": "0", "image": ""}
    width, height = row["size"]
    steps = len(row["texts"]) + 1
    parts = []
    for index, (text, pictures) in enumerate(switch_row_pictures(row)):
        for value in range(steps):
            lit = value == index + 1
            parts.append(button(f"{text} {value}", (0, index * height, width, height), pictures["on" if lit else "off"][0], None, 0 if lit else index + 1, steps, gates=(f"Selected{value}",)))
    return {"version": 2, "actions": action_button_actions(), "backgroundData": {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)},
            "ignoreMousePresses": row.get("pass_through", False), "disableCoarseDataWheel": False, "componentsData": parts}


def disabled_radio_cell(enabled):
    """Only images and captions. Ignoring the parent does not block a native child button."""
    from components.native.active_text.active_text import state_images
    cell = disabled_button_cell(enabled)
    parts = []
    for part in cell["componentsData"]:
        c = part["componentData"]
        if c["type"] == "Label":
            parts.append(part)
            continue
        data = c["data"]
        # The dim on face has a transparent background. Select exactly one face per option.
        for selected in range(data["numButtonsInGroup"]):
            state = "on" if selected == data["buttonId"] else "off"
            parts.extend(state_images(part, f'{c["name"]} {selected} ', {state: [f"Selected{selected}"]}))
    cell["componentsData"] = parts
    return cell


def radio_rows(skins_dir, file):
    """The radio rows of `button.skin_radio_rows` that live in skin/`file`: {definition key: definition}, the pictures drawn into `skins_dir`. A row holds `file`, the `texts`,
    the `size` of one button, `tall` (the 40 px face), optionally `columns` to wrap the group or `led_layout` to choose a vertical or horizontal LED group,
    `switches` = a column of text switches (`switch_row_definition`), `hit_twin` = {name, height} to derive transparent hit buttons over the same positions, and `disabled_twin` = the name of the dimmed copy without touch (shown while the group does not apply)."""
    cells = {}
    for key, row in _style_size("button.skin_radio_rows").items():
        if row["file"] != file:
            continue
        if row.get("switches"):
            for _, pictures in switch_row_pictures(row):
                write_pictures(skins_dir, pictures)
            cells[key] = switch_row_definition(row)
            continue
        cells[key] = radio_row_definition(row)
        for _, pictures in radio_row_pictures(row):
            write_pictures(skins_dir, pictures)
        if row.get("hit_twin"):
            write_transparent_hit(skins_dir)
            cells[row["hit_twin"]["name"]] = radio_row_definition(row, hit_height=row["hit_twin"]["height"])
        if row.get("disabled_twin"):
            cells[row["disabled_twin"]] = disabled_radio_cell(cells[key])
            for _, pictures in radio_row_pictures(row):
                write_pictures(skins_dir, pictures, disabled="veil")
    return cells


def _store_action_face(ctx, rect, *, icon=None, text=None, width=None, colour=None, height=None, look=None, accent=None, top=None):
    ink = {} if colour is None else {"colour": colour}
    image = in_slot(action_art(icon=icon, text=text, width=width, height=height, look=look, accent=accent, **ink), tuple(rect[2:]), top)
    digest = hashlib.sha256(str(image.size).encode() + image.tobytes()).hexdigest()[:20]
    filename = f"native_action_{digest}.png"
    skins_dir = getattr(ctx, "skins_dir", ctx)
    image.save(Path(skins_dir) / filename)
    return filename


def action_button(ctx, name, rect, action, *, icon=None, text=None, width=None, gates=(), colour=None, height=None, look=None, accent=None):
    """Bind one immediate MPC action to a centered icon or label."""
    if not action:
        raise ValueError("An action handle is required")
    filename = _store_action_face(ctx, rect, icon=icon, text=text, width=width, colour=colour, height=height, look=look, accent=accent)
    remaps = () if action == "Data" else (("Data", action),)
    return button(name, rect, filename, remaps=remaps, gates=gates)


# -------------------------------------------------------------------------
# FilterPower variant API
# -------------------------------------------------------------------------



def text_face(label, size, *, geometry, surface, border, text, gradient=False, accent=None):
    """Token-configured native action face for compact fixed-layout toolbars.

    gradient: draws the shared shaded button gradient (button.gradient.*) instead of the flat surface/border tokens;
    `accent` (a colour token) then overrides the gradient keyline, e.g. the active route button. Disabled faces pass
    gradient=False and stay flat grey."""
    metrics = _style_size(geometry)
    width, height = size
    if gradient:
        scale = _style_size("sampling.standard")
        image, pen = shaded_box(
            (width * scale, height * scale), inset=scale // 2,
            radius=metrics["radius"] * scale, frame=scale, accent=accent)
        image = image.resize(size, Image.Resampling.LANCZOS)
        pen = ImageDraw.Draw(image)
    else:
        image = Image.new("RGBA", size)
        pen = ImageDraw.Draw(image)
        pen.rounded_rectangle((metrics["inset"], metrics["inset"],
                               width - metrics["end_inset"], height - metrics["end_inset"]),
                              radius=metrics["radius"], fill=_style_color(surface),
                              outline=_style_color(border), width=metrics["stroke"])
    font = bold(metrics["font"])
    if font is None:
        raise FileNotFoundError(f"Font file not found: {FONT_FILE}")
    pen.text((width / 2, height / 2), label, anchor="mm", font=font,
             fill=_style_color(text))
    return image


SAMPLE_KEYS = {"id", "file", "alt", "caption", "height", "text", "state"}
SAMPLE_STATES = ("enabled", "disabled")


def render_sample(sample):
    """One catalogue picture: the text button in the shaded look at its height token; disabled = dim_artwork of it."""
    from components.style import dim_artwork
    height = sample["height"] if isinstance(sample["height"], int) else _style_size(sample["height"])
    face = action_art(text=sample["text"], height=height, look="shaded")
    return dim_artwork(face) if sample["state"] == "disabled" else face


def button_samples(entry):
    """The samples of a catalogue "button" entry, validated: id, file, alt, caption, height (a height token), text, state."""
    if not isinstance(entry, dict) or set(entry) != {"samples"} or not entry["samples"]:
        raise ValueError("button entry needs a nonempty samples list")
    for item in entry["samples"]:
        if set(item) != SAMPLE_KEYS or item["state"] not in SAMPLE_STATES:
            raise ValueError(f"button sample needs exactly {sorted(SAMPLE_KEYS)}, state in {SAMPLE_STATES}")
        _style_size(f"button.size.{_style_size(item['height'])}")
    if len({i["id"] for i in entry["samples"]}) != len(entry["samples"]):
        raise ValueError("button sample ids must be unique")
    return entry["samples"]


def catalog_sections(entry):
    return [{"heading": "One sample per size (old look: gradient fill, lighter blue keyline)", "images": [
        {"presentation": "sample", "file": i["file"], "alt": i["alt"], "caption": i["caption"]}
        for i in button_samples(entry)]}]


def render_radio_sample(row):
    """Show the two states of an icon radio row using the package faces."""
    items = radio_row_pictures(row)
    width, height = items[0][1]["on"][1].size
    gap = _style_size("button.skin_radio_row")["gap"]
    pitch = width if row.get("joined") else width + gap
    sample = Image.new("RGBA", ((len(items) - 1) * pitch + width, len(items) * (height + gap) - gap))
    for active in range(len(items)):
        for index, (_, pictures) in enumerate(items):
            face = pictures["on" if index == active else "off"][1]
            sample.alpha_composite(face, (index * pitch, active * (height + gap)))
    return sample


def render_button_catalog(catalog_path=COMPONENT_DIR / "catalog.json", output_dir=IMG_DIR):
    """Render every sample declared in button/catalog.json directly into button/img/."""
    metadata = json.loads(Path(catalog_path).read_text(encoding="utf-8"))
    out = Path(output_dir)
    for stale in out.glob("*.png"):
        stale.unlink()
    out.mkdir(parents=True, exist_ok=True)
    written = []
    for sample in button_samples(metadata["button"]):
        target = out / sample["file"]
        render_sample(sample).save(target)
        written.append(target)
    for name, row in _style_size("button.skin_radio_rows").items():
        if row.get("icons"):
            target = out / f"{name}.png"
            render_radio_sample(row).save(target)
            written.append(target)
    for layout in ("vertical", "vertical_large"):
        row = {"texts": ["Option 1", "Option 2", "Option 3"], "led_layout": layout,
               "size": _style_size(f"button.radio_led_size.{layout}")}
        width, height = row["size"]
        positions = radio_row_layout(row, height)
        last_x, last_y = positions[-1]
        preview = Image.new("RGBA", (last_x + width, last_y + height), _style_rgba("catalog.card"))
        for index, ((_, pictures), position) in enumerate(zip(radio_row_pictures(row), positions)):
            preview.alpha_composite(pictures["on" if index == 0 else "off"][1], position)
        target = out / f"radio-led-{layout.replace('_', '-')}.png"
        preview.save(target)
        written.append(target)
    return tuple(written)


__all__ = [
    "FONT_FILE",
    "IMG_DIR",
    "TRANSPARENT_HIT",
    "STATE_HIT",
    "LOOKS",
    "SAMPLE_KEYS",
    "SAMPLE_STATES",
    "write_transparent_hit",
    "gradient_face",
    "shaded_box",
    "bold",
    "action_art",
    "in_slot",
    "entry",
    "button",
    "action_button",
    "text_face",
    "render_sample",
    "button_samples",
    "catalog_sections",
    "render_button_catalog",
]


if __name__ == "__main__":
    render_button_catalog()
