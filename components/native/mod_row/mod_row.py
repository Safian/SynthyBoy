# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Reusable host-native MPC ModRow compound component and definitions.

Faithfully preserves our authentic dark blue / white / cyan aesthetic
from the original Mod page:
- Slim bipolar horizontal amount bar with center zero tick, center-origin fill, and signed readout
- Full 56px input rectangle for native Slider (touch target >= 56px)
- Source and destination dropdown selectors with subtle chevron
- Compact UNI/BI polarity and ON/OFF route state toggles
- Dedicated MORE action button
- Arrow separator between source and target
- Shared JSON compound row definition factory with independent handle bindings per row instance
"""

from pathlib import Path

from components.style import (
    argb as _style_argb,
    native_color as _style_native_color,
    color as _style_color,
    dim_artwork,
    control_look as _control_look,
    size as _style_size,
)
from components.native.level.level import synthyboy_dial_data as level_dial_data
from components.native.pan.pan import synthyboy_dial_data as pan_dial_data
from components.native.selector.selector import dropdown_definition, render_dropdown_face, save_png_filter0
from components.native.button.button import action_art, button as native_button, entry as _entry, in_slot

try:
    from PIL import Image, ImageColor, ImageDraw, ImageFont
except ImportError:
    Image = ImageDraw = ImageFont = None

IMG_DIR = Path(__file__).resolve().parent / "img"

# Style semantic dimensions
ROW_HEIGHT = _style_size("mod_row.height")
ROW_FULLWIDTH = _style_size("mod_row.fullwidth")
SOURCE_WIDTH = _style_size("mod_row.source_width")
ARROW_WIDTH = _style_size("mod_row.arrow_width")
TARGET_WIDTH = _style_size("mod_row.target_width")
AMOUNT_WIDTH_NORMAL = _style_size("mod_row.amount_width_normal")
AMOUNT_WIDTH_SCROLL = _style_size("mod_row.amount_width_scroll")
TRACK_HEIGHT = _style_size("mod_row.track_height")
POLARITY_WIDTH = _style_size("mod_row.polarity_width")
ROUTE_WIDTH = _style_size("mod_row.route_width")
MORE_WIDTH = _style_size("mod_row.more_width")
READOUT_WIDTH = _style_size("mod_row.readout_width")
LIVE_SIZE = _style_size("mod_row.live.size")   # the passive live modulation dot
LIVE_GAP = _style_size("mod_row.live.gap")
LIVE_ON_IMAGE = f"mod_live_on_{LIVE_SIZE}.png"
LIVE_OFF_IMAGE = f"mod_live_off_{LIVE_SIZE}.png"

ROW_FIELDS_NORMAL = [
    ("AMOUNT", "bar", (452, 0, AMOUNT_WIDTH_NORMAL, ROW_HEIGHT)),
    ("POLARITY", "toggle", (966, 0, POLARITY_WIDTH, ROW_HEIGHT)),
    ("ROUTE", "toggle", (1044, 0, ROUTE_WIDTH, ROW_HEIGHT)),
    ("SOURCE", "list", (0, 0, SOURCE_WIDTH, ROW_HEIGHT)),
    ("TARGET", "list", (202, 0, TARGET_WIDTH, ROW_HEIGHT)),
    ("MORE", "action", (1122, 0, MORE_WIDTH, ROW_HEIGHT)),
]

ROW_FIELDS_SCROLL = [
    ("AMOUNT", "bar", (452, 0, AMOUNT_WIDTH_SCROLL, ROW_HEIGHT)),
    ("POLARITY", "toggle", (922, 0, POLARITY_WIDTH, ROW_HEIGHT)),
    ("ROUTE", "toggle", (1000, 0, ROUTE_WIDTH, ROW_HEIGHT)),
    ("SOURCE", "list", (0, 0, SOURCE_WIDTH, ROW_HEIGHT)),
    ("TARGET", "list", (202, 0, TARGET_WIDTH, ROW_HEIGHT)),
    ("MORE", "action", (1078, 0, MORE_WIDTH, ROW_HEIGHT)),
]


def semibold(font_size):
    from components.style import shared_font_path
    font_file = shared_font_path()
    if ImageFont is None or not font_file.is_file():
        return None
    return ImageFont.truetype(str(font_file), int(round(font_size)))


def _label_entry(kind, bounds_rect, justification="horizontallyCentred verticallyCentred", font_size=_style_size("mod_row.font.label")):
    from components.native.name_value.name_value import _label_component
    name_mode = kind == "Name"
    label = _label_component(kind.lower(), kind, "Caption" if name_mode else "Data", bounds_rect,
                             font_size, _style_argb("mod_row.text_label" if name_mode else "mod_row.text_value"),
                             justification)
    label["bounds"]["showWhenDataModelInvalid"] = "Hide"
    return label


def _button_surface_token():
    """The flat toggle cell colour: the shared button gradient's top colour in the shaded control look."""
    return "button.gradient.top" if _control_look() == "shaded" else "mod_row.button_surface"


