# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The buttons of the skin as stops of the hardware cursor (SDK ui-reference 5: the slot is the stop, its children are not, its Focus part shows it).

Over the whole skin (scripts/sync-skin-from-components.py), before the dimmed twins and the Q-Link banks:
- a definition made of Buttons (a button, a row of buttons) or of a Slider is one stop: its controls take no focus of their own and it has a focus ring, below their hit areas: a ring on top would take every touch after the first. A face picture that
  covers the ring stands below it, and a Button that is such a face gets a transparent Button of the same write over the ring (`HIT`). The data wheel steps the value of a row; a press of the wheel toggles a single
  button (`Toggle Switch` on Enter Pressed). A button of a larger group (a tool of seven) has no press: the wheel steps the group;
- a Button that stands alone in a page or a panel with `acceptsHWFocus` Yes gets such a definition around it (`focusButton ...`), one per look.
A button that only acts (one picture, no state to show) binds its handle as `FromGesture/...`, so the wheel does not fire it: `apply` stops with the list of those that do not (`page.wheel_buttons`: one picture, but a state).
A toggle never binds `FromGesture/...`: the host then drops the tap as well (the Mixer buttons of 0.9.0).
`strip` puts the bare Buttons back, so the generators and the instance checks never see the wrappers; what `apply` writes into a definition stays there and is written again as it is.
"""
import copy
from functools import lru_cache
from pathlib import Path

from PIL import Image

from components.native.button.button import TRANSPARENT_HIT
from components.style import focus_ring_part, size, toggle_actions
from components.native.qlink.qlink import _definitions, _entries, _get, _map, _set, _tabs

PREFIX = "focusButton "
DEFINITIONS = "defs_common.json"   # the skin file that holds the wrappers
CONTROLS = ("Button", "Slider")
PLAIN = CONTROLS + ("Focus", "Image", "Label")
HANDLE = "Data"
HIT = "focus hit "   # the transparent Button over the ring of a pictured Button: this prefix and the name of that Button


def _kind(entry):
    return _get(_get(entry, "componentData"), "type")


def _data(entry):
    return _get(_get(entry, "componentData"), "data")


def _buttons(definition):
    return [entry for entry in _entries(definition) if _kind(entry) == "Button"]


def _single(button):
    """The Button writes the end of its range, so `Toggle Switch` does the same."""
    return _get(_data(button), "buttonId") == 1 and _get(_data(button), "numButtonsInGroup") in (1, 2)


def _controls(definition):
    return [entry for entry in _entries(definition) if _kind(entry) in CONTROLS]


def _is_cell(definition):
    """Buttons, or a Slider, (with labels and pictures) that write one handle: a button, a row of buttons, a fader. Controls of several handles are a panel, each is a stop."""
    buttons = _controls(definition)
    handles = {(_get(_data(button), "handleName"), *(tuple(pair[1] for pair in item) for item in _map(button))) for button in buttons}
    return len(handles) == 1 and all(_kind(entry) in PLAIN for entry in _entries(definition))


def _one_picture(button):
    return _get(_data(button), "onImage") == _get(_data(button), "offImage")


def wrappers_of(data):
    """{key: definition} of the wrappers in the loaded DEFINITIONS file."""
    return {_get(item, "key"): _get(item, "value") for item in _definitions(data) if _get(item, "key").startswith(PREFIX)}


def strip(data, wrappers):
    """Put the bare Buttons back into one skin file (in place)."""
    definitions = _definitions(data)
    definitions[:] = [item for item in definitions if not _get(item, "key").startswith(PREFIX)]
    for root in [_get(item, "value") for item in definitions] + [_get(tab, "componentDefinition") for tab in _tabs(data)]:
        _entries(root)[:] = [entry for entry in _entries(root) if not _get(_get(entry, "componentData"), "name").startswith(HIT)]
        for entry in _entries(root):
            if (wrapper := wrappers.get(_kind(entry))) is not None:
                component = _get(entry, "componentData")
                _set(component, "type", "Button")
                _set(component, "data", copy.deepcopy(_data(_buttons(wrapper)[0])))
    return data


def _wrapper(button, to_obj):
    face = {"version": 1, "colour": "0", "image": ""}
    definition = to_obj({"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": face, "unfocussed": dict(face)}, "ignoreMousePresses": False, "disableCoarseDataWheel": False,
                         "componentsData": [{"version": 2, "componentData": {"version": 1, "name": "button", "type": "Button", "data": {}}, "handle remapping": {"version": 1, "map": []},
                                             "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always", "boundsType": "Proportional", "bounds": "0 0 1 1"}}]})
    _set(_get(_entries(definition)[0], "componentData"), "data", copy.deepcopy(_data(button)))
    return definition


def _wrapper_key(button):
    data = _data(button)
    pictures = [str(_get(data, key)).rsplit(".", 1)[0] for key in ("onImage", "offImage")]
    group = "" if _get(data, "numButtonsInGroup") == 1 else f" {_get(data, 'buttonId')} of {_get(data, 'numButtonsInGroup')}"
    return PREFIX + pictures[0] + ("" if pictures[0] == pictures[1] else f" {pictures[1]}") + group


def _make_stop(definition, to_obj):
    buttons = _buttons(definition)
    for button in _controls(definition):
        _set(_get(button, "bounds"), "acceptsHWFocus", "No")
    if not any(_kind(entry) == "Focus" for entry in _entries(definition)):
        _entries(definition).insert(0, to_obj(focus_ring_part()))
    actions = _get(definition, "actions")
    if len(buttons) == 1 and _single(buttons[0]) and not any(_get(action, "onAction") == "Enter Pressed" for action in actions):
        actions.extend(to_obj(action) for action in toggle_actions(handle=_get(_data(buttons[0]), "handleName")))


@lru_cache(maxsize=None)
def _covers(path):
    """The picture hides a ring on its rim: it is opaque in the middle of its four sides."""
    alpha = Image.open(path).convert("RGBA").getchannel("A")
    width, height = alpha.size
    inset = 2 * round(size("focus.ring.inset"))
    if min(width, height) <= 2 * inset:
        return False
    points = (width // 2, inset), (width // 2, height - 1 - inset), (inset, height // 2), (width - 1 - inset, height // 2)
    return all(alpha.getpixel(point) > 127 for point in points)


def _face(entry, skin_dir):
    data = _data(entry)
    names = {"Image": ("image",), "Button": ("onImage", "offImage")}.get(_kind(entry), ())
    return any(_get(data, name) and (skin_dir / _get(data, name)).exists() and _covers(skin_dir / _get(data, name)) for name in names)


def _show_ring(definition, skin_dir):
    """The Focus part takes touches while it shows, so the controls stand over it (as in the examples of SDK ui-reference 5); the face pictures that would hide it stand below it."""
    parts = _entries(definition)
    rings = [entry for entry in parts if _kind(entry) == "Focus"]
    if not rings:
        return
    faces = [entry for entry in parts if _face(entry, skin_dir)]
    hits = []
    for entry in faces:
        if _kind(entry) == "Button":
            hit = copy.deepcopy(entry)
            _set(_get(hit, "componentData"), "name", HIT + _get(_get(entry, "componentData"), "name"))
            for name in ("onImage", "offImage"):
                _set(_data(hit), name, TRANSPARENT_HIT)
            hits.append(hit)
    below = {id(entry) for entry in faces + rings}
    parts[:] = faces + rings + [entry for entry in parts if id(entry) not in below] + hits


def apply(files, to_obj, skin_dir):
    """Make the stops in the loaded skin files ({name: data}, all of them, stripped)."""
    definitions = {_get(item, "key"): _get(item, "value") for data in files.values() for item in _definitions(data)}
    roots = list(definitions.values()) + [_get(tab, "componentDefinition") for data in files.values() for tab in _tabs(data)]
    cells = {key for key, value in definitions.items() if _is_cell(value)}
    wrappers = {}
    for root in roots:
        if any(root is definitions[key] for key in cells):
            continue
        for entry in _entries(root):
            if _kind(entry) != "Button" or _get(_get(entry, "bounds"), "acceptsHWFocus") != "Yes":
                continue
            if _get(_data(entry), "handleName") != HANDLE:
                raise SystemExit(f"focus stops: the Button {_get(_get(entry, 'componentData'), 'name')!r} has no {HANDLE} handle")
            key = _wrapper_key(entry)
            wrapper = wrappers.setdefault(key, _wrapper(entry, to_obj))
            if _data(_buttons(wrapper)[0]) != _data(entry):
                raise SystemExit(f"focus stops: two Buttons with the key {key!r}: {_data(entry)} / {_data(_buttons(wrapper)[0])}")
            component = _get(entry, "componentData")
            _set(component, "type", key)
            _set(component, "data", to_obj({"version": 1, "handleName": HANDLE}))
    definitions.update(wrappers)
    cells |= set(wrappers)
    open_cells = sorted({_kind(entry) for root in roots for entry in _entries(root) if _kind(entry) in cells and _get(_get(entry, "bounds"), "acceptsHWFocus") == "Children"})
    if open_cells:
        raise SystemExit(f"focus stops: instances with acceptsHWFocus Children, the cell is the stop (Yes): {', '.join(open_cells)}")
    stops = {_kind(entry) for root in roots for entry in _entries(root) if _kind(entry) in cells and _get(_get(entry, "bounds"), "acceptsHWFocus") == "Yes"}
    for key in stops:
        _make_stop(definitions[key], to_obj)
    for definition in definitions.values():
        _show_ring(definition, Path(skin_dir))
    for key in sorted(wrappers):
        item = to_obj({"key": key, "value": None})
        _set(item, "value", wrappers[key])
        _definitions(files[DEFINITIONS]).append(item)
    _check_wheel(files, definitions, stops)


def _check_wheel(files, definitions, stops):
    """A button that only acts does not follow the data wheel."""
    acting = set()
    for key in stops - set(size("page.wheel_buttons")):
        buttons = _buttons(definitions[key])
        if len(buttons) == 1 and _one_picture(buttons[0]) and _get(_data(buttons[0]), "handleName") == HANDLE:
            acting.add(key)
    found = set()

    def walk(definition, scope, path):
        for entry in _entries(definition):
            kind = _kind(entry)
            child = definitions.get(kind)
            if child is None:
                continue
            here = path + _get(_get(entry, "componentData"), "name")
            names = {_get(pair, "key"): scope.get(_get(pair, "value"), _get(pair, "value")) for pair in _map(entry)}
            inner = {**scope, **names}
            if kind in acting and _get(_get(entry, "bounds"), "acceptsHWFocus") == "Yes" and "FromGesture/" not in str(inner.get(HANDLE)):
                found.add(f"{here}: {inner.get(HANDLE)}")
            walk(child, inner, here + ">")

    for data in files.values():
        for tab in _tabs(data):
            walk(_get(tab, "componentDefinition"), {}, _get(tab, "tabName") + ">")
    if found:
        raise SystemExit("focus stops: the data wheel fires these buttons (bind FromGesture/Parameter N):\n  " + "\n  ".join(sorted(found)))
