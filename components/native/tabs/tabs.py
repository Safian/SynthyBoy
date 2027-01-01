# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The repeating tabs of skin/TUI.json (LFO 1..10, RND 1..4, Env 1..6, Osc A..D, Noise, Filter 1/2, Note, Velo, Mixer) and the Arp, Master, Tuning and Voice tabs: one tab builder per shape, a table of instances each.

scripts/sync-skin-from-components.py writes the tabs built here into skin/TUI.json (registry kind "tabs": a tab is replaced by its `tabName`, the order of the file stays).
A fix to a shape is made once in its builder; an instance differs from its siblings only by a row of its table (name, function key, view id, handles).
The page markers (`Overlay Marker`, `Overlay Instance`, the sentinel) and `Screen Top` stand in the order the host needs (docs/dsp-knowledge/skin-host-behaviour.md):
an opaque `Screen Top` goes in front of the markers.
"""

import re
from pathlib import Path

from components.style import argb, native_color
BACKGROUNDS_MANIFEST = Path(__file__).resolve().parents[3] / "shell-mpc" / "overlay" / "backgrounds_manifest.h"

# ---- The handles of the tabs: the C++ symbol of each, resolved to its host index (`Parameter N`) by components/native/host_params ----
OVERLAY_INSTANCE = "hostmap::kOverlayIndex"   # internal parameter id outside the native UI bank
NATIVE_HANDLES = {   # name -> offset expression of shell-mpc/native_ui_params.h
    "lfo_title": "kLfoBase + lfo::kShape", "lfo_layout": "kLfoBase + lfo::kLayout", "rnd_layout": "kRndLayout", "lfo_targets": "kLfoTargetsAction",
    "env_view": "kEnvView", "env_targets": "kEnvFields + env::Targets", "env_fit": "kEnvFields + env::Fit",
    "mod_view": "kModTargets + targets::kView",
    "osc_base": "kOscBase", "osc_visibility": "kOscBase + osc::kVisibility", "osc_detail": "kOscDetail", "osc_root_load_view": "kOscRootLoadView",
    "osc_wave_view": "kOscWaveView", "osc_wave_view_shown": "kOscWaveViewShown",
    "osc_missing": "nativeTextHandle (nativetext::OscMissingPage)", "osc_message": "nativeTextHandle (nativetext::OscMessage)",
    "filter_base": "kFilterBase", "curve_view": "kCurveView", "filter_formant": "kFilterValueBase + FilterFormantX", "curve_init": "kActionButton + actionbutton::CurveInit", "curve_undo": "kActionButton + actionbutton::CurveUndo",
    "curve_delete": "kActionButton + actionbutton::CurveDelete", "curve_targets": "kActionButton + actionbutton::CurveTargets",
    "used_more": "nativeTextHandle (nativetext::CurveUsedMore)", "used_empty": "nativeTextHandle (nativetext::CurveUsedEmpty)",
    **{f"{kind}{index}": f"nativeTextHandle (nativetext::{name}{index})" for index in range(4)
       for kind, name in (("used_dest", "CurveUsed"), ("used_faint", "CurveUsedFaint"), ("used_amount", "CurveUsedAmount"))},
    **{f"used_dest_present{index}": f"kTextGate + {3 + index}" for index in range(4)},   # the presence gates (exactly 0 or 1) of the used-by texts
    **{f"used_row_present{index}": f"kTextGate + {7 + index}" for index in range(4)},
}
ENGINE_HANDLES = {   # name -> engine key (docs/params.json)
    "static": "master.volume",   # the host parameter a text-only Label binds as its (unused) Data handle
    "glide_time": "master.portamento.time",
    "filter1_on": "filter1.on", "filter2_on": "filter2.on",
    "note_legato": "curve.note.legato", "velocity_legato": "curve.velocity.legato",
}
_RESOLVED = {}


def handle(name):
    """The skin handle `Parameter N` of the tab handle `name` (NATIVE_HANDLES / ENGINE_HANDLES / "overlay"); everything is resolved once, with the header probe."""
    if not _RESOLVED:
        from components.native.host_params import host_params
        native = host_params.parameters(*NATIVE_HANDLES.values())
        engine = host_params.engine_parameters(*ENGINE_HANDLES.values())
        _RESOLVED.update({key: native[expression] for key, expression in NATIVE_HANDLES.items()})
        _RESOLVED.update({key: engine[expression] for key, expression in ENGINE_HANDLES.items()})
        _RESOLVED["overlay"] = host_params.internal_parameters(OVERLAY_INSTANCE)[OVERLAY_INSTANCE]
    return _RESOLVED[name]


def _bounds(rect, hw="No", show="Show", gates=None):
    """Image components carry bounds version 1 (no invalidating handles); everything else version 2."""
    if gates is None:
        return {"version": 1, "acceptsHWFocus": hw, "showWhenDataModelInvalid": show, "whenVisible": "Always", "boundsType": "Absolute", "bounds": rect}
    return {"version": 2, "acceptsHWFocus": hw, "showWhenDataModelInvalid": show, "whenVisible": "Always", "boundsType": "Absolute", "bounds": rect,
            "additionalInvalidatingHandles": list(gates)}


def _component(name, type_name, data, remap, bounds):
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": type_name, "data": data},
            "handle remapping": {"version": 1, "map": [{"key": key, "value": value} for key, value in remap]}, "bounds": bounds}


def _layer(name, type_name, remap=(), hw="No", show="Show", gates=(), rect="0 0 1280 628"):
    """A full-page native layer (`...Screen`, `...ScreenTop`, a header or an editor)."""
    return _component(name, type_name, {"version": 1, "handleName": "Data"}, remap, _bounds(rect, hw, show, gates))


def _image(name, image, rect, show="Show", gates=None):
    return _component(name, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": image}, (), _bounds(rect, show=show, gates=gates))


def _label(name, size, colour, justification, kind, handle, rect, gates, show, text=None):
    style = {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Bold", "height": size}, "colour": colour,
             "justification": justification, "case": "Original"}
    data = {"version": 1, "textStyle": style, "type": kind, "handleName": "Data"}
    if text is not None:
        data["text"] = text
    return _component(name, "Label", data, [("Data", handle)], _bounds(rect, show=show, gates=gates))


def _marker_left(view, rect):
    return _image(f"Overlay Marker {view} left", f"overlay_marker_{view}_left.png", rect)


def _marker_right(view, rect):
    return _image(f"Overlay Marker {view} right", f"overlay_marker_{view}_right.png", rect)


def _marker_instance(view, rect):
    data = {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": "overlay_instance_6x6.png", "numFrames": 33, "handleName": "Data"}
    return _component(f"Overlay Instance {view}", "Image", data, [("Data", handle("overlay"))], _bounds(rect, show="Hide"))


def _sentinel_rows():
    """Use the same tab coordinates and colour as the host framebuffer reader."""
    rows = re.findall(r'\{ "(\w+)", "[^"]*", "[^"]*", (\d+), (\d+), 0x([0-9a-f]{6})u \}', BACKGROUNDS_MANIFEST.read_text(encoding="utf-8"))
    if not rows:
        raise ValueError(f"no background tab found in {BACKGROUNDS_MANIFEST}")
    return {view: (x, y, colour) for view, x, y, colour in rows}


def sentinel_colours():
    return {view: colour for view, (_, _, colour) in _sentinel_rows().items()}


def sentinel_picture(view):
    """The sentinel picture of a view: `sentinel_<rrggbb>.png`, a 5 x 5 square of the view's sentinel colour. The plugin reads the colour back from the host framebuffer; the views
    that share a colour share the ONE picture (the page is told apart by its marker pictures, never by the sentinel)."""
    return f"sentinel_{sentinel_colours()[view]}.png"


def write_sentinel_pictures(skins_dir):
    """Draws the sentinel picture of every colour of the manifest into `skins_dir` (the hand-kept tabs of skin/TUI.json name them by the same rule)."""
    from PIL import Image
    for colour in sorted(set(sentinel_colours().values())):
        Image.new("RGBA", (5, 5), "#" + colour).save(Path(skins_dir) / f"sentinel_{colour}.png")


def _sentinel(view):
    x, y, _ = _sentinel_rows()[view]
    rect = f"{x} {y} 5 5"
    return _image(f"Overlay Background Sentinel {view}", sentinel_picture(view), rect)


def _header_markers(view, y):
    """The three page markers in the header strip. They stand after the header controls: the focus ring of a control covers its whole cell and with it a marker below it."""
    return [_marker_left(view, f"33 {y} 6 6"), _marker_right(view, f"1241 {y} 6 6"), _marker_instance(view, f"45 {y} 6 6")]


def _tab(row, components):
    background = argb("surface.canvas")
    return {"version": 1, "tabName": row["tab"], "fnKeyIndex": row["fn"], "fnKeySubIndex": row["sub"],
            "componentDefinition": {"version": 2, "actions": [],
                                    "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": background, "image": ""},
                                                       "unfocussed": {"version": 1, "colour": background, "image": ""}},
                                    "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": components},
            "qlinkBoundsData": []}


# ---- LFO 1..10 and RND 1..4: the same tab, only the header type, the curve picture and the curve frame height differ ----
# row: tab name, function key / sub key, view id (marker, sentinel and instance names, picture names).
LFO_TABS = [{"tab": f"LFO {n}", "fn": 3 if n <= 8 else 4, "sub": n - 1 if n <= 8 else n - 9, "view": f"lfo{n}", "kind": "lfo"} for n in range(1, 11)]
RND_TABS = [{"tab": f"RND {n}", "fn": 4, "sub": n + 1, "view": f"rnd{n}", "kind": "rnd"} for n in range(1, 5)]
LFO_KINDS = {"lfo": {"curve": "curve_host_lfo.png", "frame": "8 60 956 384"}, "rnd": {"curve": "curve_host_rnd.png", "frame": "8 60 956 560"}}


def build_lfo_tab(row):
    kind, view, title = row["kind"], row["view"], row["tab"]
    spec = LFO_KINDS[kind]
    layout = handle("lfo_layout" if kind == "lfo" else "rnd_layout")
    header = [("Data", layout), ("HdrTitle", f"WithName[{title}]/{handle('lfo_title')}"), ("HdrTargets", f"FromGesture/{handle('lfo_targets')}")]
    # The controls and the shared TARGETS / MODULATIONS page are mutually exclusive.
    controls_gate = [f"IndexedEnabling/0/8/{handle('mod_view')}"]
    controls = (_layer("Screen Top", "lfoScreenTop", [("Data", handle("mod_view"))], hw="Children", show="Hide", gates=controls_gate) if kind == "lfo" else
                _layer("Screen Top", "rndNativeControls", [("Data", layout)], hw="Children", show="Hide", gates=controls_gate))
    keyboard = [_layer("Screen Top 3", "lfoScreenTop3")] if kind == "lfo" else []
    main_view = [f"RangedEnabling/1/6/7/{layout}"]   # not the shape editor, whose canvas is larger
    return _tab(row, [
        _image(f"Host Curve Frame {title}", spec["curve"], spec["frame"], show="Hide", gates=main_view),   # the controls above it have a clear ground, so the empty window stands before the first curve
        _layer("Screen", "lfoScreen", hw="Children"),
        controls,
        *_header_markers(view, 1),
        _layer(f"{title} Header", f"{kind}Header", header, hw="Children", show="Hide", gates=main_view, rect="0 0 1280 56"),
        _sentinel(view),
        *keyboard,
    ])


# ---- Env 1..6 ----
ENV_TABS = [{"tab": f"Env {n}", "fn": 2, "sub": n - 1, "view": f"env{n}"} for n in range(1, 7)]


def build_env_tab(row):
    view, title = row["view"], row["tab"]
    header = [("Data", handle("env_view")), ("HdrTitle", f"WithName[{title.upper()}]/{handle('env_targets')}"), ("HdrTargets", f"FromGesture/{handle('env_targets')}"), ("HdrFit", f"FromGesture/{handle('env_fit')}"),
              ("HdrTitleGate", f"IndexedEnabling/0/8/{handle('mod_view')}")]
    return _tab(row, [
        _image(f"Host Curve Frame {title}", "curve_host_env.png", "8 60 1264 338"),
        _layer("Screen", "envScreen", hw="Children"),
        *_header_markers(view, 1),
        _layer(f"{title} Header", "envHeader", header, hw="Children", show="Hide", rect="0 0 1280 56"),
        _sentinel(view),
        _layer("Screen Top", "envScreenTop"),
    ])


# ---- Osc A..D and Noise: the message labels of Noise stand wider and are gated by the noise type ----
OSC_TABS = [
    {"tab": "Osc A", "fn": 1, "sub": 0, "view": "osca"},
    {"tab": "Osc B", "fn": 1, "sub": 1, "view": "oscb"},
    {"tab": "Osc C", "fn": 1, "sub": 2, "view": "oscc"},
    {"tab": "Osc D", "fn": 1, "sub": 3, "view": "oscd"},
    {"tab": "Noise", "fn": 1, "sub": 4, "view": "oscnoise", "noise": True},
]


def osc_gates():
    return [f"RangedEnabling/0/2/14/{handle('osc_detail')}", f"RangedEnabling/0/6/8/{handle('mod_view')}"]


WAVE_VIEW_DISPLAY = (10, 62, 716, 334)   # the display of the Osc root page (shell-mpc/overlay/osc_model.h abcpage::kDisplay)
NOISE_DISPLAY = (10, 62, 952, 334)       # the one of the Noise page (abcpage::kNoiseDisplay)
WAVE_VIEW_INSET = 12   # the distance of the slot from the display frame (abcpage::kWaveViewInset)


def wave_view_slot():
    """The 56 px slot of the wave view radio group (`osc.wave_view`: oscmodel::abcpage::waveViewSlot, inside the bottom right corner of the display, WAVE_VIEW_INSET px from its frame): (x, y, w, h)."""
    from components.style import size
    row = size("button.skin_radio_rows")["oscWaveViewButtons"]
    width = len(row["texts"]) * row["size"][0]
    x, y, w, h = WAVE_VIEW_DISPLAY
    height = row["hit_twin"]["height"]
    return (x + w - WAVE_VIEW_INSET - width, y + h - WAVE_VIEW_INSET - height, width, height)


def _wave_view_radio(view):
    """The 2D / STACK radio group (`oscWaveViewButtons`, 32 px faces at the bottom of the slot) and its hit twin over the whole slot, both on the handle `kOscWaveView` (exact 0 / 1),
    shown while the plugin publishes `kOscWaveViewShown` = 1 (the root page of a wavetable display) on the root page of the tab."""
    x, y, w, h = wave_view_slot()
    gates = [f"IndexedEnabling/1/2/{handle('osc_wave_view_shown')}", *osc_gates()]
    remap = [("Data", handle("osc_wave_view"))]
    from components.style import size
    face = size("button.skin_radio_rows")["oscWaveViewButtons"]["size"][1]
    return [_component(f"Osc Wave View Buttons {view}", "oscWaveViewButtons", {"version": 1, "handleName": "Data"}, remap, _bounds(f"{x} {y + h - face} {w} {face}", "Yes", "Hide", gates)),
            _component(f"Osc Wave View Hit {view}", "oscWaveViewHit", {"version": 1, "handleName": "Data"}, remap, _bounds(f"{x} {y} {w} {h}", "No", "Hide", gates))]


PLAY_OPENERS = {name: f"kScreenOpener + screenlist::Play + choicelist::ChoiceList::{code} - 1" for name, code in (("source", "PlaySource"), ("route", "PlayOscRoute"))}


def play_osc_controls():
    """Only the selected source is visible. Its power and dials use the same keys as Mixer."""
    from components.native.host_params import host_params as host

    sources = ("osc1", "osc2", "osc3", "osc4", "noise")
    keys = [(f"{s}.on", f"{s}.level", "noise.filter" if s == "noise" else f"{s}.pan") for s in sources]
    engine = host.engine_parameters(*(key for row in keys for key in row))
    native = host.parameters("kPlayOsc", "kPlayOscSource", "kPlayOscType", "kPlayOscRoute", *PLAY_OPENERS.values())
    selector = host.internal_parameters("hostmap::kPlayBase")["hostmap::kPlayBase"]
    layout = native["kPlayOsc"]
    opener = {name: ("ListOpen", "ResetOnGestureEnd/" + native[symbol]) for name, symbol in PLAY_OPENERS.items()}
    power = {"version": 2, "onImage": "play_header_power_on.png", "offImage": "play_header_power_off.png",
             "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data", "gestureBehaviour": "Instant"}
    for index, (on, level, pan) in enumerate(keys):
        name = "Play Native OSC " + ("Osc A", "Osc B", "Osc C", "Osc D", "Noise")[index] + " "
        gates = [f"RangedEnabling/1/9/10/{layout}", f"RangedEnabling/0/18/33/{handle('overlay')}",
                 f"IndexedEnabling/{index}/{len(keys)}/{selector}"]
        active = [(f"NativeActiveGate{i}", f"IndexedEnabling/{i}/2/{engine[on]}") for i in range(2)]
        yield _component(name + "power", "Button", power, [("Data", engine[on]), *active],
                         _bounds("0 0 56 56", "Yes", "Hide", gates))
        yield _layer(name + "routing", "NativeActive playOscRouteHeader",
                     [("Data", native["kPlayOscRoute"]), *active, opener["route"]], "Children", "Hide", gates, "344 0 72 56")
        yield _layer(name + "source", "NativeActive playOscSourceTitled",
                     [("Data", native["kPlayOscSource"]), ("TypeName", native["kPlayOscType"]), *active, opener["source"]],
                     "Children", "Hide", gates, "8 384 408 60")
        yield _layer(name + "pan", "NativeActive playOscPanDial", [("Data", engine[pan]), ("Caption", layout), *active],
                     "Yes", "Hide", gates, "216 452 200 168")
        yield _layer(name + "level", "NativeActive playOscLevelDial",
                     [("Data", engine[level]), ("Caption", "WithName[LEVEL]/" + engine[level]), *active],
                     "Yes", "Hide", gates, "8 452 200 168")


def _osc_output_dials(row):
    from components.native.host_params import host_params
    from components.style import size

    noise = row.get("noise")
    owner = "noise" if noise else f"osc{row['sub'] + 1}"
    numbers = host_params.engine_parameters(f"{owner}.pan", f"{owner}.level")
    for geometry in size("level.skin_osc_layers").values():
        parameter = geometry["parameter"]
        binding = numbers[f"{owner}.{parameter}"]
        caption = f"WithName[{parameter.upper()}]/{binding}"
        dial = f"oscNativeOutputDial_{parameter}"
        rect = " ".join(map(str, geometry["rect"]))
        for state, prefix, hw in ((1, "NativeInactive ", "No"), (2, "", "Yes")):
            gates = [f"IndexedEnabling/{state}/3/{handle('osc_visibility')}", *osc_gates()]
            name = f"Osc output {parameter}" + (" disabled" if prefix else "")
            yield _layer(name, prefix + dial, [("Data", binding), ("Caption", caption)], hw, "Hide", gates, rect)
            if prefix:   # the page's veil lies below this dial: the dial carries its own, as dark as the rest of an oscillator that is off
                yield _image(f"Osc output {parameter} off veil", "osc_off_veil.png", rect, show="Hide", gates=gates)


def build_osc_tab(row):
    view = row["view"]
    if row.get("noise"):
        noise_page = f"IndexedEnabling/4/5/{handle('osc_base')}"   # the Noise page of the oscillator bank
        graph_x, graph_y, graph_width, _ = NOISE_DISPLAY
        missing = {"rect": f"{graph_x} {graph_y} {graph_width} 48", "gates": osc_gates() + [noise_page]}
        message = {"rect": f"{graph_x} 252 {graph_width} 40", "gates": osc_gates() + [f"IndexedEnabling/0/2/{handle('osc_root_load_view')}", noise_page]}
    else:
        graph_x, graph_y, graph_width, _ = WAVE_VIEW_DISPLAY
        missing = {"rect": f"{graph_x} {graph_y} {graph_width} 48", "gates": osc_gates()}
        message = {"rect": f"{graph_x} 252 {graph_width} 40", "gates": osc_gates()}
    return _tab(row, [
        _layer("Screen", "oscNoiseScreen" if row.get("noise") else "oscScreen", hw="Children"),
        # Above the ground of the modulation editor, in the clear strip over the header faces like on every page, where the frame of a Q-Link bank does not come.
        _marker_left(view, "33 1 6 6"), _marker_right(view, "1241 1 6 6"), _marker_instance(view, "45 1 6 6"),
        *_osc_output_dials(row),
        _label("Native Osc Missing Page", 22.0, argb("theme.neon.negative"), "horizontallyCentred verticallyCentred", "Value", handle("osc_missing"), missing["rect"], missing["gates"], "Show"),
        _label("Native Osc Message", 24.3, argb("text.caption"), "horizontallyCentred verticallyCentred", "Value", handle("osc_message"), message["rect"], message["gates"], "Show"),
        *([] if row.get("noise") else _wave_view_radio(view)),
        _sentinel(view),
        *([] if row.get("noise") else [_layer("Screen Top", "oscScreenTop")]),
    ])


# ---- Filter 1 / 2: the filter-on flag (`on`) gates the veil ----
FILTER_TABS = [{"tab": "Filter 1", "fn": 7, "sub": 0, "view": "filter1", "on": "filter1_on"},
               {"tab": "Filter 2", "fn": 7, "sub": 1, "view": "filter2", "on": "filter2_on"}]


def build_filter_tab(row):
    view, title = row["view"], row["tab"]
    return _tab(row, [
        _image(f"Host Curve Frame {title}", "curve_host_env.png", "8 60 1264 338"),
        _layer("Screen", "filterScreen", hw="Children"),
        *_header_markers(view, 1),
        _sentinel(view),
        _image("Off veil", "osc_off_veil.png", "8 408 1264 216", show="Hide",
               gates=[f"IndexedEnabling/0/2/{handle(row['on'])}", f"IndexedEnabling/0/8/{handle('mod_view')}", f"RangedEnabling/1/2/5/{handle('filter_base')}"]),
    ])


# ---- Note / Velo: the filter curve editors (the "used by" list is four rows) ----
# row: `glide_page` is the page index in the glide gate, `glide_param` the parameter of the glide gate, `dot` the "used by" dot picture.
CURVE_TABS = [
    {"tab": "Note", "fn": 7, "sub": 2, "view": "filternote", "glide": "note", "glide_page": 3, "glide_param": "note_legato", "title": "NOTE CURVE", "dot": "curve_dot_note.png",
     "curve": "curve_host_note.png", "modulation_page": 4},
    {"tab": "Velo", "fn": 7, "sub": 3, "view": "filtervelo", "glide": "velocity", "glide_page": 4, "glide_param": "velocity_legato", "title": "VELOCITY CURVE", "dot": "curve_dot_velo.png",
     "curve": "curve_host_velo.png", "modulation_page": 4},
]
def used_gate():
    return f"RangedEnabling/3/4/5/{handle('curve_view')}"


def _used_row(index, dot, y):
    dest, amount = (24.3, argb("text.value"), "left verticallyCentred"), (22.8, argb("text.caption"), "right verticallyCentred")
    faint = (24.3, argb("theme.neon.textFaint"), "left verticallyCentred")
    return [
        # Amount is present for every occupied row. Only active rows have a bright destination.
        _component(f"Curve Native Used Dot {index}", "Image",
                   {"version": 2, "imageType": "FilmStrip", "colour": native_color("transparent"), "image": dot, "numFrames": 2, "handleName": "Data"},
                   [("Data", handle(f"used_dest_present{index}"))],
                   _bounds(f"978 {y + 15} 6 6", show="Hide", gates=[f"IndexedEnabling/1/2/{handle(f'used_row_present{index}')}"])),
        _label(f"Curve Native Used Dest {index}", *dest, "Value", handle(f"used_dest{index}"), f"990 {y} 184 36", [used_gate()], "Show"),
        _label(f"Curve Native Used Dest Faint {index}", *faint, "Value", handle(f"used_faint{index}"), f"990 {y} 184 36", [used_gate()], "Show"),
        _label(f"Curve Native Used Amount {index}", *amount, "Value", handle(f"used_amount{index}"), f"1176 {y} 96 36", [used_gate()], "Show"),
    ]


def build_curve_tab(row):
    view, title = row["view"], row["tab"]
    gate = [f"IndexedEnabling/0/8/{handle('mod_view')}"]
    header = [("Data", handle("curve_view")), ("HdrTitle", f"WithName[{row['title']}]/{handle('curve_view')}"), *((key, f"FromGesture/{handle(name)}") for key, name in (("HdrInit", "curve_init"), ("HdrUndo", "curve_undo"), ("HdrDelPoint", "curve_delete"), ("HdrTargets", "curve_targets"))), ("HdrTitleGate", gate[0])]
    used = []
    for index in range(4):
        used += _used_row(index, row["dot"], 326 + 36 * index)
    return _tab(row, [
        _image(f"Host Curve Frame {title}", row["curve"], "8 60 956 452"),
        _layer("Native Modulation Editor", "nativeModulationEditor", [("Data", handle("mod_view"))], hw="Children", show="Hide",
               gates=[f"IndexedEnabling/{row['modulation_page']}/8/{handle('mod_view')}"]),
        _layer(f"Filter Native Glide {row['glide']}", "curveEditNumber_140x56", [("Data", handle("glide_time")), ("Caption", f"WithName[TIME]/{handle('glide_time')}")], hw="Yes", show="Hide",
               gates=[f"IndexedEnabling/{row['glide_page']}/5/{handle('curve_view')}", f"IndexedEnabling/1/2/{handle(row['glide_param'])}"], rect="979 154 140 56"),
        _layer("Filter Native Curve Surface", "filterNativeCurveSurface", [("Data", handle("curve_view"))], hw="Children", show="Hide", gates=[used_gate()]),
        *_header_markers(view, 1),
        _layer(f"{title} Header", "curveHeader", header, hw="Children", show="Hide", rect="0 0 1280 56"),
        *used,
        _label("Curve Native Used More", 22.8, argb("text.caption"), "left verticallyCentred", "Value", handle("used_more"), "990 470 282 26", [used_gate()], "Show"),
        _label("Curve Native Used Empty", 22.8, argb("text.caption"), "horizontallyCentred verticallyCentred", "Value", handle("used_empty"), "976 326 296 72", [used_gate()], "Show"),
        _sentinel(view),
    ])


# ---- Mixer: ten instances of one strip, with four structural variants ----
MIXER_STRIPS = [("A", "osc1", "source"), ("B", "osc2", "source"), ("C", "osc3", "source"),
                ("D", "osc4", "source"), ("NOISE", "noise", "source"), ("F1", "filter1", "filter"),
                ("F2", "filter2", "filter"), ("BUS 1", "bus1", "bus"), ("BUS 2", "bus2", "bus"),
                ("MAIN", "master", "master")]
MIXER_TABS = [{"tab": "Mix", "fn": 6, "sub": 0}]


def build_mixer_tab(row):
    from components.style import size
    from components.native.host_params import host_params as host
    from components.native.button.button import button, STATE_HIT
    from components.native.fader.fader import create_fader_instance
    from components.native.meter.meter import meter_data, stereo_meter_assets
    from components.native.solo_mute.solo_mute import ASSET_SOLO_STATES, ASSET_MUTE_STATES, ASSET_FX_STATES

    ground = size("mixer_strip.ground")
    w, h = ground["size"]
    # The native aperture/Q-touch layout and host placement share these constants.
    geometry = (BACKGROUNDS_MANIFEST.parent / "mixer_ui.h").read_text(encoding="utf-8")
    dims = dict((key, int(value)) for key, value in re.findall(r"kStrip(X|Y|W|H|Span) = (\d+)", geometry))
    if (w, h) != (dims["W"], dims["H"]):
        raise ValueError("Mixer ground and native aperture sizes differ")
    fields = ("pan", "bus1_send", "bus2_send")
    engine_keys = ["main.fx_bypass", "direct.level"]
    native_keys = []
    count = len(MIXER_STRIPS)
    for i, (_, prefix, kind) in enumerate(MIXER_STRIPS):
        engine_keys.append(prefix + (".volume" if kind == "master" else ".level"))
        if kind != "master":
            engine_keys.append(prefix + ".destination")
            native_keys.append(f"kMixerControl + mixer::kSolo + {i}")
        if kind in ("source", "filter"):
            engine_keys.extend(prefix + "." + field for field in fields)
        if kind == "source":
            engine_keys.append(prefix + ".on")
        native_keys.extend([f"kMixerControl + mixer::kMute + {i}", f"kMixerSoloVisual + {i}", f"kMixerMuteVisual + {i}"])
        native_keys.extend(f"kMixerStereoBase + {f * count + i}" for f in range(6))
    engine = host.engine_parameters(*engine_keys)
    native = host.parameters(*native_keys)
    slot_handles, slots = host.slot_handles(), host.slot_parameters()
    root_gate = [f"RangedEnabling/0/18/33/{handle('overlay')}"]
    components = []
    for i, (title, prefix, kind) in enumerate(MIXER_STRIPS):
        base = f"Mixer Native {title} Strip"
        x, y = dims["X"] + (i * dims["Span"] + (count - 1) // 2) // (count - 1), dims["Y"]
        source = kind == "source"
        master = kind == "master"
        level = engine[prefix + (".volume" if master else ".level")]
        active = root_gate + ([f"IndexedEnabling/1/2/{engine[prefix + '.on']}"] if source else [])
        inactive = root_gate + ([f"IndexedEnabling/0/2/{engine[prefix + '.on']}"] if source else [])

        def rect(local):
            left, top, width, height = local
            return (x + left, y + top, width, height)

        def rect_text(local):
            return " ".join(map(str, rect(local)))

        def layer(suffix, definition, local, remap, focus="No", gates=root_gate):
            components.append(_layer(base + suffix, definition, remap, hw=focus, show="Hide", gates=gates, rect=rect_text(local)))

        layer("", f"mixerStrip{kind.title()}Frame", (0, 0, w, h), [("Data", level)])
        _, top, _, header_h = ground["header"]
        components.append(_label(base + " name", size("mixer_strip.font.header_host"), argb("text.value"),
                                 "horizontallyCentred verticallyCentred", "Text", level, rect_text((0, 0, w, top + header_h)), root_gate, "Hide", text=title))
        labels = (" FX Enable", " Master Mute") if master else (" Solo", " Mute")
        visuals = (native[f"kMixerSoloVisual + {i}"], native[f"kMixerMuteVisual + {i}"])
        controls = (engine["main.fx_bypass"] if master else native[f"kMixerControl + mixer::kSolo + {i}"], native[f"kMixerControl + mixer::kMute + {i}"])
        for label, image, target, box in zip(labels, (ASSET_FX_STATES if master else ASSET_SOLO_STATES, ASSET_MUTE_STATES), visuals, ground["boxes"]):
            data = {"version": 3, "knobType": "FilmStrip", "filmStrip": image, "invert": False, "dragOrientation": "None", "numFrames": 5, "handleName": "Data"}
            components.append(_component(base + label + " Visual", "Knob", data, [("Data", target)], _bounds(rect_text(box), "No", "Hide", root_gate)))
        for label, target, box in zip(labels, controls, ground["boxes"]):
            components.append(button(base + label + " Button", rect(box), STATE_HIT, remaps=[("Data", target)], gates=active))
        if not master:
            destination = engine[prefix + ".destination"]
            slot = slot_handles.index(int(destination.split()[-1]))
            if slots[slot] < 0:
                raise ValueError(f"Mixer destination {prefix} has no exported opener")
            layer(" destination", "mixerDestination56LabelStyle", ground["destination"], [("Data", destination), ("ListOpen", f"ResetOnGestureEnd/Parameter {slots[slot]}")], "Yes", active)
            if source:
                layer(" destination off", "mixerDestination56Inactive", ground["destination"], [("Data", destination)], "No", inactive)
        height = size("mixer_strip.fader.height_" + ("source" if kind in ("source", "filter") else kind))
        level_y = ground["level"][1]
        fader = (*ground["level"], size("mixer_strip.fader.width"), height)
        components.append(create_fader_instance(base + " level", f"mixerSliderLEVEL{height}LabelStyle", rect(fader), level, active, "Yes"))
        if source:
            components.append(create_fader_instance(base + " level off", f"mixerSliderLEVEL{height}Inactive", rect(fader), level, inactive, "No"))
        channel_w, gap = size("meter.stereo.channel_width"), size("meter.stereo.channel_gap")
        cap, cap_gap = size("meter.stereo.clip_height"), size("meter.stereo.clip_gap")
        signal_height = height - cap - cap_gap
        for side, channel in enumerate(("L", "R")):
            meter_x = ground["meter_x"] + side * (channel_w + gap)
            peak, hold, clip = (native[f"kMixerStereoBase + {field * count + i}"] for field in (side, 2 + side, 4 + side))
            data = meter_data(assets=stereo_meter_assets(signal_height))
            data.update(peakHandle="Peak" + channel, peakHoldHandle="Hold" + channel)
            components.append(_component(base + " Meter " + channel, "Meter", data, [("Peak" + channel, peak), ("Hold" + channel, hold)],
                                         _bounds(rect_text((meter_x, level_y + cap + cap_gap, channel_w, signal_height)), "No", "Hide", active)))
            data = meter_data(hold=False, assets=("mixer_meter_clip_idle.png", "mixer_meter_clip_peak.png"))
            data["peakHandle"] = "Clip" + channel
            components.append(_component(base + " Clip " + channel, "Meter", data, [("Clip" + channel, clip)],
                                         _bounds(rect_text((meter_x, level_y, channel_w, cap)), "No", "Hide", active)))
        if kind in ("source", "filter"):
            for field, suffix, caption, local in zip(fields, (" pan", " send1", " send2"),
                    ("PAN" if source else "F-PAN", "B1", "B2"), ground["slots"]):
                target = engine[prefix + "." + field]
                remap = [("Data", target), ("Caption", f"WithName[{caption}]/{target}")]
                layer(suffix, "mixerValue", local, remap, "Yes", active)
                if source:
                    layer(suffix + " off", "mixerValueInactive", local, remap, "No", inactive)
        if master:   # the level of the Direct Out bus, in the row of B2 under the shorter MAIN fader
            target = engine["direct.level"]
            layer(" direct", "mixerValue", ground["slots"][2], [("Data", target), ("Caption", f"WithName[DIRECT]/{target}")], "Yes", active)
    return _tab(row, components + _header_markers("mixer", 1) + [_sentinel("mixer")])


# ---- Arp: the ARP / SEQ page. The places are the ones the overlay draws and touches with (shell-mpc/ui/arp_native_layout.h) ----
ARP_TABS = [{"tab": "Arp", "fn": 0, "sub": 2, "view": "arpseq"}]
ARP_LAYOUT = Path(__file__).resolve().parents[3] / "shell-mpc" / "ui" / "arp_native_layout.h"


def _places(text):
    """{name: (x, y, w, h)} of the `constexpr Rect k<name>` constants of a layout header."""
    return {name: tuple(map(int, numbers.split(","))) for name, numbers in re.findall(r"constexpr Rect k(\w+) \{([\d, ]+)\};", text)}


def arp_places():
    """The places of arp_native_layout.h, and the first x and the width of a step column."""
    text = ARP_LAYOUT.read_text(encoding="utf-8")
    places = _places(text)
    numbers = {name: float(value) for name, value in re.findall(r"\bk(ColumnX|ColumnW|DialPitch) = ([\d.]+)", text)}
    return places, numbers


def header_power():
    """The power button beside the title of a page (the header row of the Osc pages has the same one)."""
    from components.native.selector.selector import HEADER_POWER
    return {"version": 2, "onImage": HEADER_POWER[0], "offImage": HEADER_POWER[1], "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data", "gestureBehaviour": "Instant"}


def build_arp_tab(row):
    from components.native.host_params import host_params as host
    from components.native.button.button import action_face  # noqa: F401  (the pictures come from the registered cells)
    view = row["view"]
    keys = ("on", "engine", "mode", "motion", "hold", "sync", "start", "rate", "rate_beat", "gate", "chance", "range", "shift", "transpose", "key_low", "key_high", "steps",
            "retrig", "beat_retrig", "step_action", "wrap", "fold", "fold_key", "vel_ramp", "vel_time", "vel_target")
    keys = {**{key: f"seq.{key}" for key in keys}, "global_swing": "master.swing", "swing_division": "master.swing_division"}
    resolved = host.engine_parameters(*keys.values())
    engine = {name: resolved[key] for name, key in keys.items()}
    fields = ("Step", "Note", "Velocity", "Length", "Lane", "Tab", "Previous", "Next", "More", "Offset", "Chance", "Random", "Strum", "StrumRandom", "Setup")
    symbols = {f: f"kSeqEditor + seqeditor::k{f}" for f in fields + ("View", "PreviousOn", "NextOn", "PageText", "StepCountText")}
    symbols.update({f"Button{i}": f"kSeqEditor + seqeditor::kButton + {i}" for i in range(16)})
    resolved = host.parameters(*symbols.values())
    native = {name: resolved[symbol] for name, symbol in symbols.items()}
    more_open = host.list_open(symbols["More"])[symbols["More"]]
    places, numbers = arp_places()
    page = f"RangedEnabling/0/18/33/{handle('overlay')}"
    text = lambda rect: " ".join(str(int(v)) for v in rect)
    face = lambda rect, h=40: (rect[0], rect[1] + (rect[3] - h) // 2, rect[2], h)

    view_steps = host.offset("seqeditor::kViewLast") + 1   # the value is view / kViewLast

    def views(*shown):
        """The gate of the views first .. last of nativeui::seqeditor::View (one after another)."""
        first, last = shown[0], shown[-1]
        return host.steps_gate(first, last, view_steps, native["View"])

    def cell(name, kind, rect, data, gates=(), hw="Yes", caption=None, extra=()):
        remap = [("Data", data), *([("Caption", f"WithName[{caption}]/{data}")] if caption else []), *extra]
        return _component(f"Arp {name}", kind, {"version": 1, "handleName": "Data"}, remap, _bounds(text(rect), hw, "Hide", [page, *gates]))

    def block(name, kind, rect, gates=()):
        return cell(name, f"arpBlock_{kind}", rect, handle("static"), gates, "No")

    def dial(place, caption, data, gates=(), bipolar=False):
        x = (8 if place < 4 else 652 - 4 * int(numbers["DialPitch"])) + place * int(numbers["DialPitch"])
        _, y, w, h = places["DialSize"]
        return cell(f"{caption} {'dial' if not gates else 'dial ' + gates[-1].split('/')[1]}", "arpDialBipolar" if bipolar else "arpDial", (x, y, w, h), data, gates, caption=caption)

    def setup_dial(place, caption, data):
        return cell(f"{caption} dial 1", "arpDialSetup", places[place], data, [setup], caption=caption)

    def time_dial(place, caption, data, gates=None, name=None):
        gates = gates or [play]
        return cell(name or f"{caption} dial {gates[-1].split('/')[1]}", "arpDialSetup", places[f"TimeDial{place}"], data, gates, caption=caption)

    def label(name, rect, size, kind, data, gates, words=None, colour="text.muted"):
        from components.style import host_font_height
        return _label(f"Arp {name}", host_font_height(size), argb(colour), "horizontallyCentred verticallyCentred", kind, data, text(rect), [page, *gates], "Hide", text=words)

    arp, seq, arps, notes = views(2), views(4), views(2, 3), views(3, 4)
    steps, tabbed, step, feel, play = views(3, 10), views(3, 8), views(5, 6), views(7, 8), views(2, 6)   # play: the group TIME
    setup = f"IndexedEnabling/1/2/{native['Setup']}"
    is_arp, is_seq = (f"IndexedEnabling/{i}/2/{engine['engine']}" for i in range(2))
    timing_block, start_block = (976, 64, 120, 92), (976, 172, 120, 120)
    power = header_power()
    components = [
        _layer("Arp Header", "arpHeader", [("Data", handle("static")), ("HdrTitle", handle("static"))], rect="0 0 142 56"),
        _image("Host Curve Frame Arp", "curve_host_arp.png", text(places["ArpWindow"]), show="Hide", gates=[views(1, 2), page]),
        _image("Host Curve Frame Seq", "curve_host_seq.png", text(places["StepWindow"]), show="Hide", gates=[steps, page]),
        _component("Arp power", "Button", power, [("Data", engine["on"])], _bounds(text(places["Power"]), "Yes", "Hide", [page])),
        cell("engine", "arpEngineButtons", face(places["Engine"]), engine["engine"]), cell("engine hit", "arpEngineHit", places["Engine"], engine["engine"], hw="No"),
        cell("more", "arpMoreButton", places["More"], "FromGesture/" + native["More"], extra=[("ListOpen", more_open)]),
        cell("lane", "arpLaneButtons", face(places["Lane"]), native["Lane"], [steps]), cell("lane hit", "arpLaneHit", places["Lane"], native["Lane"], [steps], hw="No"),
        cell("setup", "arpActive_setup", places["Setup"], native["Setup"]), cell("hold", "arpActive_hold", places["Hold"], engine["hold"]),
        block("timing block", "timing", timing_block), cell("sync", "arpActive_sync", places["Sync"], engine["sync"]),
        block("start block", "start", start_block), cell("start", "arpStartButtons", places["Start"], engine["start"]),
        block("mode block", "mode", (1112, 64, 160, 270), [is_arp]), cell("mode", "arpModeButtons", places["Mode"], engine["mode"], [is_arp]),
        block("motion block", "motion", (1112, 64, 160, 150), [is_seq]), cell("motion", "arpMotionButtons", (*places["Mode"][:3], 114), engine["motion"], [is_seq]),
    ]
    for i in range(16):
        x = int(numbers["ColumnX"] + i * numbers["ColumnW"] + 2.5)
        components.append(cell(f"step {i + 1}", "arpStepToggle", (x, places["Previous"][1], 53, 56), native[f"Button{i}"], [steps]))
    for name, kind in (("Previous", "arpPagePrevious"), ("Next", "arpPageNext")):
        on = native[name + "On"]
        components.append(cell(f"{name.lower()} page", kind, places[name], f"FromGesture/{native[name]}", [steps, f"IndexedEnabling/1/2/{on}"]))
        components.append(cell(f"{name.lower()} page off", kind + "Inactive", places[name], native[name], [steps, f"IndexedEnabling/0/2/{on}"], hw="No"))
    components += [
        label("page text", places["PageText"], 21, "Value", native["PageText"], [steps], colour="text.value"),
        label("step count", places["StepCount"], 13, "Value", native["StepCountText"], [steps]),
        block("time block", "time", places["TimeBlock"], [play]), block("notes block", "notes", places["NotesBlock"], [arp]), block("steps block", "steps", places["NotesBlock"], [tabbed]),
        time_dial(0, "RATE", engine["rate"], [play, f"IndexedEnabling/0/2/{engine['sync']}"]), time_dial(0, "RATE", engine["rate_beat"], [play, f"IndexedEnabling/1/2/{engine['sync']}"]),
        time_dial(1, "GATE", engine["gate"]), time_dial(2, "SWING", engine["global_swing"]),
        time_dial(3, "DIVISION", engine["swing_division"], name="swing division"), time_dial(4, "CHANCE", engine["chance"]),
        dial(4, "RANGE", engine["range"], [arp]), dial(4, "STEPS", engine["steps"], [notes]),
        dial(5, "SHIFT", engine["shift"], [arps], True), dial(6, "TRANSPOSE", engine["transpose"], [arps], True), dial(5, "TRANSPOSE", engine["transpose"], [seq], True),
        block("feel block", "feel", places["TimeBlock"], [feel]),
        dial(0, "OFFSET", native["Offset"], [feel]), dial(1, "CHANCE", native["Chance"], [feel]), dial(2, "RANDOM", native["Random"], [feel]),
        dial(4, "STEP", native["Step"], [views(5, 8)]), dial(5, "NOTE", native["Note"], [step], True),
        dial(6, "VELOCITY", native["Velocity"], [step]), dial(7, "LENGTH", native["Length"], [step]),
        dial(5, "STRUM", native["Strum"], [feel], True), dial(6, "STRUM RND", native["StrumRandom"], [feel]),
        block("retrig block", "retrig", places["RetrigBlock"], [setup]), cell("retrig", "arpActive_retrig", places["Retrig"], engine["retrig"], [setup]),
        cell("beat retrig", "arpDialSetup", places["BeatRetrig"], engine["beat_retrig"], [setup], caption="BEATS"),
        block("pattern block", "pattern", places["PatternBlock"], [setup]), dial(2, "WRAP", engine["wrap"], [setup]), cell("chord", "arpActive_chord", places["Chord"], engine["step_action"], [setup]),
        cell("fold", "arpActive_fold", places["Fold"], engine["fold"], [setup]), cell("fold key", "arpKeyField", places["FoldKey"], engine["fold_key"], [setup], caption="KEY"),
        block("ramp block", "ramp", places["RampBlock"], [setup]), cell("ramp", "arpRampButtons", places["VelRamp"], engine["vel_ramp"], [setup]),
        setup_dial("VelTime", "TIME", engine["vel_time"]), setup_dial("VelTarget", "TARGET", engine["vel_target"]),

        label("keys", places["KeysCaption"], 24, "Text", handle("static"), [arps], "KEYS", "text.value"), label("seq keys", places["SeqKeysCaption"], 24, "Text", handle("static"), [seq], "KEYS", "text.value"),
        cell("key low", "arpKeyField", places["KeyLow"], engine["key_low"], [arps], caption="LOW"), cell("key high", "arpKeyField", places["KeyHigh"], engine["key_high"], [arps], caption="HIGH"),
        cell("seq key low", "arpKeyField", places["SeqKeyLow"], engine["key_low"], [seq], caption="LOW"), cell("seq key high", "arpKeyField", places["SeqKeyHigh"], engine["key_high"], [seq], caption="HIGH"),
        cell("tabs", "arpTabButtons", places["Tabs"], native["Tab"], [tabbed]),
        _image("Arp body disabled", "osc_off_veil.png", "8 58 1264 566", show="Hide", gates=[f"IndexedEnabling/0/2/{engine['on']}", page]),
        _image("Arp header disabled", "osc_off_veil.png", "206 8 1066 40", show="Hide", gates=[f"IndexedEnabling/0/2/{engine['on']}", page]),
        *_header_markers(view, 1), _sentinel(view),   # over the controls: the focus ring of a header cell would hide them
    ]
    return _tab(row, components)


# ---- Master: the output, the pitch and the voices of the whole instrument (shell-mpc/ui/master_native_layout.h) ----
MASTER_TABS = [{"tab": "Master", "fn": 9, "sub": 0, "view": "master"}]
MASTER_LAYOUT = ARP_LAYOUT.with_name("master_native_layout.h")


def build_master_tab(row):
    from components.native.host_params import host_params as host
    keys = {"volume": "master.volume", "width": "master.stereo_routing", "spread": "master.stereo_spread", "tune": "master.tune", "transpose": "master.transpose",
            "up": "master.bend_range", "down": "master.bend_down_range", "poly": "master.polyphony", "velocity": "master.velocity_track",
            "keep": "master.steal_priority", "same": "master.same_note", "at_limit": "master.voice_override", "legato": "master.legato",
            "phase": "master.phase_legato", "time": "master.portamento.time", "slope": "master.portamento.slope", "always": "master.portamento.always",
            "scaled": "master.portamento.scaled", "no_smoothing": "quality.no_smoothing", "oversample": "quality.oversample"}
    resolved = host.engine_parameters(*keys.values())
    engine = {name: resolved[key] for name, key in keys.items()}
    symbols = {name: f"kMasterOutput + master::{name}" for name in ("GlideOn", "PolyOn", "LimitOn", "Limiter", "Clip")}
    resolved = host.parameters(*symbols.values())
    native = {name: resolved[symbol] for name, symbol in symbols.items()}
    pad, pad_amount = host.internal_parameters("hostmap::kPadPressureBase", "hostmap::kPadPressureBase + 1").values()
    places = _places(MASTER_LAYOUT.read_text(encoding="utf-8"))
    text = lambda rect: " ".join(map(str, rect))

    def cell(name, kind, place, data, caption=None, gate=None, hw="Yes", states=()):
        remap = [("Data", data), *((state, f"IndexedEnabling/{i}/{len(states)}/{data}") for i, state in enumerate(states)), *([("Caption", f"WithName[{caption}]/{data}")] if caption else [])]
        return _component(f"Master {name}", kind, {"version": 1, "handleName": "Data"}, remap, _bounds(text(places[place]), hw, "Hide", [gate] if gate else []))

    def either(name, kind, off, place, data, switch, on, caption=None, states=()):
        """The control while `switch` has the value `on`, its dimmed twin without touch while it has the other one. `states`: the gates that pick the picture of a dimmed switch or radio group."""
        return [cell(name, kind, place, data, caption, f"IndexedEnabling/{on}/2/{switch}"),
                cell(f"{name} off", off, place, data, caption, f"IndexedEnabling/{1 - on}/2/{switch}", hw="No", states=states)]

    def group(kind):
        return cell(f"Group {kind}", f"masterBlock_{kind}", f"{kind.title()}Group", handle("static"), hw="No")

    def switch(name, label, width, place, data):
        return cell(name, f"masterNativeActiveText_{label.replace(' ', '_')}_{width}x56", place, data)

    def switch_if(name, label, width, place, data, gate):
        kind = f"masterNativeActiveText_{label}_{width}x56"
        return either(name, kind, f"NativeInactive {kind}", place, data, gate, 1, states=("StateOff", "StateOn"))

    components = [
        _layer("Master Header", "masterHeader", [("Data", handle("static")), ("HdrTitle", handle("static"))], rect="0 0 142 56"),
        _image("Host Curve Frame Master", "curve_host_arp.png", text(places["Window"])),   # the window of the arpeggiator has the same size
        switch("No Smoothing", "NO SMOOTHING", 180, "QualityNoSmoothing", engine["no_smoothing"]), switch("Oversample 2X", "OVERSAMPLE 2X", 186, "QualityOversample4x", engine["oversample"]),
        switch("Output Limiter", "LIMIT", 140, "OutputLimiter", native["Limiter"]),
        cell("Clip", "masterClipButton", "OutputClip", native["Clip"]),
        *(group(kind) for kind in ("keep", "same", "limit", "output", "pitch", "bend", "glide", "legato")),
        cell("Steal Priority", "masterKeepButtons", "VoiceStealPriority", engine["keep"]), cell("Same Note", "masterSameNoteButtons", "VoiceSameNote", engine["same"]),
        *either("Voice Override", "masterOverrideButtons", "masterOverrideButtonsOff", "VoiceOverride", engine["at_limit"], native["LimitOn"], 1, states=("Selected0", "Selected1")),
        cell("Polyphony", "masterField", "Polyphony", engine["poly"], "POLY"), cell("Velocity Track", "masterField", "VelocityTrack", engine["velocity"], "VEL"),
        switch("Pad Pressure", "PAD PRESS", 142, "ShellPadPressure", pad), *either("Pad Amount", "masterField", "masterFieldInactive", "ShellPadPressureAmount", pad_amount, pad, 1, "PAD"),
        cell("Volume", "masterDial", "Volume", engine["volume"], "VOLUME"), cell("Stereo Routing", "masterDial", "StereoRouting", engine["width"], "WIDTH"),
        cell("Stereo Spread", "masterDialWide", "StereoSpread", engine["spread"], "UNI SPREAD"),
        cell("Tune", "masterDialBipolar", "Tune", engine["tune"], "TUNE"), cell("Transpose", "masterDialBipolarWide", "Transpose", engine["transpose"], "TRANSPOSE"),
        cell("Bend Range Up", "masterField", "BendRange", engine["up"], "UP"), cell("Bend Range Down", "masterField", "BendDownRange", engine["down"], "DOWN"),
        cell("Glide Time", "masterDial", "PortamentoTime", engine["time"], "GLIDE"),
        *either("Glide Slope", "masterDialBipolar", "masterDialBipolarInactive", "PortamentoSlope", engine["slope"], native["GlideOn"], 1, "SLOPE"),
        *switch_if("Glide Always", "ALWAYS", 92, "PortamentoAlways", engine["always"], native["GlideOn"]), *switch_if("Glide Scaled", "SCALED", 92, "PortamentoScaled", engine["scaled"], native["GlideOn"]),
        switch("Legato", "NOTE", 120, "Legato", engine["legato"]),
        *switch_if("Phase Legato", "PHASE", 120, "PhaseLegato", engine["phase"], native["PolyOn"]),
        *_header_markers(row["view"], 1), _sentinel(row["view"]),   # over the controls: the focus ring of a header cell would hide them
    ]
    return _tab(row, components)


MOD_SLOT_LAYOUT = Path(__file__).resolve().parents[3] / "shell-mpc" / "ui" / "mod_slot_layout.h"
MOD_SLOT_PREFIX = "Mod Native Detail "
MOD_SLOT_FRAME = "curve_host_modslot.png"


def mod_slot_controls():
    """The components of the page of one modulation slot, the contiguous `Mod Native Detail ` block of the hand-placed Mod tab."""
    from components.native.host_params import host_params as host
    fields = ("amount", "polarity", "route", "aux_invert", "aux_curve", "curve", "stereo", "rise", "fall", "delay")   # nativeui::mod::DetailField
    symbols = {name: f"kModFields + mod::kDetail + {index}" for index, name in enumerate(fields)}
    symbols.update({name: f"kModDetailControl + moddetail::{name}" for name in ("Back", "Delete", "Source", "Target", "AuxSource")})
    symbols.update({"title": "nativeTextHandle (nativetext::ModDetail)", "view": "kModView"})
    resolved = host.parameters(*symbols.values())
    ids = {name: resolved[symbol] for name, symbol in symbols.items()}
    places = _places(MOD_SLOT_LAYOUT.read_text(encoding="utf-8"))
    on_page = f"IndexedEnabling/3/5/{ids['view']}"   # mod::View Detail
    text = lambda rect: " ".join(map(str, rect))

    def cell(name, kind, place, data, caption=None, hw="Yes"):
        """A cell shows on the whole page; `page.ignored_cells` dims the ones without effect."""
        remap = [("Data", data), *([("Caption", f"WithName[{caption}]/{data}")] if caption else []), *([("ListOpen", host.list_open_of(data))] if kind.startswith("modNative_list_") else [])]
        return _component(f"{MOD_SLOT_PREFIX}{name}", kind, {"version": 1, "handleName": "Data"}, remap, _bounds(text(places[place]), hw, "Hide", [on_page]))

    def group(kind, place):
        return cell(f"Group {kind}", f"modSlotGroup_{kind}", place, handle("static"), hw="No")

    title = _label(f"{MOD_SLOT_PREFIX}Title", 39.5, argb("text.value"), "left verticallyCentred", "Value", ids["title"], text(places["Title"]), [on_page], "Show")
    back = _component(f"{MOD_SLOT_PREFIX}Back", "Button", {"version": 2, "onImage": "mod_targets_back.png", "offImage": "mod_targets_back.png", "buttonId": 1, "numButtonsInGroup": 1,
                                                        "handleName": "Data", "gestureBehaviour": "Instant"}, [("Data", f"FromGesture/{ids['Back']}")], _bounds(text(places["Back"]), "Yes", "Hide", [on_page]))
    delete = _component(f"{MOD_SLOT_PREFIX}Delete", "Button", {"version": 2, "onImage": "mod_detail_confirm.png", "offImage": "mod_detail_delete.png", "buttonId": 1, "numButtonsInGroup": 1,
                                                            "handleName": "Data", "gestureBehaviour": "Instant"}, [("Data", ids["Delete"])], _bounds(text(places["Delete"]), "Yes", "Hide", [on_page]))
    return [
        _image(f"{MOD_SLOT_PREFIX}Frame", MOD_SLOT_FRAME, text(places["Window"]), gates=[on_page]),
        title, back, delete,
        cell("Source", "modNative_list_236x56", "Source", ids["Source"], "SOURCE"), cell("Target", "modNative_list_320x56", "Target", ids["Target"], "TARGET"),
        cell("AMOUNT", "modNative_bar_384x56", "Amount", ids["amount"], "AMOUNT"),
        group("polarity", "PolarityGroup"), cell("POLARITY", "modPolarityButtons", "Polarity", ids["polarity"]),
        group("route", "RouteGroup"), cell("ROUTE", "modActiveText_ON_140x56", "Route", ids["route"]),
        cell("STEREO", "modActiveText_STEREO_140x56", "Stereo", ids["stereo"]),
        group("scaled", "ScaledGroup"), cell("Aux Source", "modNative_list_296x56", "AuxSource", ids["AuxSource"], "SOURCE"),
        cell("INVERT", "modActiveText_INVERT_140x56", "AuxInvert", ids["aux_invert"]),
        group("shape", "ShapeGroup"), cell("SHAPE CURVE", "modDetailDialBipolar", "ShapeCurve", ids["curve"], "CURVE"),
        group("time", "TimeGroup"), cell("DELAY", "modDetailDial", "Delay", ids["delay"], "DELAY"), cell("RISE", "modDetailDial", "Rise", ids["rise"], "RISE"),
        cell("FALL", "modDetailDial", "Fall", ids["fall"], "FALL"),
        cell("AUX CURVE", "modDetailDialBipolar", "AuxCurve", ids["aux_curve"], "CURVE"),
    ]


def write_mod_slot_frame(skins_dir):
    """The window of the two panes (the place is in mod_slot_layout.h)."""
    from components.native.panel.panel import window_frame
    width, height = _places(MOD_SLOT_LAYOUT.read_text(encoding="utf-8"))["Window"][2:]
    window_frame(width, height).save(Path(skins_dir) / MOD_SLOT_FRAME)


# ---- Tuning & MPE: the scale and its piano, the tuning, the expression inputs (shell-mpc/ui/master_native_layout.h) ----
TUNING_TABS = [{"tab": "Tuning", "fn": 9, "sub": 1, "view": "tuning"}]


def build_tuning_tab(row):
    from components.native.host_params import host_params as host
    from components.native.note_mask.note_mask import TUNING_NAMES, paint_order, tuning_key_picture, tuning_layout
    keys = {"type": "master.scale.type", "key": "master.scale.key", "mode": "master.scale.mode", "a4": "master.tuning.a4", "system": "master.tuning.scale", "mpe": "master.mpe.on",
            "bend": "master.mpe.bend_range", "macro": "master.mpe.xyz_macro", "wheel": "master.mpe.y_modwheel", "bend_x": "master.mpe.bend_to_x", "bipolar": "master.mpe.y_bipolar"}
    resolved = host.engine_parameters(*keys.values())
    engine = {name: resolved[key] for name, key in keys.items()}
    scale_input = host.parameters("kMasterScaleInput")["kMasterScaleInput"]
    in_scale = list(host.parameters(*(f"kNoteMask + {note}" for note in range(len(TUNING_NAMES)))).values())   # 1: the note is in the scale (the plugin, from type and root)
    type_list = "ResetOnGestureEnd/Parameter " + str(host.slot_parameters()[host.slot_of_parameter(int(engine["type"].split()[1]))])
    places = _places(MASTER_LAYOUT.read_text(encoding="utf-8"))
    text = lambda rect: " ".join(map(str, rect))
    page = f"RangedEnabling/0/18/33/{handle('overlay')}"

    def cell(name, kind, place, data, caption=None, gates=(), hw="Yes", states=(), extra=()):
        remap = [("Data", data), *((state, f"IndexedEnabling/{i}/{len(states)}/{data}") for i, state in enumerate(states)), *([("Caption", f"WithName[{caption}]/{data}")] if caption else []), *extra]
        return _component(f"Tuning {name}", kind, {"version": 1, "handleName": "Data"}, remap, _bounds(text(places[place]), hw, "Hide", gates))

    def either(name, kind, off, place, data, live, dead, caption=None, states=()):
        """The control while the gate `live` holds, its dimmed twin without touch while `dead` does. `states`: the gates that pick the picture of a dimmed switch or radio group."""
        return [cell(name, kind, place, data, caption, [live]), cell(f"{name} off", off, place, data, caption, [dead], hw="No", states=states)]

    mpe_on, mpe_off = (f"IndexedEnabling/{i}/2/{engine['mpe']}" for i in (1, 0))

    def switch(name, label, place, data):
        kind = f"masterNativeActiveText_{label}_164x56"
        return either(name, kind, f"NativeInactive {kind}", place, data, mpe_on, mpe_off, states=("StateOff", "StateOn"))

    piano_x, piano_y = places["ScaleKey"][:2]
    keys_art = []
    for note in paint_order():
        x, y, w, h = tuning_layout()[note]
        rect = text((piano_x + x, piano_y + y, w, h))
        keys_art += [_image(f"Tuning Key {TUNING_NAMES[note]} {'in' if lit else 'out'}", tuning_key_picture(note, lit), rect, show="Hide", gates=[f"IndexedEnabling/{int(lit)}/2/{in_scale[note]}"])
                     for lit in (False, True)]
    components = [
        _layer("Tuning Header", "tuningHeader", [("Data", handle("static")), ("HdrTitle", handle("static"))], rect="0 0 300 56"),
        cell("Scale Input", "tuningHeaderScale", "ScaleInput", scale_input, gates=[page]),
        _label("Tuning Scale Input Status", 19.0, argb("text.value"), "right verticallyCentred", "Value", scale_input, text(places["ScaleInputStatus"]), [page], "Hide"),
        cell("Scale Type", "tuningHeaderScaleType", "ScaleType", engine["type"], extra=[("ListOpen", type_list)]),
        _image("Host Curve Frame Tuning", "curve_host_arp.png", text(places["TuningWindow"])),   # the window of the arpeggiator has the same size
        *keys_art,
        cell("Scale Key", "tuningRootPiano", "ScaleKey", engine["key"]),
        *(cell(f"Group {kind}", f"tuningBlock_{kind}", place, handle("static"), hw="No") for kind, place in (("tuning", "ScaleGroup"), ("other", "OtherGroup"), ("pitch", "A4Group"), ("mpe", "MpeGroup"), ("macros", "MacrosGroup"), ("axes", "AxesGroup"))),
        cell("Scale", "tuningSystemButtons", "TuningScale", engine["system"]),
        *either("Other Keys", "tuningModeButtons", "tuningModeButtonsOff", "ScaleMode", engine["mode"], f"RangedEnabling/1/19/20/{engine['type']}", f"IndexedEnabling/0/20/{engine['type']}",
                states=("Selected0", "Selected1")),
        cell("A4", "masterDial", "TuningA4", engine["a4"], "A4 HZ"),
        cell("MPE On", "masterNativeActiveText_MPE_128x56", "MpeOn", engine["mpe"]),
        *either("MPE Bend Range", "masterDial", "masterDialInactive", "MpeBendRange", engine["bend"], mpe_on, mpe_off, "BEND"),
        *either("MPE XYZ to Macros", "tuningMpeButtons", "tuningMpeButtonsOff", "MpeXyzMacro", engine["macro"], mpe_on, mpe_off, states=("Selected0", "Selected1", "Selected2")),
        *switch("MPE Y Modwheel", "Y_TO_WHEEL", "MpeYModwheel", engine["wheel"]),
        *switch("MPE Bend to X", "BEND_TO_X", "MpeBendToX", engine["bend_x"]),
        *switch("MPE Y Bipolar", "Y_BIPOLAR", "MpeYBipolar", engine["bipolar"]),
        *_header_markers(row["view"], 1), _sentinel(row["view"]),   # over the controls: the focus ring of a header cell would hide them
    ]
    return _tab(row, components)


# The tab families this module writes: (builder, table).
# ---- Voice: the eight step sequence, its random and time scaling and the sources PAN and DETUNE act on (shell-mpc/ui/voice_native_layout.h) ----
VOICE_TABS = [{"tab": "Voice", "fn": 9, "sub": 2, "view": "voice"}]
VOICE_LAYOUT = ARP_LAYOUT.with_name("voice_native_layout.h")


def build_voice_tab(row):
    from components.native.host_params import host_params as host
    keys = {"on": "voicectl.on", "length": "voicectl.length", "rand_pan": "voicectl.rand.pan", "rand_detune": "voicectl.rand.detune", "rand_cutoff": "voicectl.rand.cutoff",
            "rand_env": "voicectl.rand.env", "scale_env": "voicectl.scale.env", "scale_lfo": "voicectl.scale.lfo",
            "lfo_mode": "voicectl.scale.lfo_mode", "osc_a": "voicectl.osc.a", "osc_b": "voicectl.osc.b", "osc_c": "voicectl.osc.c", "osc_d": "voicectl.osc.d", "noise": "voicectl.osc.noise"}
    resolved = host.engine_parameters(*keys.values())
    engine = {name: resolved[key] for name, key in keys.items()}
    rows = ("PAN", "DETUNE", "CUTOFF", "ENV", "MOD 1", "MOD 2")
    symbols = {"row": "kVoiceSequence", "step": "kVoiceSequence + 1",   # native_voice_controls.h: Field kRow, kStep
               **{name: f"kVoiceShownRow + {i}" for i, name in enumerate(rows)}}
    resolved = host.parameters(*symbols.values())
    native = {name: resolved[symbol] for name, symbol in symbols.items()}
    places = _places(VOICE_LAYOUT.read_text(encoding="utf-8"))
    text = lambda rect: " ".join(map(str, rect))

    def cell(name, kind, place, data, caption=None, gates=(), hw="Yes", extra=()):
        remap = [("Data", data), *([("Caption", f"WithName[{caption}]/{data}")] if caption else []), *extra]
        return _component(f"Voice {name}", kind, {"version": 1, "handleName": "Data"}, remap, _bounds(text(places[place]), hw, "Hide", list(gates)))

    def group(kind):
        return cell(f"Group {kind}", f"voiceNativeBlock_{kind}", f"{kind.title()}Group", handle("static"), hw="No")

    def switch(name, place, data):
        return cell(name, f"voiceActive_{name.lower().replace(' ', '_')}", place, data, name.upper())

    def veil(name, rect):
        return _image(f"Voice {name} disabled", "osc_off_veil.png", rect, show="Hide", gates=[f"IndexedEnabling/0/2/{engine['on']}"])

    power = header_power()
    components = [
        _layer("Voice Header", "voiceHeader", [("Data", handle("static")), ("HdrTitle", handle("static"))], rect="0 0 200 56"),
        _image("Host Curve Frame Voice", "curve_host_voice.png", text(places["Window"])),
        _component("Voice Power", "Button", power, [("Data", engine["on"])], _bounds(text(places["Power"]), "Yes", "Hide", [])),
        *(group(kind) for kind in ("show", "sequence", "step", "random", "scale", "targets")),
        cell("Show", "voiceRowButtons", "Show", native["row"]),
        cell("Length", "voiceField", "Length", engine["length"], "LENGTH"),
        cell("Step", "voiceField", "Step", native["step"], "STEP"),
        # one dial for each row, the one of the shown row is up: the handle of a row holds the value of the selected step
        *(cell(f"Value {name}", "voiceNativeStepDial", "Value", native[name], name, [f"IndexedEnabling/{i}/{len(rows)}/{native['row']}"]) for i, name in enumerate(rows)),
        cell("Rand Pan", "voiceNativeDial", "RandPan", engine["rand_pan"], "PAN"), cell("Rand Detune", "voiceNativeDial", "RandDetune", engine["rand_detune"], "DETUNE"),
        cell("Rand Cutoff", "voiceNativeDial", "RandCutoff", engine["rand_cutoff"], "CUTOFF"), cell("Rand Env", "voiceNativeDial", "RandEnv", engine["rand_env"], "ENV"),
        cell("Scale Env", "voiceNativeDial", "ScaleEnv", engine["scale_env"], "ENV"),
        cell("Scale LFO", "voiceNativeDial", "ScaleLfo", engine["scale_lfo"], "LFO"),
        cell("Scale LFO Mode", "voiceScaleModeButtons", "ScaleLfoMode", engine["lfo_mode"]),
        switch("OSC A", "OscA", engine["osc_a"]), switch("OSC B", "OscB", engine["osc_b"]), switch("OSC C", "OscC", engine["osc_c"]),
        switch("OSC D", "OscD", engine["osc_d"]), switch("NOISE", "OscNoise", engine["noise"]),
        veil("body", "8 58 1264 566"),
        *_header_markers(row["view"], 1), _sentinel(row["view"]),   # over the controls: the focus ring of a header cell would hide them
    ]
    return _tab(row, components)


# The tab families this module writes: (builder, table).
FAMILIES = [(build_lfo_tab, LFO_TABS + RND_TABS), (build_env_tab, ENV_TABS), (build_osc_tab, OSC_TABS), (build_filter_tab, FILTER_TABS), (build_curve_tab, CURVE_TABS), (build_mixer_tab, MIXER_TABS), (build_arp_tab, ARP_TABS), (build_master_tab, MASTER_TABS), (build_tuning_tab, TUNING_TABS), (build_voice_tab, VOICE_TABS)]


def build_tabs(skins_dir=None):
    """{tab name: tab dict} of every generated tab; the sentinel pictures are drawn into `skins_dir`."""
    if skins_dir:
        write_sentinel_pictures(skins_dir)
        write_mod_slot_frame(skins_dir)
    built = {}
    for builder, table in FAMILIES:
        for row in table:
            built[row["tab"]] = builder(row)
    return built
