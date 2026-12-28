# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native BandLane: one band of an FX splitter, drawn with the parts of the FX chain row (components/native/fx_chain_tile).

A lane is the band tile (a 9-frame FilmStrip face in the colour of its band, the name, the number of effects, the
frequency range and the BYPASS switch of the band), then the effects of the band as chain tiles (icon and short name)
with the cyan connector, and the `+` tile after the last one. A tap on the band tile opens the chain of the band, a tap
on an effect opens it with that effect. One definition (`fxNativeBandLane`) serves every lane: an entry binds its own
handles. A splitter of three bands (L/M/H) has three lanes, one of two bands (L/H, M/S) has two, each beside a row of
dials: `band_lane.rows` holds the two arrangements.
"""
from pathlib import Path

from components.native.active_text.active_text import named_active_text_cell_definition, render_active_text_art
from components.native.button.button import TRANSPARENT_HIT, bold, button as native_button, write_transparent_hit
from components.native.fx_chain_tile import fx_chain_tile as chain
from components.native.host_params import host_params
from components.native.name_value.name_value import _label_component
from components.native.selector.selector import save_png_filter0
from components.style import argb as _argb, color as _color, host_font_height as _host_font_height, native_color as _native_color, rgb as _rgb, size as _size

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

COMPONENT_DIR = Path(__file__).resolve().parent
IMG_DIR = COMPONENT_DIR / "img"

DEFINITION, CARD, BYPASS = "fxNativeBandLane", "fxNativeBandCard", "fxNativeBandBypass"
FLOW_TOKENS = tuple(f"theme.neon.flow.{index}" for index in range(4))   # the band colours: LOW, MID, HIGH, SIDE look
STATES = _size("band_lane.states")      # State handle: 0 hidden, then 1 + colour * 2 + dim
CARDS = _size("band_lane.max_cards")
LANES = _size("band_lane.max_lanes")


# ---- the small JSON builders every FX recipe shares ---------------------------------------------------------------------------------------------------

def _bounds(rect, accepts_focus="No", gates=()):
    bounds = {"version": 2 if gates else 1, "acceptsHWFocus": accepts_focus, "showWhenDataModelInvalid": "Hide",
              "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(rect)}
    if gates:
        bounds["additionalInvalidatingHandles"] = list(gates)
    return bounds


def native_entry(name, kind, data, rect, param=None, gates=(), focus=False):
    value = [] if param is None else [{"key": "Data", "value": f"Parameter {param}"}]
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": value}, "bounds": _bounds(rect, "Yes" if focus else "No", gates)}


def native_label(name, handle, rect, font, token, justification, gates=()):
    child = _label_component(name, "Value", "Data", tuple(rect), _host_font_height(_size(font)), _argb(token), justification)
    entry = native_entry(name, "Label", child["componentData"]["data"], rect, gates=gates)
    entry["handle remapping"]["map"] = [{"key": "Data", "value": handle}]
    return entry


def empty_background():
    nocolour = {"version": 1, "colour": _native_color("transparent"), "image": ""}
    return {"version": 1, "focussed": dict(nocolour), "unfocussed": dict(nocolour)}


def transparent_definition(children):
    """A read-only, background-less group: its children carry the interaction."""
    return {"version": 2, "actions": [], "backgroundData": empty_background(), "ignoreMousePresses": True,
            "disableCoarseDataWheel": True, "componentsData": children}


def image_entry(name, filename, rect, gates=()):
    return native_entry(name, "Image", {"version": 2, "imageType": "Regular", "colour": _native_color("transparent"), "image": filename}, rect, gates=gates)


def filmstrip_entry(name, filename, frames, handle, rect, gates=()):
    return {"version": 2,
            "componentData": {"version": 1, "name": name, "type": "Image",
                              "data": {"version": 2, "imageType": "FilmStrip", "colour": _native_color("transparent"),
                                       "image": filename, "numFrames": frames, "handleName": "Data"}},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": handle}]},
            "bounds": _bounds(rect, "No", gates)}


# ---- the effect of a band: a narrow chain tile ----------------------------------------------------------------------------------------------------------

def _card_file(name):
    return "band_lane_%s_%dx%d.png" % ((name,) + tuple(_size("band_lane.card")))


def _icon_file():
    return f"band_lane_icons_{2 * _size('fx_chain.icon_frames')}f.png"


def build_card_definition(skins_dir):
    """`fxNativeBandCard`: the face and the icon of an effect that is on or off (`On` / `Off`), its short name and the tap (`Data`). The icon strip has the frames of the kinds
    twice: for an effect that is on and, in the colour of the switched-off name, for one that is off."""
    skins_dir = Path(skins_dir)
    size = tuple(_size("band_lane.card"))
    for state, name in (("idle", "on"), ("bypassed", "off")):
        save_png_filter0(chain.render_tile_face(state, size), skins_dir / _card_file(name))
    strip = [chain.render_icon_strip(token) for token in ("fx_tile.icon.idle", "fx_tile.bypassed.text")]
    save_png_filter0(chain.vertical_strip(strip), skins_dir / _icon_file())
    face, text = (0, 0) + size, tuple(_size("band_lane.card_label"))
    centred = "horizontallyCentred verticallyCentred"
    return transparent_definition([
        image_entry("Face on", _card_file("on"), face, gates=("On",)),
        image_entry("Face off", _card_file("off"), face, gates=("Off",)),
        filmstrip_entry("Icon", _icon_file(), 2 * _size("fx_chain.icon_frames"), "Icon", _size("band_lane.card_icon")),
        native_label("Name on", "Select", text, "fx_chain.label_font", "fx_tile.text.idle", centred, gates=("On",)),
        native_label("Name off", "Select", text, "fx_chain.label_font", "fx_tile.bypassed.text", centred, gates=("Off",)),
        native_button("select", face, write_transparent_hit(skins_dir)),
    ])


# ---- the band tile (9-frame FilmStrip: frame 0 blank + 8 colour/dim states) ---------------------------------------------------------------------------

def _mix(foreground, background, alpha):
    return tuple(round(b + alpha * (f - b)) for f, b in zip(foreground, background))


def _tile_image(colour, dim, size):
    """Render one tile face of band colour `colour` (0 .. 3) and dimmed state `dim`."""
    ground, flow = _rgb("surface.canvas"), _rgb(FLOW_TOKENS[colour])
    alpha = _size("band_lane.tile_fill_alpha")[1 if dim else 0]
    spread = _size("band_lane.tile_fill_spread")
    border = _mix(flow, ground, _size("band_lane.tile_border_alpha")[1 if dim else 0])
    return chain.tile_box(size, (_mix(flow, ground, alpha + spread), _mix(flow, ground, max(0.0, alpha - spread))), (border, border),
                          radius=_size("fx_chain.tile_radius"), frame=_size("fx_chain.tile_border"))


def tile_filmstrip(skins_dir):
    """Render and write the 9-frame FilmStrip `band_lane_tiles_9f.png` (frame 0 blank, frames 1..8 = band states)."""
    w, h = tuple(_size("band_lane.tile")[2:])
    filename = f"band_lane_tiles_{STATES}f.png"
    strip = Image.new("RGBA", (w, h * STATES))
    for state in range(1, STATES):
        strip.alpha_composite(_tile_image((state - 1) // 2, (state - 1) % 2 == 1, (w, h)), (0, state * h))
    save_png_filter0(strip, Path(skins_dir) / filename)
    return filename


# ---- the lane definition ---------------------------------------------------------------------------------------------------------------------------

def lane_card_x(index):
    """The left edge of card `index`; the `+` tile of a band with `index` effects stands there too."""
    return _size("band_lane.tile")[2] + (index + 1) * _size("fx_chain.connector")[0] + index * _size("band_lane.card")[0]


def _connector(name, x, gates=()):
    w, h = _size("fx_chain.connector")
    return image_entry(name, f"fx_tile_connector_{w}x{h}.png", (x, _size("band_lane.card_y") + _size("fx_chain.connector_y") - _size("fx_chain.tile_y"), w, h), gates=gates)


def build_band_lane_definition(skins_dir):
    """`fxNativeBandLane`, its card and the definition of its BYPASS switch. The pictures of the `+` tile and the connector are those of the chain row."""
    if Image is None:
        raise RuntimeError("Pillow is required for BandLane")
    skins_dir = Path(skins_dir)
    chain.emit_skin_assets(skins_dir)
    tile, top = tuple(_size("band_lane.tile")), _size("band_lane.card_y")
    children = [filmstrip_entry("Tile face", tile_filmstrip(skins_dir), STATES, "State", tile)]
    for handle, rect, font, colour, side in _size("band_lane.tile_labels"):
        children.append(native_label(handle, handle, rect, font, colour, f"{side} verticallyCentred"))
    children.append(native_button("open", tuple(_size("band_lane.open")), write_transparent_hit(skins_dir), index=1, count=2, remaps=(("Data", "Open"),)))
    bypass = tuple(_size("band_lane.bypass"))
    switch = native_entry("Band bypass", BYPASS, {"version": 1, "handleName": "Data"}, bypass)
    switch["bounds"]["acceptsHWFocus"] = "Yes"
    switch["handle remapping"]["map"] = [{"key": key, "value": value} for key, value in (("Data", "Bypass"), ("StateOff", "BypassOff"), ("StateOn", "BypassOn"))]
    children.append(switch)
    children.append(_connector("Connector", tile[2]))
    card_w, card_h = _size("band_lane.card")
    for index in range(CARDS):
        entry = native_entry(f"Card {index + 1}", CARD, {"version": 1, "handleName": "Data"}, (lane_card_x(index), top, card_w, card_h), gates=(f"Present{index}",))
        entry["bounds"]["acceptsHWFocus"] = "Yes"
        entry["handle remapping"]["map"] = [{"key": key, "value": f"{value}{index}"} for key, value in (("Data", "Press"), ("Select", "Select"), ("Icon", "Icon"), ("On", "On"), ("Off", "Off"))]
        children += [entry, _connector(f"Connector {index + 1}", lane_card_x(index) + card_w, gates=(f"Present{index}",))]
    for index in range(CARDS + 1):
        add = native_entry(f"Add at {index}", "fxChainAddTile", {"version": 1, "handleName": "Data"}, (lane_card_x(index), top) + tuple(_size("fx_chain.add")), gates=("AddAvail", f"Count{index}"))
        add["bounds"]["acceptsHWFocus"] = "Yes"
        add["handle remapping"]["map"] = [{"key": "Data", "value": "Add"}, {"key": "ListOpen", "value": "AddList"}]
        children.append(add)
    enabled = named_active_text_cell_definition(bypass[2:])
    # a splitter that is off: the texts without the button (the veil of the page dims them with the tile)
    inactive = {**enabled, "actions": [], "ignoreMousePresses": True, "componentsData": [part for part in enabled["componentsData"] if part["componentData"]["type"] == "Label"]}
    return {DEFINITION: transparent_definition(children), CARD: build_card_definition(skins_dir), BYPASS: enabled, "NativeInactive " + BYPASS: inactive}


def lane_handles(lane):
    """The remap of lane `lane` (0 ..): the host numbers of the fields `fxbands::Field` of its block, asked of the headers (components/native/host_params)."""
    place = lambda field, index=0: f"kFxBandLanes + {lane} * fxbands::kLaneHandles + fxbands::{field} + {index}"
    wanted = [place(field) for field in ("Tile", "Range", "Info", "Count", "Open", "Add", "AddAvail", "Bypass")]
    wanted += [place(field, index) for index in range(CARDS) for field in ("Select", "Icon")]
    number = host_params.parameters(*wanted)
    tile, count, bypass = number[place("Tile")], number[place("Count")], number[place("Bypass")]
    values = {"Data": tile, "State": tile, "Range": number[place("Range")], "Info": number[place("Info")],
              "Open": f"FromGesture/{number[place('Open')]}", "Add": f"FromGesture/{number[place('Add')]}", "AddList": host_params.list_open(place("Add"))[place("Add")],
              "AddAvail": f"IndexedEnabling/1/2/{number[place('AddAvail')]}",
              "Bypass": bypass, "BypassOff": f"IndexedEnabling/0/2/{bypass}", "BypassOn": f"IndexedEnabling/1/2/{bypass}"}
    kinds = _size("fx_chain.icon_frames")
    for index in range(CARDS + 1):
        values[f"Count{index}"] = f"IndexedEnabling/{index}/{CARDS + 1}/{count}"
    for index in range(CARDS):
        select, icon = number[place("Select", index)], number[place("Icon", index)]
        values.update({f"Present{index}": host_params.steps_gate(index + 1, CARDS, CARDS + 1, count),
                       f"Select{index}": select, f"Press{index}": f"FromGesture/{select}", f"Icon{index}": icon,
                       f"On{index}": f"RangedEnabling/0/{kinds - 1}/{2 * kinds}/{icon}", f"Off{index}": f"RangedEnabling/{kinds}/{2 * kinds - 1}/{2 * kinds}/{icon}"})
    return values


def lane_rect(bands, lane):
    """The place of lane `lane` of a splitter of `bands` bands, tab coordinates."""
    return (_size("band_lane.x"), _size("band_lane.rows")[str(bands)][lane], lane_card_x(CARDS) + _size("fx_chain.add")[0], _size("band_lane.tile")[3])


def places():
    """[(name, bands, lane)] of the skin's lane entries: the splitters of three bands and those of two have their own places."""
    return [(f"Band lane {lane + 1} of {bands}", bands, lane) for bands in (3, 2) for lane in range(bands)]


