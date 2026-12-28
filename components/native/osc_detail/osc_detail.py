# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The native layers of the detail pages of an oscillator (`oscNativeDetail`), built from the tables of shell-mpc/ui/osc_detail_layout.h.

A slot of a page publishes its value on `kOscDetail + kValue + slot` and its state on `kKind + slot`: 0 the control is not on the page, 1 it works, 2 it is dimmed (its value is shown, it takes no
edit). Each control stands twice, one copy for each of the last two states. A change of place, text or condition is made in the header only.
"""
import re
from pathlib import Path

from components.native.active_text.active_text import active_text_cell_definition, active_text_cell_pictures, disabled_active_text_cell
from components.native.button.button import action_cell_definition, action_pictures, disabled_radio_cell, radio_row_definition, radio_row_pictures, write_pictures
from components.native.level.level import inactive_dial_definition, stacked_dial_definition
from components.native.name_value.name_value import disabled_cell_definition
from components.native.panel.panel import group_card_definition
from components.native.selector.selector import list_cell_definition, passive_layer
from components.native.tabs.tabs import _component, _bounds, _image, _places

LAYOUT = Path(__file__).resolve().parents[3] / "shell-mpc" / "ui" / "osc_detail_layout.h"
STATES = 3        # hidden, live, dimmed
FRAME_OFFSET = 2  # native_osc_detail.h Frame: Hidden, Root, RootSmall, then the pages in the order of the header
RADIO_TEXTS = {
    "env": ("OFF", "ENV 1", "ENV 2", "ENV 3", "ENV 4"), "pitch_mode": ("SEMITONES", "RATIO"), "phase_memory": ("ALL VOICES", "CONTIGUOUS", "PER VOICE"),
    "unison.mode": ("LINEAR", "SUPER", "EXP", "INVERSE", "RANDOM"), "unison.stack_repeat": ("1x", "2x", "3x"),
    "transpose_snap": ("OFF", "MAJOR", "NATURAL MINOR", "MAJOR PENTATONIC", "MINOR PENTATONIC", "CUSTOM"),
    "sample.loop_mode": ("ONE-SHOT", "FORWARD", "REVERSE", "FWD / REV", "TAILED"), "sample.slice_mode": ("OFF", "AUTO", "MANUAL"), "sample.slice_play": ("TO END", "ONE SLICE"),
    "sample.scan_range": ("±100%", "±200%", "±400%", "±800%"), "gran.density_mode": ("FREE", "BPM", "GRAINS"), "gran.length_mode": ("FREE", "BPM", "PERCENT"),
    "gran.spawn_pattern": ("TOGETHER", "EVEN", "EXP", "RANDOM"),
    "gran.window_shape": ("HANN", "WELCH", "GAUSSIAN", "BLACKMAN", "SINC", "TUKEY", "TRIANGLE", "TRAPEZOID", "EXP DEC", "EXP DEC REV"),
    "remap.slot": ("CURVE 1", "CURVE 2", "CURVE 3", "CURVE 4"),
}
COLUMN_PITCH = 156   # the second column of a wide radio group starts on the second side column of the page grid
LED_HEIGHT = 24


def _slug(text):
    return re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")


def layout():
    """(pages, controls, groups, places) of the header."""
    text = LAYOUT.read_text(encoding="utf-8")
    pages = [name for name in re.search(r"enum class Page : int \{ None, (.*?), Last", text)[1].split(", ")]
    rect = r"\{ (\d+), (\d+), (\d+), (\d+) \}"
    controls = [{"page": m[1], "slot": int(m[2]), "part": m[3], "key": m[4], "label": m[5], "rect": tuple(map(int, m.group(6, 7, 8, 9))), "dims": m[11] != "Always"}
                for m in re.finditer(r'\{ Page::(\w+), (\d+), Part::(\w+), "([^"]*)", "([^"]*)", ' + rect + r", Rule::(\w+), Rule::(\w+), -?\d+ \}", text)]
    groups = [{"page": m[1], "gate": int(m[2]), "title": m[3], "rect": tuple(map(int, m.group(4, 5, 6, 7)))}
              for m in re.finditer(r'\{ Page::(\w+), (-?\d+), "([^"]*)", ' + rect + r" \}", text)]
    if len(controls) != text.count("Part::") or len(controls) + len(groups) != len(re.findall(r"^    \{ Page::", text, re.M)):
        raise ValueError(f"{LAYOUT.name}: a table row does not have the regular form")
    return pages, controls, groups, _places(text)


class _Cells:
    """The cell definitions the pages share: one per look and size."""

    def __init__(self, skins_dir):
        self.skins_dir, self.built = skins_dir, {}

    def _keep(self, key, live, dimmed=None):
        self.built.setdefault(key, live)
        if dimmed:
            self.built.setdefault(f"{key}Off", dimmed(live))
        return key

    def switch(self, text, size, dims):
        key = f"oscDetailSwitch_{_slug(text)}_{size[0]}x{size[1]}"
        pictures = active_text_cell_pictures(key, text, size)
        write_pictures(self.skins_dir, pictures)
        if dims:
            write_pictures(self.skins_dir, pictures, disabled="veil")
        return self._keep(key, active_text_cell_definition(key, size), disabled_active_text_cell if dims else None)

    def radio(self, name, size, dims):
        texts = RADIO_TEXTS[name]
        rows = (size[1] + 6) // 30
        columns = 1 if len(texts) == rows else 2
        row = {"texts": texts, "size": [size[0] if columns == 1 else COLUMN_PITCH - 6, LED_HEIGHT], "led_layout": "vertical_large", "columns": columns, "pass_through": True}
        definition = radio_row_definition(row)
        height = max(int(part["bounds"]["bounds"].split()[1]) for part in definition["componentsData"]) + LED_HEIGHT
        if height != size[1]:
            raise ValueError(f"{name}: the options are {height} px high, the table row says {size[1]}")
        for _, pictures in radio_row_pictures(row):
            write_pictures(self.skins_dir, pictures)
            if dims:
                write_pictures(self.skins_dir, pictures, disabled="veil")
        return self._keep(f"oscDetailRadio_{_slug(name)}", definition, disabled_radio_cell if dims else None)

    def dial(self, width, bipolar, dims):
        key = f"oscDetailDial{'Bipolar' if bipolar else ''}_{width}"
        definition = stacked_dial_definition(self.skins_dir, width, polarity="BiPolar" if bipolar else "UniPolar")
        return self._keep(key, definition, inactive_dial_definition if dims else None)

    def choice(self, width, dims):
        """A list without a caption of its own (the title of its group says what it is); the 40 px face stands in the middle of the 56 px touch area."""
        row = {"variant": "header", "width": width, "y": 8, "button_id": 1, "button_count": 2}
        return self._keep(f"oscDetailList_{width}", list_cell_definition(row, skins_dir=self.skins_dir, disabled_picture=dims), disabled_cell_definition if dims else None)

    def action(self, text, size, variant):
        row = {"variant": variant, "text": text, "size": list(size), "name": text, "no_wheel": True}
        pictures = action_pictures(row)
        write_pictures(self.skins_dir, pictures)
        return self._keep(f"oscDetailAction_{_slug(text)}_{size[0]}x{size[1]}", action_cell_definition(row, pictures)), pictures["on"][0]

    def group(self, title, size):
        return self._keep(f"oscDetailGroup_{_slug(title)}_{size[0]}x{size[1]}", group_card_definition(size, title))


def build_pages(skins_dir):
    """{definition key: definition}: `oscNativeDetail`, one layer per page and the cells they use."""
    from components.native.host_params import host_params as host
    pages, controls, groups, places = layout()
    names = {"view": "kOscDetail", "back": "kOscDetail + oscdetail::kNavigation", "load": "kOscDetail + oscdetail::kNavigation + 1", "load_view": "kOscDetailLoadView",
             "root_load": "kOscRootLoad", "root_load_view": "kOscRootLoadView", "mask": "kNoteMask + 12"}
    slots = sorted({c["slot"] for c in controls})
    gate_slots = sorted({1, *slots, *(g["gate"] for g in groups if g["gate"] >= 0)})
    names.update({f"value{slot}": f"kOscDetail + oscdetail::kValue + {slot}" for slot in slots})
    names.update({f"kind{slot}": f"kOscDetail + oscdetail::kKind + {slot}" for slot in gate_slots})
    names.update({f"note{note}": f"kNoteMask + {note}" for note in range(12)})
    resolved = host.parameters(*names.values())
    native = {name: resolved[symbol] for name, symbol in names.items()}
    static = host.engine_parameters("master.volume")["master.volume"]
    openers = {f"value{c['slot']}": names[f"value{c['slot']}"] for c in controls if c["part"] in ("List", "SnapRoot")}
    opened = host.list_open(*openers.values())
    openers = {name: opened[symbol] for name, symbol in openers.items()}
    cells = _Cells(skins_dir)
    frames = FRAME_OFFSET + len(pages) + 1
    text = lambda rect: " ".join(map(str, rect))
    state = lambda slot, value: f"IndexedEnabling/{value}/{STATES}/{native[f'kind{slot}']}"

    def cell(name, kind, rect, remap, gates, hw="Yes"):
        return _component(name, kind, {"version": 1, "handleName": "Data"}, remap, _bounds(text(rect), hw, "Hide", gates))

    def place(c):
        """The components of one control: the live copy, and the dimmed copy where it can be dimmed."""
        slot, part, label, rect = c["slot"], c["part"], c["label"], c["rect"]
        data, size, dims, extra, off_extra = native[f"value{slot}"], rect[2:], c["dims"], [], []
        if part == "Tab":
            kind, lit = cells.action(label, size, "header_toggle")
            if c["key"] == c["page"]:
                return [_image(f"Tab {label}", lit, text(rect), show="Hide", gates=[state(slot, 1)])]
            return [cell(f"Tab {label}", kind, rect, [("Data", f"FromGesture/{data}")], [state(slot, 1)])]
        if part == "Fit":
            return [cell("Fit", "hdrFitButton", rect, [("Data", f"FromGesture/{data}")], [state(slot, 1)])]
        if part == "SnapKeys":
            return [cell(label, cells.action(label, size, "slot_choice")[0], rect, [("Data", data)], [state(slot, 1)])]
        if part in ("Switch", "SnapNote"):
            kind = cells.switch(label, size, dims)
            off_extra = [("StateOff", f"IndexedEnabling/0/2/{data}"), ("StateOn", f"IndexedEnabling/1/2/{data}")]
        elif part in ("Radio", "SnapScale"):
            kind = cells.radio(c["key"], size, dims)
            count = len(RADIO_TEXTS[c["key"]])
            off_extra = [(f"Selected{i}", f"IndexedEnabling/{i}/{count}/{data}") for i in range(count)]
        elif part in ("List", "SnapRoot"):
            kind = cells.choice(size[0], dims)
            extra = [("ListOpen", openers[f"value{slot}"])]
        else:
            kind = cells.dial(size[0], part == "DialBi", dims)
            extra = off_extra = [("Caption", f"WithName[{label}]/{data}")]
        parts = [cell(label, kind, rect, [("Data", data), *extra], [state(slot, 1)])]
        if dims:
            parts.append(cell(f"{label} off", f"{kind}Off", rect, [("Data", data), *off_extra], [state(slot, 2)], hw="No"))
        return parts

    def window(page):
        frame = lambda name, rect, gates=(): _image(f"Window {name}", "curve_host_env.png" if name == "Wide" else "curve_host_arp.png", text(rect), show="Hide", gates=list(gates))
        if page in ("MultiEnv", "GrainWarp"):
            return [frame("Wide", places["WideWindow"])]
        if page == "SetupUnison":   # DETUNE and STACK (slot 1) stand beside the narrow window; the types without them have the wide one
            return [frame("Narrow", places["Window"], [state(1, 1)]), frame("Wide", places["WideWindow"], [state(1, 0)])]
        return [frame("Narrow", places["Window"])]

    built = []
    for index, page in enumerate(pages):
        parts = window(page)
        if page == "SetupSnap":
            parts.append(cell("Piano", "oscNoteMask", places["Piano"], [("Data", native["mask"]), *((f"Note{n}", native[f"note{n}"]) for n in range(12))], [], "Children"))
        for g in groups:
            if g["page"] == page:
                gates = [] if g["gate"] < 0 else [state(g["gate"], 1)]
                parts.append(cell(f"Group {g['title']} {g['rect'][1]}", cells.group(g["title"], g["rect"][2:]), g["rect"], [("Data", static)], gates, "No"))
        for c in controls:
            if c["page"] == page:
                parts += place(c)
        key = f"oscDetailPage{page}"
        cells.built[key] = passive_layer(parts)
        built.append(cell(page, key, (0, 0, 1280, 628), [("Data", native["view"])], [f"IndexedEnabling/{index + FRAME_OFFSET + 1}/{frames}/{native['view']}"], "Children"))
    built += [
        cell("back", "oscDetailBack_120x40", places["Back"], [("Data", f"FromGesture/{native['back']}"), ("Caption", native["back"])],
             [f"RangedEnabling/{FRAME_OFFSET + 1}/{frames - 1}/{frames}/{native['view']}"]),
        cell("load", "oscRootLoadAction", places["Load"], [("Data", f"FromGesture/{native['load']}"), ("Caption", native["load"]), ("ListOpen", native["load"])], [f"IndexedEnabling/1/2/{native['load_view']}"]),
        cell("Root Load", "oscRootLoadAction", (218, 300, 300, 64), [("Data", f"FromGesture/{native['root_load']}"), ("Caption", native["root_load"]), ("ListOpen", native["root_load"])],
             [f"IndexedEnabling/1/2/{native['root_load_view']}"]),
    ]
    cells.built["oscNativeDetail"] = passive_layer(built)
    return cells.built
