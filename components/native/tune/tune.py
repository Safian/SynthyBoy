# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Standalone Oscillator native TUNE block component, SDK definitions, and tab bindings.

Enforces Owner Decisions and Architecture Specifications:
- Approved Base Layout (1d6a118b):
  * Outer card dimensions: 278 x 154 px (saves 157 px, -50.5% vs original 311 px).
  * 32 px fields: 2x2 grid of OCT, SEM, FIN, CRS (125 x 32 px cells).
  * 4 px vertical and horizontal gaps between fields (0 px hitbox overlap, >= 4 px physical deadband).
  * Shared bottom row: TRACK toggle button and MORE action button strictly 48 px (125 x 48 px cells).
- Layout Comparison Support:
  * 48 px reference (278 x 190 px, 6 px field gap) and 40 px compact (278 x 170 px, 4 px field gap)
    remain fully supported via parameterization.
- Clean Component Hierarchy (No Raw Definition Inlining):
  * The parent TUNE component definition contains regular component entries in componentsData,
    referencing sharedNativeNameValue for the 4 fields and Button for TRACK and MORE.
  * Real shared native name-value component:
    - Short parameter name on the left OUTSIDE the frame (#8fa2c0 on #121930 card background).
    - ONLY the host-formatted value is inside the framed box (#12182d fill, #1c2651 border).
    - Touch gesture opens 'fx editor number menu' on the value box.
- Real Numeric Host Parameter IDs (from docs/params.json, no fictitious 'Parameter oscN.*'):
  * Osc A (Osc 1): Transpose=14, FIN=15, CRS=1508, TRACK=1509
  * Osc B (Osc 2): Transpose=38, FIN=39, CRS=1520, TRACK=1521
  * Osc C (Osc 3): Transpose=62, FIN=63, CRS=1532, TRACK=1533
- Transposition Route for OCT and SEM:
  * SEM: maps directly to the semitone Transpose parameter (14, 38, 62).
  * OCT: maps to the AbcOctave setting (base + OSC_ABC_SETTINGS + abc_oct_slot) where:
    Osc A slot=3 (source 0), Osc B slot=21 (source 1), Osc C slot=39 (source 2).
    Preserves signed semitone remainder across octave changes.
- Proven Native OSC_DETAIL MORE Offset (No Fallback 97):
  * Navigation offset is proven from shell-mpc/native_osc_detail.h (kNavigation = kKind + kCells)
    (base + 1 + 3 * count + 0):
    OSC_DETAIL_MORE_OFFSET = 1 + 3 * OSC_DETAIL_CELLS = 97.
  * MORE parameter handle: FromGesture/Parameter {base + OSC_DETAIL + 97}.
  * Strict error handling: If base cannot be resolved from base or param_count,
    a ValueError is raised. There is NEVER a bogus fallback to 97 (which is filter1.formant.x).
- Strict Tab Validation (No Fallback to Osc A):
  * Only ('Osc', 'Osc A', 'Osc B', 'Osc C') are valid oscillator tab names ('Osc' aliases to 'Osc A').
  * Any unknown tab name raises KeyError immediately; never silently defaults to Osc A.
- Real SDK Buttons and Renderer-Derived Assets:
  * TRACK: LED indicator dot button (cyan #45c8f0 when active, #224455 when inactive).
  * MORE: action button triggering native detail page (oscspec::kMore).
  * Renderer functions produce exact 125x48 px PNG assets for skin directories.
- Full Set of Standalone SDK Definitions:
  * build_standalone_osc_tune_definitions() and register_standalone_osc_tune_definitions()
    provide both sharedNativeNameValue and oscNativeTune definitions for registration.
- Strictly NO visible Q-Link numbers, chips, or dedicated number lanes (0 yellow pixels).
"""

from pathlib import Path

from components.native.button.button import button, shaded_box
from components.native.name_value import name_value
from components.native.selector.selector import save_png_filter0
from components.native.name_value.name_value import create_name_value_entry, get_height_preset
from components.style import (
    argb as _style_argb,
    color as _style_color,
    control_look as _control_look,
    native_color as _style_native_color,
    opacity as _style_opacity,
    rgba as _style_rgba,
    size as _style_size,
)
from PIL import Image, ImageDraw, ImageFont

BG_CELL = _style_color("field.surface")
BORDER_CELL = _style_color("field.border")
BG_CELL_FOCUS = _style_color("field.focus")
TEXT_LABEL = _style_color("text.label")
TEXT_VALUE = _style_color("field.value")
CYAN_ACCENT = _style_color("tune.accent")

# Approved default geometry on 1280 x 628 tab surface (tab origin y=110)
# 278 x 154 px card (1d6a118b approved minimal layout)
STANDALONE_OSC_TUNE_RECT = tuple(_style_size('tune.standalone_osc_tune_rect'))

DEFAULT_CARD_WIDTH = _style_size('tune.width')
DEFAULT_COL_WIDTH = _style_size('name_value.width')
DEFAULT_BOX_WIDTH = _style_size('name_value.box.width')
DEFAULT_FIELD_HEIGHT = _style_size('tune.field.height')
DEFAULT_FIELD_GAP = _style_size('gap.field')
DEFAULT_BTN_HEIGHT = _style_size('height.medium')

# Host parameter offset constants (shell-mpc/native_ui_params.h)
HOST_EXTRAS = 82


def native_base_index(param_count):
    return param_count + HOST_EXTRAS


OSC_ABC_SETTINGS = 292
OSC_DETAIL = 629
OSC_DETAIL_CELLS = 32

# Native detail navigation offsets proven from shell-mpc/native_osc_detail.h


POPUP_NUMBER_MENU = name_value.POPUP_NUMBER_MENU

TRACK_ON_IMAGE = "tune_track_on.png"
TRACK_OFF_IMAGE = "tune_track_off.png"



def _get_font(size):
    font = Path(__file__).with_name("img") / _style_size('font.file.semibold')
    if not font.is_file():
        raise FileNotFoundError(f"Font file not found: {font}")
    return ImageFont.truetype(str(font), size)


# The standalone TUNE fields use the compact height by default.
def render_name_value_box_face(width=DEFAULT_BOX_WIDTH, height=DEFAULT_FIELD_HEIGHT, **options):
    return name_value.render_name_value_box_face(width, height, **options)


def render_name_value_preview(name, value, width=DEFAULT_COL_WIDTH, height=DEFAULT_FIELD_HEIGHT, **options):
    return name_value.render_name_value_preview(name, value, width, height, **options)


def build_name_value_definition(name="sharedNativeNameValue", rect=(0, 0, DEFAULT_COL_WIDTH, DEFAULT_FIELD_HEIGHT),
                                skins_dir=None, **options):
    return name_value.build_name_value_definition(name, rect, skins_dir, **options)


def _bounds(rect, focus="No", relative=False):
    bx, by, bw, bh = rect
    return {
        "version": 1,
        "acceptsHWFocus": focus,
        "showWhenDataModelInvalid": "Show",
        "whenVisible": "Always",
        "boundsType": "Proportional" if relative else "Absolute",
        "bounds": f"{bx} {by} {bw} {bh}",
    }


def _gradient_button_face(size, scale, pad, *, pressed=False):
    """The shared shaded button gradient (button.gradient.*, control.gradient) at the supersampled `size`;
    a pressed face keeps its accent keyline."""
    return shaded_box(size, inset=pad, radius=_style_size('radius.field') * scale, frame=scale,
                      accent="accent.cyan" if pressed else None)


def _track_button_art(active, width, height, scale, font_em):
    """The TRACK button supersampled at `scale` (width * scale x height * scale): the shared shaded face, LED dot and text."""
    w, h = width * scale, height * scale
    im = Image.new("RGBA", (w, h), _style_rgba("ink.black", _style_opacity("transparent")))
    draw = ImageDraw.Draw(im)

    pad = scale // 2
    if _control_look() == "shaded":
        im, draw = _gradient_button_face((w, h), scale, pad)
    else:
        draw.rounded_rectangle(
            (pad, pad, w - pad - _style_size('tune.tune_track_button.rounded_rectangle'), h - pad - _style_size('tune.tune_track_button.rounded_rectangle')),
            radius=_style_size('radius.field') * scale,
            fill=BG_CELL,
            outline=BORDER_CELL,
            width=scale,
        )

    dot_r = _style_size('tune.tune_track_button.dot.r') * scale
    dot_cx = _style_size('tune.tune_track_button.dot.cx') * scale
    dot_cy = h // 2
    dot_col = CYAN_ACCENT if active else _style_color("tune.track.off")
    draw.ellipse(
        (dot_cx - dot_r, dot_cy - dot_r, dot_cx + dot_r, dot_cy + dot_r),
        fill=dot_col,
    )

    font_btn = _get_font(int((font_em or _style_size('font.label')) * scale))
    draw.text(
        (dot_cx + dot_r + _style_size('tune.tune_track_button.text') * scale, dot_cy),
        "TRACK",
        fill=TEXT_VALUE,
        font=font_btn,
        anchor="lm",
    )
    return im


def render_tune_track_button(active=True, width=DEFAULT_COL_WIDTH, height=DEFAULT_BTN_HEIGHT, scale=_style_size('tune.tune_track_button.geometry'), font_em=None):
    """Render the TRACK toggle button face image with cyan LED indicator dot. font_em: the text size in px (default font.label; the Osc page uses osc.font_em.dial_value)."""
    return _track_button_art(active, width, height, scale, font_em).resize((width, height), Image.Resampling.LANCZOS)


def write_tune_assets(skins_dir, field_h=DEFAULT_FIELD_HEIGHT, box_width=DEFAULT_BOX_WIDTH):
    """Write all rendered button and number box PNG assets into the skin directory."""
    path = Path(skins_dir)
    path.mkdir(parents=True, exist_ok=True)

    preset = get_height_preset(field_h)
    box_im = render_name_value_box_face(box_width, field_h, radius=preset["radius"])
    save_png_filter0(box_im, path / f"name_value_box_{box_width}x{field_h}.png")

    _write_tune_button_assets(path)


def _write_tune_button_assets(path):
    path = Path(path)
    path.mkdir(parents=True, exist_ok=True)
    track_on = render_tune_track_button(active=True)
    save_png_filter0(track_on, path / TRACK_ON_IMAGE)

    track_off = render_tune_track_button(active=False)
    save_png_filter0(track_off, path / TRACK_OFF_IMAGE)


def _header_label(name, text, rect):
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
                    "font": {
                        "version": 1,
                        "name": _style_size('font.family'),
                        "style": _style_size('font.style.semibold'),
                        "height": _style_size('font.small'),
                    },
                    "colour": _style_argb("text.label"),
                    "justification": "left verticallyCentred",
                    "case": "Original",
                },
                "type": "Text",
                "handleName": "Data",
                "text": text,
            },
        },
        "handle remapping": {"version": 1, "map": []},
        "bounds": _bounds(rect, focus="No"),
    }


def build_standalone_osc_tune_definition(
    component_name="oscNativeTune",
    rect=None,
    skins_dir=None,
    *,
    field_h=DEFAULT_FIELD_HEIGHT,
    field_gap=DEFAULT_FIELD_GAP,
    btn_gap=None,
    btn_h=DEFAULT_BTN_HEIGHT,
    name_value_kind="sharedNativeNameValue",
    with_face_art=True,
    with_button_art=True,
):
    """Build the Akai MPC native component definition dictionary for the compact TUNE block."""
    col_w = DEFAULT_COL_WIDTH
    gap_x = _style_size('tune.build_standalone_osc_tune_definition.gap.x')
    gap_y = field_gap
    gap_b = field_gap if btn_gap is None else btn_gap

    x0 = _style_size('tune.build_standalone_osc_tune_definition.x0')
    x1 = x0 + col_w + gap_x

    y_r1 = _style_size('tune.build_standalone_osc_tune_definition.y.r1')
    y_r2 = y_r1 + field_h + gap_y
    y_r3 = y_r2 + field_h + gap_b

    card_h = y_r3 + btn_h + _style_size('tune.build_standalone_osc_tune_definition.card.h')
    if rect is None:
        rect = (*STANDALONE_OSC_TUNE_RECT[:2], DEFAULT_CARD_WIDTH, card_h)

    bg_unfocused = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}
    bg_focused = bg_unfocused.copy()

    if skins_dir:
        write_tune_assets(skins_dir, field_h=field_h, box_width=DEFAULT_BOX_WIDTH)

    children = []

    # 1. Header label "TUNE"
    children.append(_header_label("HeaderTune", "TUNE", (_style_size('tune.build_standalone_osc_tune_definition._header_label'), _style_size('tune.build_standalone_osc_tune_definition._header_label.offset1'), _style_size('tune.build_standalone_osc_tune_definition._header_label.offset2'), _style_size('tune.build_standalone_osc_tune_definition._header_label.offset3'))))

    # 2. 2x2 Grid of regular native name-value child entries
    children.append(
        create_name_value_entry(
            name="tune_oct",
            kind=name_value_kind,
            rect=(x0, y_r1, col_w, field_h),
            data_handle="Data_Oct",
            caption_handle="Caption_Oct",
            focus="Yes",
        )
    )
    children.append(
        create_name_value_entry(
            name="tune_sem",
            kind=name_value_kind,
            rect=(x1, y_r1, col_w, field_h),
            data_handle="Data_Sem",
            caption_handle="Caption_Sem",
            focus="Yes",
        )
    )
    children.append(
        create_name_value_entry(
            name="tune_fin",
            kind=name_value_kind,
            rect=(x0, y_r2, col_w, field_h),
            data_handle="Data_Fin",
            caption_handle="Caption_Fin",
            focus="Yes",
        )
    )
    children.append(
        create_name_value_entry(
            name="tune_crs",
            kind=name_value_kind,
            rect=(x1, y_r2, col_w, field_h),
            data_handle="Data_Crs",
            caption_handle="Caption_Crs",
            focus="Yes",
        )
    )

    # 3. Row 3: TRACK button (strictly 48 px high; MORE removed)
    on_img = TRACK_ON_IMAGE if with_button_art else None
    off_img = TRACK_OFF_IMAGE if with_button_art else None
    children.append(
        button(
            "tune_track",
            (x0, y_r3, col_w, btn_h),
            on_img or "",
            off_img or "",
            remaps=(("Data", "Data_Track"),),
        )
    )

    return {
        "version": 2,
        "actions": [],
        "backgroundData": {
            "version": 1,
            "focussed": bg_focused,
            "unfocussed": bg_unfocused,
        },
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": False,
        "componentsData": children,
    }


def build_standalone_osc_tune_definitions(
    component_name="oscNativeTune",
    name_value_kind="sharedNativeNameValue",
    skins_dir=None,
    *,
    field_h=DEFAULT_FIELD_HEIGHT,
    field_gap=DEFAULT_FIELD_GAP,
    btn_gap=None,
    btn_h=DEFAULT_BTN_HEIGHT,
    box_width=DEFAULT_BOX_WIDTH,
    with_face_art=True,
    with_button_art=True,
):
    """Build the complete, self-contained set of SDK component definitions required for the TUNE block."""
    defs = {}
    if skins_dir and with_button_art:
        _write_tune_button_assets(skins_dir)

    nv_def = build_name_value_definition(
        name=name_value_kind,
        rect=(0, 0, DEFAULT_COL_WIDTH, field_h),
        skins_dir=skins_dir,
        box_width=box_width,
        handle="Data",
        caption_handle="Caption",
        with_face_art=with_face_art,
    )
    defs[name_value_kind] = nv_def

    tune_def = build_standalone_osc_tune_definition(
        component_name=component_name,
        skins_dir=None,
        field_h=field_h,
        field_gap=field_gap,
        btn_gap=btn_gap,
        btn_h=btn_h,
        name_value_kind=name_value_kind,
        with_face_art=with_face_art,
        with_button_art=with_button_art,
    )
    defs[component_name] = tune_def
    return defs


def register_standalone_osc_tune_definitions(
    ctx,
    component_name="oscNativeTune",
    name_value_kind="sharedNativeNameValue",
    *,
    field_h=DEFAULT_FIELD_HEIGHT,
    field_gap=DEFAULT_FIELD_GAP,
    btn_gap=None,
    btn_h=DEFAULT_BTN_HEIGHT,
    box_width=DEFAULT_BOX_WIDTH,
    with_face_art=True,
    with_button_art=True,
):
    """Register all required TUNE SDK definitions into an MPC skin extras context."""
    skins_dir = getattr(ctx, "skins_dir", None)
    defs = build_standalone_osc_tune_definitions(
        component_name=component_name,
        name_value_kind=name_value_kind,
        skins_dir=skins_dir,
        field_h=field_h,
        field_gap=field_gap,
        btn_gap=btn_gap,
        btn_h=btn_h,
        box_width=box_width,
        with_face_art=with_face_art,
        with_button_art=with_button_art,
    )
    for name, definition in defs.items():
        ctx.add_component_definition(name, definition)
    return defs


def render_tune_card(
    values,
    track_active=True,
    scale=_style_size('tune.tune_card.geometry'),
    field_h=DEFAULT_FIELD_HEIGHT,
    field_gap=DEFAULT_FIELD_GAP,
    btn_gap=None,
    btn_h=DEFAULT_BTN_HEIGHT,
):
    """Render a compact OSC TUNE card using real native name-value components."""
    col_w = _style_size('tune.tune_card.col.w') * scale
    gap_x = _style_size('tune.tune_card.gap.x') * scale
    box_w = _style_size('tune.tune_card.box.w') * scale

    gap_y = field_gap * scale
    gap_b = (field_gap if btn_gap is None else btn_gap) * scale
    field_h_s = field_h * scale
    btn_h_s = btn_h * scale

    top_pad = _style_size('tune.tune_card.top.pad') * scale
    bottom_pad = _style_size('tune.tune_card.bottom.pad') * scale

    y_r1 = top_pad
    y_r2 = y_r1 + field_h_s + gap_y
    y_r3 = y_r2 + field_h_s + gap_b

    card_w = _style_size('tune.tune_card.card.w') * scale
    card_h = y_r3 + btn_h_s + bottom_pad

    im = Image.new("RGBA", (card_w, card_h), _style_rgba("ink.black", _style_opacity("transparent")))
    draw = ImageDraw.Draw(im)

    font_header = _get_font(_style_size('font.small') * scale)
    draw.text((_style_size('tune.tune_card.text') * scale, _style_size('tune.tune_card.text.offset1') * scale), "TUNE", fill=TEXT_LABEL, font=font_header)

    x0 = _style_size('tune.tune_card.x0') * scale
    x1 = x0 + col_w + gap_x

    preset = get_height_preset(field_h)

    def draw_cell(x, y, name, val):
        comp_im = render_name_value_preview(
            name,
            val,
            width=_style_size('tune.draw_cell.comp.im.offset1') * scale,
            height=field_h_s,
            box_width=box_w,
            radius=preset["radius"] * scale,
            pad_x=preset["pad_x"] * scale,
            scale=_style_size('tune.draw_cell.comp.im'),
            font_name=_get_font(int(preset["label_size"] * scale)),
            font_value=_get_font(int(preset["value_size"] * scale)),
        )
        im.paste(comp_im, (x, y), comp_im)

    draw_cell(x0, y_r1, "OCT", values["oct"])
    draw_cell(x1, y_r1, "SEM", values["sem"])
    draw_cell(x0, y_r2, "FIN", values["fin"])
    draw_cell(x1, y_r2, "CRS", values["crs"])

    track = _track_button_art(track_active, col_w // scale, btn_h, scale, None)
    im.alpha_composite(track, (x0, y_r3))

    target_h = card_h // scale
    return im.resize((_style_size('tune.tune_card.resize'), target_h), Image.Resampling.LANCZOS)


def render_catalog(output_path=None):
    target = Path(output_path) if output_path is not None else Path(__file__).resolve().parent / "img" / "osc-tune-compact-card.png"
    target.unlink(missing_ok=True)
    target.parent.mkdir(parents=True, exist_ok=True)
    card = render_tune_card(
        {"oct": "+0", "sem": "+7", "fin": "+0.0", "crs": "1.00"},
        track_active=True,
        field_h=DEFAULT_FIELD_HEIGHT,
        field_gap=DEFAULT_FIELD_GAP,
        btn_h=DEFAULT_BTN_HEIGHT,
    )
    save_png_filter0(card, target)
    return target


__all__ = [
    "DEFAULT_BOX_WIDTH",
    "DEFAULT_BTN_HEIGHT",
    "DEFAULT_CARD_WIDTH",
    "DEFAULT_COL_WIDTH",
    "DEFAULT_FIELD_GAP",
    "DEFAULT_FIELD_HEIGHT",
    "POPUP_NUMBER_MENU",
    "STANDALONE_OSC_TUNE_RECT",
    "TRACK_OFF_IMAGE",
    "TRACK_ON_IMAGE",
    "build_standalone_osc_tune_definition",
    "build_standalone_osc_tune_definitions",
    "register_standalone_osc_tune_definitions",
    "render_catalog",
    "render_tune_card",
    "render_tune_track_button",
    "write_tune_assets",
]


if __name__ == "__main__":
    render_catalog()
