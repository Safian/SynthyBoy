# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""CHOICE LIST POPUP & PER-TITLE VARIANTS: the ONE native list component of the plugin.

Generates the base host-popup list definitions (`nativeListTrigger`, `nativeListRow_426x62`,
`nativeListPager_prev_213x62`, `nativeListPager_next_213x62`, `nativeListOverlay`) and their
arrow artwork from shared style tokens (`components/colors.json`, `components/sizes.json`) and
header-derived parameter indices (`components.native.host_params.host_params`), then runs
`retitle_popups` across the skin to emit per-title popups (`nativeListOverlay_<slug>` with
`WithName[<TITLE>]/Parameter 3871`) and retyped opener variants (`<opener>__<slug>`).
"""
import copy
import importlib.util
import json
import re
import sys
from pathlib import Path

_ROOT = str(Path(__file__).resolve().parents[3])
if _ROOT not in sys.path:
    sys.path.insert(0, _ROOT)

from components.native.button.button import TRANSPARENT_HIT, semibold, write_transparent_hit
from components.native.selector.selector import save_png_filter0
from components.style import (
    argb as _argb,
    focus_ring_data,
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
TITLES = COMPONENT_DIR / "titles.json"
TEMPLATES = COMPONENT_DIR / "templates.json"

TRIGGER_KEY = "nativeListTrigger"
ROW_KEY = "nativeListRow_426x62"
PAGER_PREV_KEY = "nativeListPager_prev_213x62"
PAGER_NEXT_KEY = "nativeListPager_next_213x62"
BASE_POPUP = "nativeListOverlay"
POPUP_PREFIX = BASE_POPUP + "_"
VARIANT_SEPARATOR = "__"
LEGACY_POPUPS = ("nativeListOverlaySource",)
TITLE_PATTERN = re.compile(r"^[A-Z0-9 +\-]{1,31}$")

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
    image = Image.new("RGBA", (drawer_w, drawer_h), _rgba("choice_list.panel"))
    pen = ImageDraw.Draw(image)
    font = semibold(_size("choice_list.preview_font"))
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
        ry = 2 + idx * row_h
        fill = _rgba("text.value") if current else _rgba("text.icon", 215)
        pen.text((vx, ry + row_h // 2), label, fill=fill, font=font, anchor="lm")
        if opens:
            image.alpha_composite(row_arrow, (ax, ry + ay))
    pager_rel_y = _size("choice_list.pager_y") - _size("choice_list.drawer")[1]
    image.alpha_composite(render_pager_arrow(direction=-1), (px, pager_rel_y + py))
    image.alpha_composite(render_pager_arrow(direction=1), (pager_w + nx, pager_rel_y + ny))
    return image.convert("RGB")


def render_catalog(output_dir=IMG_DIR):
    """Write choice_list artwork and preview into `output_dir` (`components/native/choice_list/img/`)."""
    out = Path(output_dir)
    write_assets(out)
    preview = out / "choice-list-preview.png"
    render_sample().save(preview)
    return preview


def build_trigger_definition():
    actions = [
        {"version": 1, "onAction": trigger, "handler": "Show Overlay", "handleName": "Data", "additionalData": BASE_POPUP}
        for trigger in ("Mouse Down", "Enter Pressed")
    ]
    return {
        "version": 2,
        "actions": actions,
        "backgroundData": _empty_background(),
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": True,
        "componentsData": [
            _component("list open", "Button", _tap_button_data(handle="ListOpen", count=2), "0 0 1 1", show="Hide", bounds_type="Proportional"),
        ],
    }


def build_row_definition():
    _, _, drawer_w, _ = _size("choice_list.drawer")
    row_h = _size("choice_list.row_height")
    full = (0, 0, drawer_w, row_h)
    value_rect = _size("choice_list.value_rect")
    arrow_rect = _size("choice_list.row_arrow_rect")
    return {
        "version": 2,
        "actions": [{"version": 1, "onAction": "Enter Pressed", "handler": "Toggle Switch", "handleName": "Data", "additionalData": ""}],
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
                {"version": 1, "textStyle": _text_style("font.style.semibold"), "type": "Value", "handleName": "Data"},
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
    row_h = _size("choice_list.row_height")
    full = (0, 0, pager_w, row_h)
    arrow_rect = _size("choice_list.pager_prev_arrow_rect" if prev else "choice_list.pager_next_arrow_rect")
    image = PAGER_PREV_IMAGE if prev else PAGER_NEXT_IMAGE
    return {
        "version": 2,
        "actions": [{"version": 1, "onAction": "Enter Pressed", "handler": "Toggle Switch", "handleName": "Data", "additionalData": ""}],
        "backgroundData": _empty_background(),
        "ignoreMousePresses": False,
        "disableCoarseDataWheel": True,
        "componentsData": [
            _component("Focus", "Focus", focus_ring_data(), full, when="WhenFocussed"),
            _component("Arrow", "Image", {"version": 2, "imageType": "Regular", "colour": _native_color("transparent"), "image": image}, arrow_rect),
            _component("Tap", "Button", _tap_button_data(), full),
        ],
    }


def _popup_handles():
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


def build_popup_definition():
    h = _popup_handles()
    screen_w, screen_h = _size("screen.width"), _size("screen.height")
    drawer_rect = _size("choice_list.drawer")
    _, _, drawer_w, _ = drawer_rect
    rows = _size("choice_list.rows")
    row_y0 = _size("choice_list.row_y")
    row_h = _size("choice_list.row_height")
    pager_y = _size("choice_list.pager_y")
    pager_w = _size("choice_list.pager_width")
    deeper_gate = (f"IndexedEnabling/1/2/{h['deeper']}",)

    children = [
        _component(
            "overlay",
            "MenuOverlay",
            {
                "version": 1,
                "actions": [{"version": 1, "onAction": "Focus Lost", "handler": "Focus Lost", "handleName": "Focus Lost", "additionalData": ""}],
                "withNumbers": False,
                "handleName": "Data",
            },
            (0, 0, screen_w, screen_h),
            [("Data", h["open"])],
            focus="Yes",
        ),
        _component(
            "panel",
            "Image",
            {"version": 2, "imageType": "Regular", "colour": _argb("choice_list.panel"), "image": ""},
            drawer_rect,
        ),
        _component(
            "Title Deeper",
            "Label",
            {"version": 1, "textStyle": _text_style("font.style.semibold"), "type": "Value", "handleName": "Data"},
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
                ROW_KEY,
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
            ("PREVIOUS", PAGER_PREV_KEY, "prev", "hasPrev"),
            ("NEXT", PAGER_NEXT_KEY, "next", "hasNext"),
        )
    ):
        children.append(
            _component(
                name,
                key,
                {"version": 1, "handleName": "Data"},
                (idx * pager_w, pager_y, pager_w, row_h),
                [("Data", f"FromGesture/{h[data_key]}")],
                focus="Yes",
                show="Hide",
                gates=(f"IndexedEnabling/1/2/{h[gate_key]}",),
            )
        )
    return {
        "version": 2,
        "actions": [],
        "backgroundData": _empty_background(),
        "ignoreMousePresses": True,
        "disableCoarseDataWheel": False,
        "componentsData": children,
    }


def build_skin_definitions(skins_dir=None):
    """Build the base list definitions and export their PNG assets into `skins_dir`."""
    if skins_dir is not None:
        write_assets(skins_dir)
        write_transparent_hit(skins_dir)
    return {
        TRIGGER_KEY: build_trigger_definition(),
        ROW_KEY: build_row_definition(),
        PAGER_PREV_KEY: build_pager_definition(prev=True),
        PAGER_NEXT_KEY: build_pager_definition(prev=False),
        BASE_POPUP: build_popup_definition(),
    }


def load_titles():
    return json.loads(TITLES.read_text(encoding="utf-8"))


def slug_of(title):
    return re.sub(r"[^a-z0-9]+", "_", title.lower()).strip("_")


def check_titles(table):
    """The rules of the title table (the C++ test applies the length rule too); returns the problems as text."""
    problems = []
    limit = table["maxLength"]
    seen = {}
    values = list(table["slots"].items()) + list(table["openers"].items())
    for name, title in values:
        if title is None:
            continue
        if len(title) > limit or not TITLE_PATTERN.match(title):
            problems.append(f"title of {name}: {title!r} is longer than {limit} characters or holds a character outside A-Z 0-9 space + -")
            continue
        other = seen.setdefault(slug_of(title), title)
        if other != title:
            problems.append(f"titles {other!r} and {title!r} share the slug {slug_of(title)!r}")
    return problems


def _get(obj, key):
    return next(value for k, value in obj if k == key)


def _put(obj, key, value):
    for index, (k, _) in enumerate(obj):
        if k == key:
            obj[index] = (key, value)
            return
    raise KeyError(key)


def _definitions(data):
    return _get(_get(data, "componentDefinitions"), "localComponentDefinitions")


def _actions(definition):
    for k, value in definition:
        if k == "actions":
            return value
    return []


def _show_overlay_actions(definition):
    return [action for action in _actions(definition) if dict(action).get("handler") == "Show Overlay"]


def _walk(node, visit):
    """Calls visit(instance) for every skin instance (an object with `componentData` and `handle remapping`) below `node`."""
    if isinstance(node, list) and node and all(isinstance(pair, tuple) and len(pair) == 2 for pair in node):
        keys = [k for k, _ in node]
        if "componentData" in keys:
            visit(node)
        for _, value in node:
            _walk(value, visit)
    elif isinstance(node, list):
        for value in node:
            _walk(value, visit)


def _instance_type(instance):
    return dict(_get(instance, "componentData")).get("type")


def _data_remap(instance):
    for k, remap in instance:
        if k == "handle remapping":
            for entry in _get(remap, "map"):
                if _get(entry, "key") == "Data":
                    return _get(entry, "value")
    return None


def _set_type(instance, new_type):
    component = _get(instance, "componentData")
    _put(component, "type", new_type)


def resolve_title(table, enclosing, opener, instance):
    """(found, title) of an opener instance: the slot of the host parameter its Data remap names, in `slots`, else `enclosing/opener`, else `opener` in `openers`."""
    from components.native.host_params.host_params import slot_of_parameter

    data = _data_remap(instance)
    match = re.search(r"Parameter (\d+)$", data) if isinstance(data, str) else None
    slot = slot_of_parameter(int(match.group(1))) if match else -1
    if slot >= 0 and str(slot) in table["slots"]:
        return True, table["slots"][str(slot)]
    for key in (f"{enclosing}/{opener}", opener):
        if key in table["openers"]:
            return True, table["openers"][key]
    return False, None


def _skin_format():
    """scripts/skin-format.py, the one module instance (the sync registers its own as `skin_format`: its `Obj` class is the one the skin data is made of)."""
    module = sys.modules.get("skin_format")
    if module is None:
        spec = importlib.util.spec_from_file_location("skin_format", Path(_ROOT) / "scripts" / "skin-format.py")
        module = importlib.util.module_from_spec(spec)
        sys.modules["skin_format"] = module
        spec.loader.exec_module(module)
    return module


def template_entries():
    """[(key, file, after, value or None)] of the store (value None: made by a component builder)."""
    entries = []
    for entry in _get(_skin_format().loads(TEMPLATES.read_text(encoding="utf-8")), "templates"):
        value = next((v for k, v in entry if k == "value"), None)
        entries.append((_get(entry, "key"), _get(entry, "file"), _get(entry, "after"), value))
    return entries


def template_keys():
    """The definition keys the sync must not write into the skin: the openers that only exist to be copied."""
    return {key for key, _, _, _ in template_entries()}


def retitle_popups(files, built=None):
    """Generates the popups, the opener variants and retypes the instances. `files`: {file name: skin data (skin-format Obj)}; mutates it. `built`: the
    definitions of every component builder ({key: Obj}), the source of the templates the builders make. The openers that exist only to be copied (the
    template store, templates.json) are not in `files`: their copies are inserted after the live definition each template follows. Raises SystemExit
    when an opener instance has no entry in titles.json, or when a template is instantiated directly (it belongs into the skin then)."""
    from components.native.host_params.host_params import parameter

    popup_handle = parameter("kChoiceListOpen")
    table = load_titles()
    problems = check_titles(table)
    if problems:
        raise SystemExit("choice_list: titles.json: " + "; ".join(problems))

    Obj = _skin_format().Obj
    templates = {}
    template_order = []
    for key, file_name, after, value in template_entries():
        if value is None:
            if built is None or key not in built:
                raise SystemExit(f"choice_list: template {key} is marked builder but no component builder makes it")
            value = copy.deepcopy(built[key])
        if file_name not in files:
            raise SystemExit(f"choice_list: template {key}: the skin file {file_name} does not exist")
        templates[key] = (file_name, after, Obj([("key", key), ("value", value)]))
        template_order.append(key)

    where = {}
    for name, data in files.items():
        if "componentDefinitions" in dict(data):
            for item in _definitions(data):
                where[_get(item, "key")] = name
    for key, (file_name, _, _) in templates.items():
        if key in where:
            raise SystemExit(f"choice_list: {key} is a template and also a skin definition")
        where[key] = file_name
    generated = {
        key
        for key in where
        if key.startswith(POPUP_PREFIX)
        or key in LEGACY_POPUPS
        or (VARIANT_SEPARATOR in key and key.rpartition(VARIANT_SEPARATOR)[0] in where)
    }
    base_of = {key: key.rpartition(VARIANT_SEPARATOR)[0] for key in generated if VARIANT_SEPARATOR in key and not key.startswith(POPUP_PREFIX)}
    popup_template = None
    definitions = {}
    for name, data in files.items():
        if "componentDefinitions" not in dict(data):
            continue
        items = _definitions(data)
        kept = []
        for item in items:
            key = _get(item, "key")
            if key in generated:
                continue
            kept.append(item)
            definitions[key] = (name, item)
            if key == BASE_POPUP:
                popup_template = _get(item, "value")
        items[:] = kept
    for key, (file_name, _, item) in templates.items():
        definitions[key] = (file_name, item)
    if popup_template is None:
        raise SystemExit(f"choice_list: the base popup {BASE_POPUP} is missing")

    openers = {
        key
        for key, (_, item) in definitions.items()
        if any(dict(action).get("additionalData") == BASE_POPUP for action in _show_overlay_actions(_get(item, "value")))
    }
    for key in templates:
        if key not in openers:
            raise SystemExit(f"choice_list: template {key} is not an opener of {BASE_POPUP}")

    needed = {}
    missing = []

    def retype(enclosing):
        def visit(instance):
            kind = _instance_type(instance)
            opener = base_of.get(kind, kind)
            if opener not in openers:
                return
            found, title = resolve_title(table, enclosing, opener, instance)
            if not found:
                missing.append(f"{enclosing}: {dict(_get(instance, 'componentData')).get('name')!r} ({opener}, Data {_data_remap(instance)})")
                return
            if title is None:
                if opener in templates:
                    missing.append(f"{enclosing}: {dict(_get(instance, 'componentData')).get('name')!r} uses the template {opener} directly (a template without a title belongs into the skin)")
                    return
                _set_type(instance, opener)
                return
            variant = f"{opener}{VARIANT_SEPARATOR}{slug_of(title)}"
            needed[(opener, title)] = variant
            _set_type(instance, variant)

        return visit

    for name, data in files.items():
        for k, value in data:
            if k == "componentDefinitions":
                for item in _definitions(data):
                    _walk(_get(item, "value"), retype(_get(item, "key")))
            else:
                _walk(value, retype("top"))
    for key, (_, _, item) in templates.items():
        _walk(_get(item, "value"), retype(key))
    if missing:
        raise SystemExit("choice_list: no title entry in titles.json (slots by Data handle, openers by definition) for:\n  " + "\n  ".join(missing))
    unused = [key for key in template_order if not any(opener == key for opener, _ in needed)]
    if unused:
        raise SystemExit("choice_list: templates without a live copy (delete them from templates.json): " + ", ".join(unused))

    titles = sorted({title for _, title in needed})
    popups = {}
    for title in titles:
        popup = copy.deepcopy(popup_template)
        retargeted = 0

        def retarget(instance):
            nonlocal retargeted
            remap = [r for k, r in instance if k == "handle remapping"]
            for entry in (_get(remap[0], "map") if remap else []):
                if _get(entry, "key") == "Data" and _get(entry, "value") == popup_handle:
                    _put(entry, "value", f"WithName[{title}]/{popup_handle}")
                    retargeted += 1

        _walk(popup, retarget)
        if retargeted != 1:
            raise SystemExit(f"choice_list: {BASE_POPUP} binds {popup_handle} {retargeted} times, expected the MenuOverlay once")
        popups[title] = [("key", f"{POPUP_PREFIX}{slug_of(title)}"), ("value", popup)]

    # Where the copies go: after the definition they were cloned from; a template is not in the skin, so its copies follow the live definition it followed
    # (`after`) and the copies already placed there, in the order of the store.
    placed = {}

    def insert(file_name, after, new_items):
        items = _definitions(files[file_name])
        at = 0 if after is None else next(i for i, item in enumerate(items) if _get(item, "key") == after) + 1
        at += placed.get((file_name, after), 0)
        items[at:at] = new_items
        placed[(file_name, after)] = placed.get((file_name, after), 0) + len(new_items)

    popup_file, _ = definitions[BASE_POPUP]
    any_item = _definitions(files[popup_file])[0]
    insert(popup_file, BASE_POPUP, [type(any_item)(popups[title]) for title in titles])

    def copies(opener):
        out = []
        for (base, title), variant in sorted(needed.items(), key=lambda pair: pair[1]):
            if base != opener:
                continue
            definition = copy.deepcopy(_get(definitions[opener][1], "value"))
            for action in _show_overlay_actions(definition):
                _put(action, "additionalData", f"{POPUP_PREFIX}{slug_of(title)}")
            out.append(type(any_item)([("key", variant), ("value", definition)]))
        return out

    for opener in sorted({o for o, _ in needed} - set(templates)):
        insert(definitions[opener][0], opener, copies(opener))
    for key in template_order:
        file_name, after, _ = templates[key]
        insert(file_name, after, copies(key))


if __name__ == "__main__":
    render_catalog()