def caption_alias(caption):
    """The plain alias a row definition binds a cell's Caption to (`CapAmount`, `CapEdit` for MORE); the instance maps it to
    `WithName[<caption>]/Parameter N` (a modifier is never written inside a definition)."""
    return "CapEdit" if caption == "MORE" else f"Cap{caption.title()}"


LIST_OVERLAY = "nativeListOverlay"
ACTION_EDIT_IMAGE = "mod_action_edit.png"


def action_face(text, width, height=ROW_HEIGHT):
    """The picture of a row action button: `text` on the shared Button face, in the row's value colour."""
    return in_slot(action_art(text=text, width=width, colour=_style_color("mod_row.text_value")), (width, height))


def write_action_face(directory, filename, width, height):
    """Write the MORE/EDIT face the `modNative_action_76x56` cell shows (the text of `filename` is EDIT)."""
    Path(directory).mkdir(parents=True, exist_ok=True)
    action_face("EDIT", width, height).save(Path(directory) / filename)


def build_cell_definition(kind, width, height, *, image_name=None, skins_dir=None):
    """Factory for standard cell definitions used within a ModRow.
    
    Ensures all interactive components have a touch hitbox of at least 56px.
    """
    actions = []
    bg_unfocussed = {"version": 1, "colour": _style_argb(_button_surface_token()), "image": image_name or ""}
    bg_focussed = {"version": 1, "colour": _style_argb("mod_row.focus"), "image": image_name or ""}

    if kind == "bar":
        left, bar_w = amount_track_geometry(width)
        track_img = image_name or f"mod_slider_track_{bar_w}x{height}.png"
        revealed_img = f"mod_slider_revealed_{bar_w}x{height}.png"
        thumb_img = f"mod_slider_thumb_{height}.png"
        panel = f"mod_amount_{width}x{height}.png"
        if skins_dir is not None:
            write_amount_assets(skins_dir, width, height)

        slider_data = {
            "version": 4,
            "sliderType": "TrackAndThumb",
            "direction": "Horizontal",
            "thumbImage": thumb_img,
            "revealedImage": revealed_img,
            "thumbTrackVisible": False,
            "revealType": "Bipolar",
            "backgroundColour": _style_native_color("transparent"),
            "outlineColour": _style_native_color("transparent"),
            "valueColour": _style_argb("mod_row.amount_fill"),
            "isBipolar": True,
            "handleName": "Data",
        }
        track_bg = _entry(
            "track_bg",
            "Image",
            {"version": 2, "imageType": "Regular", "colour": _style_native_color("transparent"), "image": track_img},
            (left, 0, bar_w, height),
            focus="No",
        )
        control = _entry("amount", "Slider", slider_data, (left, 0, bar_w, height), focus="Yes")
        readout = _label_entry(
            "Value",
            (width - READOUT_WIDTH, 0, READOUT_WIDTH - _style_size("mod_row.amount.readout_inset"), height),
            justification="right verticallyCentred",
            font_size=_style_size("font.snapped_height")["mod_row.amount"],
        )
        children = [track_bg, control, readout]
        bg_unfocussed = {"version": 1, "colour": _style_native_color("transparent"), "image": panel}
        bg_focussed = dict(bg_unfocussed, colour=_style_argb("mod_row.focus"))

    elif kind == "toggle":
        toggle_img = image_name or f"mod_toggle_{width}x{height}.png"
        if skins_dir is not None:
            Path(skins_dir).mkdir(parents=True, exist_ok=True)
            in_slot(action_art(text=" ", width=width), (width, height)).save(Path(skins_dir) / toggle_img)
        bg_unfocussed = {"version": 1, "colour": _style_native_color("transparent"), "image": toggle_img}
        bg_focussed = {"version": 1, "colour": _style_argb("mod_row.focus"), "image": toggle_img}
        if width > _style_size("mod_row.build_cell_definition.split_threshold"):
            name_w = int(width * 0.55)
            val_w = width - name_w
            name_lbl = _label_entry("Name", (_style_size("mod_row.build_cell_definition.double_padding"), 0, name_w - _style_size("mod_row.build_cell_definition.double_padding"), height), justification="left verticallyCentred")
            val_lbl = _label_entry("Value", (name_w, 0, val_w - _style_size("mod_row.build_cell_definition.double_padding"), height), justification="right verticallyCentred")
            children = [name_lbl, val_lbl]
        else:
            children = [_label_entry("Value", (0, 0, width, height), font_size=_style_size("mod_row.font.value"))]
        actions = [
            {"version": 1, "onAction": trigger, "handler": "Toggle Switch", "handleName": "Data", "additionalData": ""}
            for trigger in ("Mouse Down", "Enter Pressed")
        ]

    elif kind in ("list", "group"):
        # Toggle Switch on Data first, then Show Overlay: the toggle is what lets ModUi::openList fill the rows, without it the list opens empty (9d9fa2e8b, 42b4c8770)
        actions = [
            {"version": 1, "onAction": trigger, "handler": "Toggle Switch", "handleName": "Data", "additionalData": ""}
            for trigger in ("Mouse Down", "Enter Pressed")
        ] + [
            {"version": 1, "onAction": trigger, "handler": "Show Overlay", "handleName": "Data", "additionalData": LIST_OVERLAY}
            for trigger in ("Mouse Down", "Enter Pressed")
        ]

        definition = dropdown_definition(width, height, actions=actions, skins_dir=skins_dir)
        definition["disableCoarseDataWheel"] = True
        return definition

    elif kind == "action":
        # Action button (e.g. MORE). With an image_name the face is that picture (text baked in, the shared Button look) and the
        # cell holds no label; without one the cell draws a flat Name label.
        if image_name:
            if skins_dir is not None:
                write_action_face(skins_dir, image_name, width, height)
            children = []
            bg_unfocussed = {"version": 1, "colour": _style_native_color("transparent"), "image": image_name}
            bg_focussed = {"version": 1, "colour": _style_argb("mod_row.focus"), "image": image_name}
        else:
            children = [_label_entry("Name", (0, 0, width, height), font_size=_style_size("mod_row.font.label"))]
        actions = [
            {"version": 1, "onAction": trigger, "handler": "Toggle Switch", "handleName": "Data", "additionalData": ""}
            for trigger in ("Mouse Down", "Enter Pressed")
        ]

    else:
        children = [_label_entry("Value", (0, 0, width, height))]

    return {
        "version": 2,
        "actions": actions,
        "backgroundData": {"version": 1, "focussed": bg_focussed, "unfocussed": bg_unfocussed},
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": kind in ("action", "list", "group"),
        "componentsData": children,
    }


