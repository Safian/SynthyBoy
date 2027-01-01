# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""CHOICE LIST: the ONE native list component of the plugin.

Generates the base list definitions (`nativeListRow_426x62`, `nativeListPager_prev_213x62`, `nativeListPager_next_213x62`, `nativeListOverlay`) and their
arrow artwork from shared style tokens (`components/colors.json`, `components/sizes.json`) and header-derived parameter indices (`components.native.host_params.host_params`).
Every list opens in the host `MenuOverlay` popup (`nativeListOverlay`), opened by `Show Overlay` on `Mouse Down` and `Enter Pressed` with plugin-driven rows.
"""
import sys
from pathlib import Path

_ROOT = str(Path(__file__).resolve().parents[3])
if _ROOT not in sys.path:
    sys.path.insert(0, _ROOT)

from components.native.button.button import TRANSPARENT_HIT, bold, write_transparent_hit
from components.native.selector.selector import save_png_filter0
from components.style import (
    argb as _argb,
    focus_lost_actions,
    focus_ring_data,
    focus_ring_part,
    list_open_actions,
    list_opener_button,
    toggle_actions,
    native_color as _native_color,
    rgb as _rgb,
    rgba as _rgba,
    size as _size,
)

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

COMPONENT_DIR = Path(__file__).resolve().parent
IMG_DIR = COMPONENT_DIR / "img"

POPUP_KEYS = {"row": "nativeListRow_426x62", "prev": "nativeListPager_prev_213x62", "next": "nativeListPager_next_213x62", "list": "nativeListOverlay"}
BASE_POPUP = POPUP_KEYS["list"]


def keys():
    """The definition keys of the list overlay: {"row", "prev", "next", "list"}."""
    return POPUP_KEYS

ROW_ARROW_IMAGE = "native_list_row_arrow.png"
BACK_ARROW_IMAGE = "native_list_back_arrow.png"
PAGER_PREV_IMAGE = "native_list_pager_prev.png"
PAGER_NEXT_IMAGE = "native_list_pager_next.png"


def _rect_str(rect):
    return "%d %d %d %d" % tuple(rect)


def _empty_background():
    clear = {"version": 1, "colour": _native_color("transparent"), "image": ""}
    return {"version": 1, "focussed": dict(clear), "unfocussed": dict(clear)}


def _bounds(rect, *, focus="No", show="Show", when="Always", bounds_type="Absolute", gates=()):
    out = {
        "version": 2 if gates else 1,
        "acceptsHWFocus": focus,
        "showWhenDataModelInvalid": show,
        "whenVisible": when,
        "boundsType": bounds_type,
        "bounds": rect if isinstance(rect, str) else _rect_str(rect),
    }
    if gates:
        out["additionalInvalidatingHandles"] = list(gates)
    return out


def _component(name, kind, data, rect, remap=(), *, focus="No", show="Show", when="Always", bounds_type="Absolute", gates=()):
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": kind, "data": data},
        "handle remapping": {"version": 1, "map": [{"key": k, "value": v} for k, v in remap]},
        "bounds": _bounds(rect, focus=focus, show=show, when=when, bounds_type=bounds_type, gates=gates),
    }


def _text_style(style_token):
    return {
        "version": 1,
        "font": {
            "version": 1,
            "name": _size("font.family"),
            "style": _size(style_token),
            "height": float(_size("choice_list.font_height")),
        },
        "colour": _argb("text.value"),
        "justification": "left verticallyCentred",
        "case": "Original",
    }


def _tap_button_data(*, handle="Data", count=1):
    return {
        "version": 2,
        "onImage": TRANSPARENT_HIT,
        "offImage": TRANSPARENT_HIT,
        "buttonId": 1,
        "numButtonsInGroup": count,
        "handleName": handle,
        "gestureBehaviour": "Instant",
    }


def _draw_polyline_icon(canvas_size, polylines):
    """4x supersampled anti-aliased chevron/arrow icon on transparent ground."""
    if Image is None:
        raise RuntimeError("Pillow is required to render choice_list artwork")
    scale = _size("sampling.standard")
    w, h = canvas_size
    hi = Image.new("RGBA", (w * scale, h * scale), (0, 0, 0, 0))
    pen = ImageDraw.Draw(hi)
    ink = _rgba("text.icon")
    stroke = max(1, round(_size("choice_list.arrow_stroke") * scale))
    r = stroke / 2.0
    for pts in polylines:
        scaled = [(x * scale, y * scale) for x, y in pts]
        pen.line(scaled, fill=ink, width=stroke, joint="curve")
        for x, y in (scaled[0], scaled[-1]):
            pen.ellipse((x - r, y - r, x + r, y + r), fill=ink)
    return hi.resize((w, h), Image.Resampling.LANCZOS)


def render_row_arrow():
    _, _, w, h = _size("choice_list.row_arrow_rect")
    cx, cy = w / 2.0, h / 2.0
    dx, dy = w * 0.14, h * 0.22
    return _draw_polyline_icon((w, h), [[(cx - dx, cy - dy), (cx + dx, cy), (cx - dx, cy + dy)]])


def render_back_arrow():
    _, _, w, h = _size("choice_list.back_arrow_rect")
    cx, cy = w / 2.0, h / 2.0
    arm_x, arm_y, tail_x = w * 0.16, h * 0.17, w * 0.18
    return _draw_polyline_icon(
        (w, h),
        [
            [(cx - tail_x + arm_x, cy - arm_y), (cx - tail_x, cy), (cx - tail_x + arm_x, cy + arm_y)],
            [(cx - tail_x, cy), (cx + tail_x, cy)],
        ],
    )


def render_pager_arrow(*, direction):
    _, _, w, h = _size("choice_list.pager_prev_arrow_rect")
    cx, cy = w / 2.0, h / 2.0
    arm_x, arm_y, gap = w * 0.11, h * 0.24, w * 0.09
    step = -1.0 if direction < 0 else 1.0
    return _draw_polyline_icon(
        (w, h),
        [
            [(cx - step * (gap + arm_x * 0.2), cy - arm_y), (cx + step * (arm_x - gap), cy), (cx - step * (gap + arm_x * 0.2), cy + arm_y)],
            [(cx + step * (gap - arm_x * 0.2), cy - arm_y), (cx + step * (gap + arm_x), cy), (cx + step * (gap - arm_x * 0.2), cy + arm_y)],
        ],
    )


def write_assets(dest_dir=IMG_DIR):
    """Write the four choice_list arrow icons into `dest_dir`."""
    dest = Path(dest_dir)
    dest.mkdir(parents=True, exist_ok=True)
    assets = {
        ROW_ARROW_IMAGE: render_row_arrow(),
        BACK_ARROW_IMAGE: render_back_arrow(),
        PAGER_PREV_IMAGE: render_pager_arrow(direction=-1),
        PAGER_NEXT_IMAGE: render_pager_arrow(direction=1),
    }
    for filename, image in assets.items():
        save_png_filter0(image, dest / filename)
    return assets


def render_sample():
    """Render a standalone preview of the choice_list drawer for the component's img/ directory."""
    if Image is None:
        raise RuntimeError("Pillow is required to render choice_list preview")
    _, _, drawer_w, drawer_h = _size("choice_list.drawer")
    row_h = _size("choice_list.row_height")
    vx, _, _, _ = _size("choice_list.value_rect")
    ax, ay, _, _ = _size("choice_list.row_arrow_rect")
    px, py, _, _ = _size("choice_list.pager_prev_arrow_rect")
    nx, ny, _, _ = _size("choice_list.pager_next_arrow_rect")
    pager_w = _size("choice_list.pager_width")
    row_top = _size("choice_list.row_y") - _size("choice_list.drawer")[1]
    image = Image.new("RGBA", (drawer_w, drawer_h), _rgba("choice_list.panel"))
    pen = ImageDraw.Draw(image)
    font = bold(_size("choice_list.preview_font"))
    row_arrow = render_row_arrow()
    samples = (
        ("None", True, False),
        ("Sync + Shape", False, True),
        ("Bend + Asym", False, True),
        ("Remap", False, True),
        ("Filter", False, True),
        ("Distortion", False, True),
        ("FM", False, True),
        ("PD", False, True),
        ("AM + RM", False, True),
        ("Spectral", False, True),
    )
    for idx, (label, current, opens) in enumerate(samples):
        ry = row_top + idx * row_h
        fill = _rgba("text.value") if current else _rgba("text.icon", 215)
        pen.text((vx, ry + row_h // 2), label, fill=fill, font=font, anchor="lm")
        if opens:
            image.alpha_composite(row_arrow, (ax, ry + ay))
    pager_rel_y = _size("choice_list.pager_y") - _size("choice_list.drawer")[1]
    image.alpha_composite(render_pager_arrow(direction=-1), (px, pager_rel_y + py))
    image.alpha_composite(render_pager_arrow(direction=1), (pager_w + nx, pager_rel_y + ny))
    return image.convert("RGB")


def render_catalog(output_dir=IMG_DIR):
    """Write the choice_list preview into `output_dir`. The arrow pictures live only in `skin/` (written by the skin sync)."""
    out = Path(output_dir)
    preview = out / "choice-list-preview.png"
    render_sample().save(preview)
    return preview


def build_row_definition():
    _, _, drawer_w, _ = _size("choice_list.drawer")
    row_h = _size("choice_list.row_height")
    full = (0, 0, drawer_w, row_h)
    value_rect = _size("choice_list.value_rect")
    arrow_rect = _size("choice_list.row_arrow_rect")
    return {
        "version": 2,
        "actions": toggle_actions(),
        "backgroundData": _empty_background(),
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": True,
        "componentsData": [
            _component("Focus", "Focus", focus_ring_data(), full, when="WhenFocussed"),
            _component(
                "Value",
                "Label",
                {"version": 1, "textStyle": _text_style("font.style.regular"), "type": "Value", "handleName": "Data"},
                value_rect,
                show="Hide",
                gates=("NotCurrent",),
            ),
            _component(
                "Value current",
                "Label",
                {"version": 1, "textStyle": _text_style("font.style.bold"), "type": "Value", "handleName": "Data"},
                value_rect,
                show="Hide",
                gates=("Current",),
            ),
            _component(
                "Arrow",
                "Image",
                {"version": 2, "imageType": "Regular", "colour": _native_color("transparent"), "image": ROW_ARROW_IMAGE},
                arrow_rect,
                show="Hide",
                gates=("Arrow",),
            ),
            _component("Tap", "Button", _tap_button_data(), full),
        ],
    }


def build_pager_definition(*, prev):
    pager_w = _size("choice_list.pager_width")
    pager_h = _size("choice_list.row_height")
    full = (0, 0, pager_w, pager_h)
    arrow_rect = _size("choice_list.pager_prev_arrow_rect" if prev else "choice_list.pager_next_arrow_rect")
    image = PAGER_PREV_IMAGE if prev else PAGER_NEXT_IMAGE
    return {
        "version": 2,
        "actions": toggle_actions(),
        "backgroundData": _empty_background(),
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": True,
        "componentsData": [
            _component("Focus", "Focus", focus_ring_data(), full, when="WhenFocussed"),
            _component("Arrow", "Image", {"version": 2, "imageType": "Regular", "colour": _native_color("transparent"), "image": image}, arrow_rect),
            _component("Tap", "Button", _tap_button_data(), full),
        ],
    }


def _handles():
    from components.native.host_params.host_params import parameters

    rows = _size("choice_list.rows")
    exprs = {
        "open": "kChoiceListOpen",
        "title": "modBoardOffset (modboard::ListTitle)",
        "groups": "modBoardOffset (modboard::ListGroups)",
        "prev": "modBoardOffset (modboard::ListPrev)",
        "next": "modBoardOffset (modboard::ListNext)",
        "deeper": "kListState + liststate::kDeeperLevel",
        "hasPrev": "kListState + liststate::kHasPrev",
        "hasNext": "kListState + liststate::kHasNext",
    }
    for r in range(rows):
        exprs[f"row{r}"] = f"modBoardOffset (modboard::ListRow + {r})"
        exprs[f"gate{r}"] = f"modBoardOffset (modboard::ListRowGate + {r})"
        if r < 7:
            exprs[f"arrow{r}"] = f"kListState + liststate::kRowArrow + {r}"
            exprs[f"current{r}"] = f"kListCurrent + {r}"
        elif r < 9:
            exprs[f"current{r}"] = f"kListMore + {r - 7}"
            exprs[f"arrow{r}"] = f"kListMore + modboard::kMidRows + {r - 7}"
        else:
            exprs[f"current{r}"] = f"kListLate + {2 * (r - 9)}"
            exprs[f"arrow{r}"] = f"kListLate + {2 * (r - 9) + 1}"
    resolved = parameters(*exprs.values())
    return {k: resolved[v] for k, v in exprs.items()}


def _drawer_children(h):
    """The drawer of the list overlay: ground, `Title Deeper`, `Back Arrow`, the ten rows and the two pager halves."""
    drawer_rect = _size("choice_list.drawer")
    _, _, drawer_w, _ = drawer_rect
    rows = _size("choice_list.rows")
    row_y0 = _size("choice_list.row_y")
    row_h = _size("choice_list.row_height")
    pager_y = _size("choice_list.pager_y")
    pager_w = _size("choice_list.pager_width")
    pager_h = row_h
    deeper_gate = (f"IndexedEnabling/1/2/{h['deeper']}",)

    children = [
        _component(
            "panel",
            "Image",
            {"version": 2, "imageType": "Regular", "colour": _argb("choice_list.panel"), "image": ""},
            drawer_rect,
        ),
        _component(
            "Title Deeper",
            "Label",
            {"version": 1, "textStyle": _text_style("font.style.bold"), "type": "Value", "handleName": "Data"},
            _size("choice_list.deeper_title_rect"),
            [("Data", h["title"])],
            show="Hide",
            gates=deeper_gate,
        ),
        _component(
            "Back Arrow",
            "Button",
            {
                "version": 2,
                "onImage": BACK_ARROW_IMAGE,
                "offImage": BACK_ARROW_IMAGE,
                "buttonId": 1,
                "numButtonsInGroup": 1,
                "handleName": "Data",
                "gestureBehaviour": "Instant",
            },
            _size("choice_list.back_arrow_rect"),
            [("Data", f"FromGesture/{h['groups']}")],
            focus="Yes",
            show="Hide",
            gates=deeper_gate,
        ),
    ]
    for r in range(rows):
        row_param = h[f"row{r}"]
        cur_param = h[f"current{r}"]
        arr_param = h[f"arrow{r}"]
        gate_param = h[f"gate{r}"]
        children.append(
            _component(
                f"Row {r + 1}",
                keys()["row"],
                {"version": 1, "handleName": "Data"},
                (0, row_y0 + r * row_h, drawer_w, row_h),
                [
                    ("Data", f"FromGesture/{row_param}"),
                    ("Caption", f"WithName[]/{row_param}"),
                    ("Arrow", f"IndexedEnabling/1/2/{arr_param}"),
                    ("Current", f"IndexedEnabling/1/2/{cur_param}"),
                    ("NotCurrent", f"IndexedEnabling/0/2/{cur_param}"),
                ],
                focus="Yes",
                show="Hide",
                gates=(f"IndexedEnabling/1/2/{gate_param}",),
            )
        )
    for idx, (name, key, data_key, gate_key) in enumerate(
        (
            ("PREVIOUS", keys()["prev"], "prev", "hasPrev"),
            ("NEXT", keys()["next"], "next", "hasNext"),
        )
    ):
        children.append(
            _component(
                name,
                key,
                {"version": 1, "handleName": "Data"},
                (idx * pager_w, pager_y, pager_w, pager_h),
                [("Data", f"FromGesture/{h[data_key]}")],
                focus="Yes",
                show="Hide",
                gates=(f"IndexedEnabling/1/2/{h[gate_key]}",),
            )
        )
    return children


def build_popup_definition():
    """`nativeListOverlay`: the host's `MenuOverlay` bound to "Choice List Open" (closes on a tap beside the drawer and on `Focus Lost`), then the drawer (`_drawer_children`)
    in screen coordinates: the host draws it as a full-screen overlay over everything, its title is the host name of the gate handle."""
    h = _handles()
    screen_w, screen_h = _size("screen.width"), _size("screen.height")
    children = [
        _component(
            "overlay",
            "MenuOverlay",
            {"version": 1, "actions": focus_lost_actions(), "withNumbers": False, "handleName": "Data"},
            (0, 0, screen_w, screen_h),
            [("Data", h["open"])],
            focus="Yes",
        ),
        *_drawer_children(h),
    ]
    return {
        "version": 2,
        "actions": [],
        "backgroundData": _empty_background(),
        "ignoreMousePresses": True,
        "disableCoarseDataWheel": False,
        "componentsData": children,
    }


def popup_gate():
    """The skin key of the popup open flag (`Parameter N`), paired with `gate_strings` in `replacementStrings`."""
    return _handles()["open"]


def gate_strings():
    """The `replacementStrings` value of the open flag: three steps so the host closes the popup on a tap beside the drawer."""
    return ["-", "List", "-"]


def opener_definition(definition):
    """A hand-kept opener definition (plain JSON) as a list cell (`style.list_open_actions`): its pictures, with the ring, the actions and the opener Button of every list cell."""
    parts = [part for part in definition["componentsData"] if part["componentData"]["type"] not in ("Focus", "Button")]
    face = next((part["componentData"] for part in definition["componentsData"] if part["componentData"]["type"] == "Button"), None)
    pictured = face and face["data"]["onImage"] != TRANSPARENT_HIT
    opener = list_opener_button(name=face["name"], on=face["data"]["onImage"], off=face["data"]["offImage"]) if pictured else list_opener_button()
    return {**definition, "actions": list_open_actions(), "componentsData": [*parts, opener, focus_ring_part()] if pictured else [*parts, focus_ring_part(), opener]}


def build_skin_definitions(skins_dir=None):
    """Build the base list overlay definitions and export their PNG assets into `skins_dir`."""
    if skins_dir is not None:
        write_assets(skins_dir)
        write_transparent_hit(skins_dir)
    k = keys()
    return {
        k["row"]: build_row_definition(),
        k["prev"]: build_pager_definition(prev=True),
        k["next"]: build_pager_definition(prev=False),
        k["list"]: build_popup_definition(),
    }


if __name__ == "__main__":
    render_catalog()