def build_band_lane_instance(name, bands, lane):
    """One lane of the skin: an entry of `fxNativeBandLane` bound to the handles of lane `lane`; it shows while the splitter on the page has `bands` bands (the last lane has a State or not)."""
    values = lane_handles(lane)
    shown = lambda index: host_params.parameters(f"kFxBandLanes + {index} * fxbands::kLaneHandles + fxbands::Tile").popitem()[1]
    gates = [f"RangedEnabling/1/{STATES - 1}/{STATES}/{shown(lane)}"]
    if lane < LANES - 1:
        last = shown(LANES - 1)
        gates.append(f"RangedEnabling/1/{STATES - 1}/{STATES}/{last}" if bands == LANES else f"IndexedEnabling/0/{STATES}/{last}")
    entry = native_entry(name, DEFINITION, {"version": 1, "handleName": "Data"}, lane_rect(bands, lane), gates=gates)
    entry["bounds"]["acceptsHWFocus"] = "Children"
    entry["handle remapping"]["map"] = [{"key": key, "value": value} for key, value in values.items()]
    return entry


def expected_instance(entry, index):
    """What the skin holds as its lane entry number `index` (`places`). The generator's `--check` compares the placed entries with it."""
    return build_band_lane_instance(*places()[index])


# ---- the catalogue picture ----------------------------------------------------------------------------------------------------------------------------