def build_mod_row_definition(skins_dir=None, *, layout="normal", row_type=None):
    """Build canonical host-native ModRow compound component definition.
    
    Contains all 6 interactive controls: AMOUNT, POLARITY, ROUTE, SOURCE, TARGET, MORE.
    Each control has >= 56px height touch hitbox.
    """
    fields = ROW_FIELDS_SCROLL if layout == "scroll" else ROW_FIELDS_NORMAL
    children = []
    for caption, kind, rect in fields:
        w, h = rect[2], rect[3]
        cell_def_name = f"modNative_{kind}_{w}x{h}"
        children.append(
            _entry(
                caption,
                cell_def_name,
                {"version": 1, "handleName": "Data"},
                rect,
                [("Data", caption), ("Caption", caption_alias(caption))],
                focus="Yes",
            )
        )
    # read-only live modulation dot, a passive Indicator right of the MORE cell (no focus, no touch)
    more_right = max(rect[0] + rect[2] for _, _, rect in fields)
    children.append(
        _entry(
            "live",
            "Indicator",
            {"version": 1, "onImage": LIVE_ON_IMAGE, "offImage": LIVE_OFF_IMAGE, "indicatorId": 1, "numIndicatorsInGroup": 2, "handleName": "Data"},
            (more_right + LIVE_GAP, (ROW_HEIGHT - LIVE_SIZE) // 2, LIVE_SIZE, LIVE_SIZE),
            [("Data", "Live")],
            focus="No",
        )
    )
    clear = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}
    return {
        "version": 2,
        "actions": [],
        "ignoreMousePresses": True,
        "disableCoarseDataWheel": False,
        "backgroundData": {"version": 1, "focussed": clear, "unfocussed": clear},
        "componentsData": children,
    }


def skin_cells(skins_dir, file):
    """The further cells of `mod_row.skin_cells` (components/sizes.json) that live in skin/`file`: {definition key: definition}; one row = kind (bar / toggle / list) and width.
    `actions_twice` keeps a difference of today's skin: `modNative_toggle_227x56` lists its action pair twice (its siblings once)."""
    cells = {}
    for key, row in _style_size("mod_row.skin_cells").items():
        if row["file"] == file:
            cells[key] = build_cell_definition(row["kind"], row["width"], ROW_HEIGHT, skins_dir=skins_dir)
            if row.get("actions_twice"):
                cells[key]["actions"] = cells[key]["actions"] * 2
    return cells


def build_mod_row_definitions(skins_dir=None):
    """Export all localComponentDefinitions required by ModRow compounds."""
    defs = {}
    # 1. Base cell definitions
    for w in (AMOUNT_WIDTH_NORMAL, AMOUNT_WIDTH_SCROLL):
        defs[f"modNative_bar_{w}x56"] = build_cell_definition("bar", w, ROW_HEIGHT, skins_dir=skins_dir)
    defs["modNative_toggle_72x56"] = build_cell_definition("toggle", POLARITY_WIDTH, ROW_HEIGHT, skins_dir=skins_dir)
    defs["modNative_list_176x56"] = build_cell_definition("list", SOURCE_WIDTH, ROW_HEIGHT, skins_dir=skins_dir)
    defs["modNative_list_244x56"] = build_cell_definition("list", TARGET_WIDTH, ROW_HEIGHT, skins_dir=skins_dir)
    defs["modNative_action_76x56"] = build_cell_definition("action", MORE_WIDTH, ROW_HEIGHT, image_name=ACTION_EDIT_IMAGE, skins_dir=skins_dir)

    # 2. Compound row definitions
    row_normal = build_mod_row_definition(skins_dir, layout="normal")
    row_scroll = build_mod_row_definition(skins_dir, layout="scroll")
    for row in (row_normal, row_scroll):
        border = _entry("Slot Border", "masterNativeBlockKeyline", {"version": 1, "handleName": "Data"}, tuple(_style_size("mod_row.slot_border")), focus="No")
        border["bounds"]["showWhenDataModelInvalid"] = "Show"   # a1fe936b7
        row["componentsData"].append(border)
    defs["modNativeRowNormal"] = row_normal
    defs["modNativeRowScroll"] = row_scroll
    return defs