def render_band_lane(path, skins_dir=None):
    """The bands of an L/M/H splitter as the skin draws them (faces from the recipes above, sample texts)."""
    if Image is None:
        raise RuntimeError("Pillow is required for BandLane")
    samples = (("LOW", "below 220 Hz", "1 effect", 0, False, [("Dist", 4, True)]),
               ("MID", "220 Hz to 2.5 kHz", "2 effects", 1, False, [("Util", 11, True), ("Chor", 1, False)]),
               ("HIGH", "above 2.5 kHz", "no effect", 3, True, []))
    rows = [lane_rect(3, lane) for lane in range(3)]
    pad, first = _size("gap.column"), rows[0][1]
    canvas = Image.new("RGBA", (rows[0][2] + 2 * pad, rows[-1][1] + rows[-1][3] - first + 2 * pad), _color("surface.panel"))
    draw = ImageDraw.Draw(canvas)
    connector, add, card_y = chain.render_connector(), chain.render_add_tile(), _size("band_lane.card_y")
    icon, label = _size("band_lane.card_icon"), _size("band_lane.card_label")
    anchors = {"left": "lm", "right": "rm"}
    for (name, span, info, colour, off, cards), (_, y, _, h) in zip(samples, rows):
        top = pad + y - first
        canvas.alpha_composite(_tile_image(colour, off, tuple(_size("band_lane.tile")[2:])), (pad, top))
        for handle, rect, font, token, side in _size("band_lane.tile_labels"):
            text = {"State": name, "Range": span, "Info": info}[handle]
            draw.text((pad + rect[0] + (rect[2] if side == "right" else 0), top + rect[1] + rect[3] / 2), text, font=bold(_size(font)), fill=_color(token), anchor=anchors[side])
        bx, by, bw, bh = _size("band_lane.bypass")
        draw.text((pad + bx + bw / 2, top + by + bh / 2), "BYPASS", font=bold(_size("active_text.skin_cell_font")), fill=_color("active_text.on" if off else "active_text.off"), anchor="mm")
        link_y = top + card_y + _size("fx_chain.connector_y") - _size("fx_chain.tile_y")
        canvas.alpha_composite(connector, (pad + _size("band_lane.tile")[2], link_y))
        for index, (text, kind, on) in enumerate(cards):
            x = pad + lane_card_x(index)
            canvas.alpha_composite(chain.render_tile_face("idle" if on else "bypassed", tuple(_size("band_lane.card"))), (x, top + card_y))
            canvas.alpha_composite(chain.render_icon(kind, _color("fx_tile.icon.idle" if on else "fx_tile.bypassed.text")), (x + icon[0], top + card_y + icon[1]))
            draw.text((x + label[0] + label[2] / 2, top + card_y + label[1] + label[3] / 2), text, font=bold(_size("fx_chain.label_font")),
                      fill=_color("fx_tile.text.idle" if on else "fx_tile.bypassed.text"), anchor="mm")
            canvas.alpha_composite(connector, (x + _size("band_lane.card")[0], link_y))
        canvas.alpha_composite(add, (pad + lane_card_x(len(cards)), top + card_y))
    canvas.save(path)


if __name__ == "__main__":
    render_band_lane(IMG_DIR / "catalog-band-lane.png")