def build_mod_row_instance(
    name,
    row_idx,
    rect,
    *,
    row_type="modNativeRowNormal",
    slot_handle=None,
    amount_handle=None,
    polarity_handle=None,
    route_handle=None,
    source_handle=None,
    target_handle=None,
    more_handle=None,
    edit_handle=None,
    live_handle=None,
    gates=(),
    caption=None,
):
    """Instantiate a single ModRow with independent handle bindings."""
    slot = f"Parameter {slot_handle}" if isinstance(slot_handle, int) else (slot_handle or f"Slot {row_idx + 1}")
    bindings = [
        ("Data", slot),
        ("Caption", f"WithName[{caption}]/{slot}" if caption else slot),
    ]
    caps = []
    if amount_handle is not None:
        amt = f"Parameter {amount_handle}" if isinstance(amount_handle, int) else amount_handle
        bindings.extend([("AMOUNT", amt), ("Amount", amt)])
        caps.append((caption_alias("AMOUNT"), f"WithName[AMOUNT]/{amt}"))
    if polarity_handle is not None:
        pol = f"Parameter {polarity_handle}" if isinstance(polarity_handle, int) else polarity_handle
        bindings.extend([("POLARITY", pol), ("Polarity", pol)])
        caps.append((caption_alias("POLARITY"), f"WithName[POLARITY]/{pol}"))
    if route_handle is not None:
        rt = f"Parameter {route_handle}" if isinstance(route_handle, int) else route_handle
        bindings.extend([("ROUTE", rt), ("Route", rt), ("Bypass", rt)])
        caps.append((caption_alias("ROUTE"), f"WithName[ROUTE]/{rt}"))
    if source_handle is not None:
        src = f"Parameter {source_handle}" if isinstance(source_handle, int) else source_handle
        bindings.extend([("SOURCE", src), ("Source", src)])
        caps.append((caption_alias("SOURCE"), f"WithName[SOURCE]/{src}"))
    if target_handle is not None:
        dst = f"Parameter {target_handle}" if isinstance(target_handle, int) else target_handle
        bindings.extend([("TARGET", dst), ("Target", dst)])
        caps.append((caption_alias("TARGET"), f"WithName[TARGET]/{dst}"))
    action_h = edit_handle if edit_handle is not None else more_handle
    if action_h is not None:
        mr = f"Parameter {action_h}" if isinstance(action_h, int) else action_h
        bindings.extend([("EDIT", mr), ("Edit", mr), ("MORE", mr), ("More", mr), ("OpenMore", mr)])
        caps.append((caption_alias("MORE"), f"WithName[EDIT]/{mr}"))
    if live_handle is not None:
        bindings.append(("Live", f"Parameter {live_handle}" if isinstance(live_handle, int) else live_handle))
    bindings.extend(caps)  # the plain handles first, then the Cap* aliases (the order of the skin's rows)

    entry = _entry(name, row_type, {"version": 1, "handleName": "Data"}, rect, bindings, gates=gates)
    entry["bounds"]["acceptsHWFocus"] = "Children"
    return entry


def expected_instance(entry, index):
    """What `build_mod_row_instance` makes of a skin row entry (`entry`, its index among the instances of its type): the entry's own name, type, rect, gates
    and handles (the `Data` handle, the caption name of `Caption`, and the Amount / Polarity / Route / Source / Target / Edit handles). The generator's
    `--check` compares the hand-placed skin instances with this."""
    handles = {item["key"]: item["value"] for item in entry["handle remapping"]["map"]}
    caption = handles["Caption"]
    bounds = entry["bounds"]
    return build_mod_row_instance(
        entry["componentData"]["name"], index, tuple(int(v) for v in bounds["bounds"].split()),
        row_type=entry["componentData"]["type"],
        slot_handle=handles["Data"],
        caption=caption[len("WithName["):caption.index("]/")] if caption.startswith("WithName[") else None,
        amount_handle=handles.get("AMOUNT"), polarity_handle=handles.get("POLARITY"), route_handle=handles.get("ROUTE"),
        source_handle=handles.get("SOURCE"), target_handle=handles.get("TARGET"), edit_handle=handles.get("EDIT"), live_handle=handles.get("Live"),
        gates=tuple(bounds.get("additionalInvalidatingHandles", ())),
    )


def draw_arrow(width=_style_size("mod_row.draw_arrow.width"), height=_style_size("mod_row.draw_arrow.height")):
    """Draw slim arrow separator -> between source and target."""
    if Image is None:
        return None
    scale = _style_size("mod_row.draw_arrow.unit")
    w, h = width * scale, height * scale
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(im)

    cy = h // 2
    ax = _style_size("mod_row.draw_arrow.unit") * scale
    aw = _style_size("mod_row.draw_arrow.shaft") * scale
    col = _style_color("mod_row.arrow")
    draw.line([(ax, cy), (ax + aw, cy)], fill=col, width=_style_size("mod_row.draw_arrow.stroke") * scale)
    draw.line(
        [(ax + aw - _style_size("mod_row.draw_arrow.head_width") * scale, cy - _style_size("mod_row.draw_arrow.unit") * scale), (ax + aw, cy), (ax + aw - _style_size("mod_row.draw_arrow.head_width") * scale, cy + _style_size("mod_row.draw_arrow.unit") * scale)],
        fill=col,
        width=_style_size("mod_row.draw_arrow.stroke") * scale,
    )

    return im.resize((width, height), Image.Resampling.LANCZOS)


def amount_track_geometry(width):
    left = _style_size("mod_row.amount.track_left")
    return left, width - READOUT_WIDTH - 2 * left


def _slider_art(width, height, *, revealed=False, thumb=False):
    scale = _style_size("mod_row.draw_slider_track.unit")
    w, h = width * scale, height * scale
    art = Image.new("RGBA", (w, h))
    pen = ImageDraw.Draw(art)
    if thumb:
        pen.ellipse((0, (h - w) // 2, w - 1, (h + w) // 2 - 1), fill=_style_color("mod_row.amount_thumb"))
    else:
        inset = _style_size("mod_row.amount.track_inset") * scale
        rail = TRACK_HEIGHT * scale
        pen.rounded_rectangle((inset, (h - rail) // 2, w - inset - 1, (h + rail) // 2 - 1),
                              radius=rail // 2, fill=_style_color("mod_row.amount_fill" if revealed else "mod_row.track"))
        if revealed:
            colors = [ImageColor.getrgb(_style_color(f"theme.neon.flow.{i}")) for i in range(4)]
            for x in range(inset, w - inset):
                # The host reveals a slice from zero toward either endpoint.
                phase = abs(x - w / 2) / (w / 2 - inset) * (len(colors) - 1)
                index = min(int(phase), len(colors) - 2)
                mix = phase - index
                rgb = tuple(round(a + (b - a) * mix) for a, b in zip(colors[index], colors[index + 1]))
                pen.line((x, (h - rail) // 2, x, (h + rail) // 2 - 1), fill=rgb)
        else:
            tick = _style_size("mod_row.amount.center_height") * scale
            stroke = round(_style_size("mod_row.amount.center_width") * scale)
            pen.rectangle(((w - stroke) // 2, (h - tick) // 2, (w + stroke) // 2 - 1, (h + tick) // 2 - 1),
                          fill=_style_color("theme.neon.textDim"))
    return art.resize((width, height), Image.Resampling.LANCZOS)


def write_amount_assets(directory, width, height):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    _, rail_width = amount_track_geometry(width)
    images = {
        f"mod_amount_{width}x{height}.png": render_dropdown_face(width, height, chevron=False),
        f"mod_slider_track_{rail_width}x{height}.png": _slider_art(rail_width, height),
        f"mod_slider_revealed_{rail_width}x{height}.png": _slider_art(rail_width, height, revealed=True),
        f"mod_slider_thumb_{height}.png": _slider_art(_style_size("mod_row.draw_slider_thumb.width"), height, thumb=True),
    }
    for filename, image in images.items():
        save_png_filter0(image, directory / filename)


def paint_amount_value(canvas, origin, normalized, revealed, thumb):
    x, y = origin
    width, height = revealed.size
    normalized = min(1, max(0, normalized))
    center = width // 2
    handle = round(thumb.width / 2 + normalized * (width - thumb.width))
    start, end = sorted((center, handle))
    if end > start:
        canvas.alpha_composite(revealed.crop((start, 0, end, height)), (x + start, y))
    canvas.alpha_composite(thumb, (x + handle - thumb.width // 2, y))


def render_standalone_mod_row(slot_num="01", source="LFO 1", target="Filter 1 Cutoff",
                              amount=0.65, polarity="BI", route="ON", width=ROW_FULLWIDTH, height=ROW_HEIGHT):
    """Compose the catalogue row from its native field layout and actual skin images."""
    from tempfile import TemporaryDirectory
    im = Image.new("RGBA", (width, height), _style_color("mod_row.surface"))
    pen = ImageDraw.Draw(im)
    slot_font = semibold(_style_size("mod_row.font.label"))
    if slot_font is None:
        raise FileNotFoundError(f"Font file not found in {IMG_DIR}")
    origin = _style_size("mod_matrix.header_center_source") - SOURCE_WIDTH // 2
    pen.text((_style_size("mod_matrix.slot_num_x"), height // 2), slot_num,
             fill=_style_color("mod_row.text_label"), font=slot_font, anchor="mm")
    im.alpha_composite(draw_arrow(ARROW_WIDTH, height), (origin + SOURCE_WIDTH + 6, 0))
    values = {"SOURCE": source, "TARGET": target, "AMOUNT": f"{amount * 100:+.1f}".removesuffix(".0") + "%",
              "POLARITY": polarity, "ROUTE": route}
    with TemporaryDirectory() as tmp:
        directory = Path(tmp)
        definitions = build_mod_row_definitions(directory)
        for caption, kind, (offset, y, w, h) in ROW_FIELDS_NORMAL:
            x = origin + offset
            if kind == "action":
                im.alpha_composite(in_slot(action_art(text="EDIT", width=w), (w, h)), (x, y))
                continue
            cell = definitions[f"modNative_{kind}_{w}x{h}"]
            background = cell["backgroundData"]["unfocussed"]
            if background["image"]:
                with Image.open(directory / background["image"]) as face:
                    im.alpha_composite(face, (x, y))
            elif kind == "toggle":
                pen.rectangle((x, y, x + w - 1, y + h - 1), fill=_style_color(_button_surface_token()))
            for child in cell["componentsData"]:
                info = child["componentData"]
                data = info["data"]
                dx, dy, cw, ch = map(int, child["bounds"]["bounds"].split())
                cx, cy = x + dx, y + dy
                if info["type"] == "Image":
                    with Image.open(directory / data["image"]) as frame:
                        im.alpha_composite(frame.convert("RGBA"), (cx, cy))
                elif info["type"] == "Slider":
                    with Image.open(directory / data["revealedImage"]) as fill, Image.open(directory / data["thumbImage"]) as thumb:
                        paint_amount_value(im, (cx, cy), (amount + 1) / 2, fill, thumb)
                elif info["type"] == "Label":
                    style = data["textStyle"]
                    right = "right" in style["justification"]
                    font = {"bar": _style_size("mod_row.font.amount_preview"), "list": _style_size("selector.dropdown.preview_font")}.get(kind, style["font"]["height"])
                    label_font = semibold(font)
                    if label_font is None:
                        raise FileNotFoundError(f"Font file not found in {IMG_DIR}")
                    pen.text((cx + (cw if right else cw // 2), cy + ch // 2), values[caption],
                             fill="#" + style["colour"][-6:], font=label_font, anchor="rm" if right else "mm")
    return im


def _live_dot(token, size=LIVE_SIZE):
    """The 16 px round live modulation dot (anti-aliased by 4x supersampling); the off look is the dimmed status colour."""
    from PIL import Image, ImageDraw
    scale = 4
    canvas = Image.new("RGBA", (size * scale, size * scale), (0, 0, 0, 0))
    inset = 2 * scale
    ImageDraw.Draw(canvas).ellipse((inset, inset, size * scale - inset - 1, size * scale - inset - 1), fill=_style_color(token))
    dot = canvas.resize((size, size), Image.LANCZOS)
    if token == "mod_row.status_off":
        dot.putalpha(dot.getchannel("A").point(lambda a: a * 2 // 5))
    return dot


def write_assets(dest_dir=IMG_DIR):
    """Export the runtime assets and standalone component catalog artwork; every stale PNG of the folder is deleted first."""
    dest_dir = Path(dest_dir)
    dest_dir.mkdir(parents=True, exist_ok=True)
    for stale in dest_dir.glob("*.png"):
        stale.unlink()
    for width in (AMOUNT_WIDTH_NORMAL, AMOUNT_WIDTH_SCROLL):
        write_amount_assets(dest_dir, width, ROW_HEIGHT)

    # Standalone row at fullwidth (1280px) and its inactive (disabled) look
    row_populated = render_standalone_mod_row(
        slot_num="01", source="LFO 1", target="Filter 1 Cutoff", amount=0.65, polarity="BI", route="ON"
    )
    row_populated.save(dest_dir / "catalog-mod-row.png")
    dim_artwork(render_standalone_mod_row(
        slot_num="--", source="---", target="---", amount=0.0, polarity="UNI", route="OFF"
    )).save(dest_dir / "inactive.png")

    for filename, token in ((LIVE_ON_IMAGE, "mod_row.status_on"), (LIVE_OFF_IMAGE, "mod_row.status_off")):
        _live_dot(token).save(dest_dir / filename)

    arr = draw_arrow(ARROW_WIDTH, ROW_HEIGHT)
    if arr:
        arr.save(dest_dir / "mod_arrow_22x56.png")

    # Compact Buttons
    for txt, col_key, filename in (
        ("UNI", "mod_row.text_value", "mod_btn_uni.png"),
        ("BI", "mod_row.text_value", "mod_btn_bi.png"),
        ("ON", "mod_row.status_on", "mod_btn_on.png"),
        ("OFF", "mod_row.status_off", "mod_btn_off.png"),
        ("EDIT", "mod_row.text_value", "mod_action_edit.png"),
        ("MORE", "mod_row.text_value", "mod_action_more.png"),
        ("+ ADD", "mod_row.text_value", "mod_action_add.png"),
    ):
        w = MORE_WIDTH if txt in ("EDIT", "MORE") else (120 if txt == "+ ADD" else POLARITY_WIDTH)
        art = in_slot(action_art(text=txt, width=w, colour=_style_color(col_key)), (w, ROW_HEIGHT))
        art.save(dest_dir / filename)


if __name__ == "__main__":
    import sys
    repo_root = Path(__file__).resolve().parents[3]
    if str(repo_root) not in sys.path:
        sys.path.insert(0, str(repo_root))
    write_assets()
    print("ModRow assets and previews generated successfully.")


def editor_label(kind, rect, just="horizontallyCentred verticallyCentred"):
    name = kind == "Name"
    font_h = _style_size("mod_row.font.label") if name else _style_size("mod_row.font.value")
    return _label_entry(kind, rect, justification=just, font_size=font_h)


def build_editor_cell_definition(kind, w, h, *, skins_dir=None):
    if kind in ("bar", "toggle", "list", "group", "action", "delete"):
        return build_cell_definition("action" if kind == "delete" else kind, w, h, skins_dir=skins_dir)
    actions = []
    if kind.startswith("mode"):
        mode = native_button("mode", (0, 0, w, h), f"mod_mode_{kind}_on.png",
                             f"mod_mode_{kind}_off.png", index=int(kind[4:]), count=4)
        mode["bounds"]["acceptsHWFocus"] = "No"
        children = [mode]
    elif kind in ("dial_uni", "dial_bi"):
        dial_size = _style_size("dial.diameter")
        dial_x = (w - dial_size) // 2
        name_h, val_h = _style_size("mod_row.build_editor_cell_definition.label_height"), _style_size("mod_row.build_editor_cell_definition.label_height")
        knob_y = name_h + max(0, (h - name_h - val_h - dial_size) // 2)
        dial_data = pan_dial_data if kind == "dial_bi" else level_dial_data
        knob_data = dial_data(skins_dir, frame_size=dial_size)
        knob_data.update(dragOrientation="Vertical", handleName="Data")
        control = _entry("knob", "Knob", knob_data, (dial_x, knob_y, dial_size, dial_size), focus="Yes")
        name_lbl = editor_label("Name", (_style_size("mod_row.build_editor_cell_definition.padding"), _style_size("mod_row.build_editor_cell_definition.padding"), w - _style_size("mod_row.build_editor_cell_definition.double_padding"), name_h), just="horizontallyCentred verticallyCentred")
        val_lbl = editor_label("Value", (_style_size("mod_row.build_editor_cell_definition.padding"), knob_y + dial_size + _style_size("mod_row.build_editor_cell_definition.padding"), w - _style_size("mod_row.build_editor_cell_definition.double_padding"), val_h), just="horizontallyCentred verticallyCentred")
        from components.native.level.level import apply_dial_text_style, dial_caption_style
        dial_caption_style(name_lbl["componentData"]["data"]["textStyle"])
        apply_dial_text_style(val_lbl["componentData"]["data"]["textStyle"])
        children = [name_lbl, control, val_lbl]
    else:
        raise ValueError(f"Unsupported native modulation editor cell: {kind}")
    default = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}
    return {"version": 2, "actions": actions,
            "backgroundData": {"version": 1, "focussed": dict(default, colour=_style_argb("mod_row.focus")), "unfocussed": default},
            "ignoreMousePresses": False, "disableCoarseDataWheel": kind in ("action", "list", "group"), "componentsData": children}


__all__ = [
    "IMG_DIR",
    "ROW_HEIGHT",
    "ROW_FULLWIDTH",
    "ROW_FIELDS_NORMAL",
    "ROW_FIELDS_SCROLL",
    "semibold",
    "LIST_OVERLAY",
    "ACTION_EDIT_IMAGE",
    "action_face",
    "write_action_face",
    "caption_alias",
    "build_cell_definition",
    "build_mod_row_definition",
    "build_mod_row_definitions",
    "build_mod_row_instance",
    "expected_instance",
    "draw_arrow",
    "amount_track_geometry",
    "write_amount_assets",
    "paint_amount_value",
    "render_standalone_mod_row",
    "write_assets",
    "editor_label",
    "build_editor_cell_definition",
]
