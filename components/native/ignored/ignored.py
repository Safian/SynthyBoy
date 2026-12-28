# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The controls the engine leaves out in some states: dimmed in their place, never taken away.

`page.ignored_cells` (components/sizes.json) lists [expression, handle, live, twin]: the expression is searched in the path of an instance ("container>cell"), `handle` is the native handle that tells the state (its symbol
in shell-mpc/native_ui_params.h), `live` the value (0 or 1) at which the control has an effect. This module, over the whole skin (scripts/sync-skin-from-components.py):
- shows the instance only while the control has an effect;
- adds a second instance of the same cell for the other value, without hardware focus, and a veil over it that takes the touch, so neither the cursor, the data wheel nor a finger reaches the cell. `twin` names a disabled
  definition the cell already has: that one is shown, without a veil. The veil has the colour of the page ground; `page.ignored_veils` [[expression, picture], ...] names the picture for
  cells on another ground.
`strip` takes all of it out again, so the generators and the instance checks never see it.
"""
import copy
import re

from components.style import size, veil_rgba
from components.native.host_params import host_params
from components.native.qlink.qlink import _definitions, _entries, _get, _name, _set, _tabs

VEIL = "ignoredVeil"
DEFINITIONS = "defs_common.json"   # the skin file that holds VEIL
TWIN_NAME, VEIL_NAME = " without effect", " veil"
PICTURE = "osc_off_veil.png"   # the page ground (surface.canvas)


PICTURES = {PICTURE: ("surface.canvas", "page.veil_picture"), "fx_off_veil.png": ("surface.panel", "page.panel_veil_picture")}   # picture: its ground, its size


def build_pictures(skins_dir):
    """Writes the veil pictures into `skins_dir` (`style.veil_rgba`: a veil over its bare ground is invisible). They belong to no definition of their own."""
    from pathlib import Path
    from PIL import Image
    for name, (ground, extent) in PICTURES.items():
        Image.new("RGBA", tuple(size(extent)), veil_rgba(ground, size("page.ignored_veil_alpha"))).save(Path(skins_dir) / name)
    return {}


def _handles():
    rows = size("page.ignored_cells")
    numbers = host_params.parameters(*sorted({row[1] for row in rows}))
    return [(re.compile(row[0]), numbers[row[1]], row[2], row[3] if len(row) > 3 else None) for row in rows]


def _gate(value, parameter):
    return f"IndexedEnabling/{value}/2/{parameter}"


def _gates(entry):
    return _get(_get(entry, "bounds"), "additionalInvalidatingHandles", [])


def strip(data):
    """Take everything this module writes out of one skin file (in place)."""
    definitions = _definitions(data)
    definitions[:] = [item for item in definitions if not _get(item, "key").startswith(VEIL)]
    for root in [_get(item, "value") for item in definitions] + [_get(tab, "componentDefinition") for tab in _tabs(data)]:
        entries = _entries(root)
        twins = {_name(entry)[:-len(TWIN_NAME)]: entry for entry in entries if _name(entry).endswith(TWIN_NAME)}
        if not twins:
            continue
        for entry in entries:
            if _name(entry) in twins:
                _gates(entry).pop()   # `apply` appends the gate of the state
        entries[:] = [entry for entry in entries if not _name(entry).endswith((TWIN_NAME, TWIN_NAME + VEIL_NAME))]
    return data


def _veil_kind(index):
    """The definition of the veil of row `index` of `page.ignored_veils` (0: the page ground)."""
    return VEIL + (str(index) if index else "")


def veil_definition(picture=PICTURE):
    face = {"version": 1, "colour": "0", "image": ""}
    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": face, "unfocussed": dict(face)},
            "ignoreMousePresses": False, "disableCoarseDataWheel": True, "componentsData": [
                {"version": 2, "componentData": {"version": 1, "name": "veil", "type": "Image", "data": {"version": 2, "imageType": "Regular", "colour": "0", "image": picture}},
                 "handle remapping": {"version": 1, "map": []},
                 "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always", "boundsType": "Proportional", "bounds": "0 0 1 1"}}]}


def apply(files, to_obj):
    """Write the dimmed twins into the loaded skin files ({name: data}, all of them, stripped)."""
    rows = _handles()
    definitions = {_get(item, "key"): _get(item, "value") for data in files.values() for item in _definitions(data)}
    veils = [(re.compile(expression), picture) for expression, picture in size("page.ignored_veils")]
    ground = {}   # id (instance) -> row of `veils`, counted from 1
    found, used, seen = {}, set(), set()   # id (instance) -> row; the rows with an instance; the definitions already walked under a path

    def walk(definition, path):
        for entry in _entries(definition):
            here = path + _name(entry)
            row = next((index for index, row in enumerate(rows) if row[0].search(here)), None)
            if row is not None:
                if found.setdefault(id(entry), row) != row:
                    raise SystemExit(f"ignored cells: {here} has two states")
                used.add(row)
                ground[id(entry)] = next((index for index, (expression, _) in enumerate(veils, start=1) if expression.search(here)), 0)
                continue
            child = definitions.get(_get(_get(entry, "componentData"), "type"))
            if child is not None and (id(entry), path) not in seen:
                seen.add((id(entry), path))
                walk(child, here + ">")

    for data in files.values():
        for tab in _tabs(data):
            walk(_get(tab, "componentDefinition"), _get(tab, "tabName") + ">")
    if missing := [rows[index][0].pattern for index in range(len(rows)) if index not in used]:
        raise SystemExit(f"ignored cells: no instance for {missing}")

    def expand(entries):
        out = []
        for entry in entries:
            out.append(entry)
            if id(entry) not in found:
                continue
            _, parameter, live, twin_type = rows[found[id(entry)]]
            bounds = _get(entry, "bounds")
            if _get(bounds, "additionalInvalidatingHandles") is None:
                _set(bounds, "version", 2)
                bounds.append(("additionalInvalidatingHandles", []))
            twin = copy.deepcopy(entry)
            _set(_get(twin, "componentData"), "name", _name(entry) + TWIN_NAME)
            _set(_get(twin, "bounds"), "acceptsHWFocus", "No")
            _gates(twin).append(_gate(1 - live, parameter))
            _gates(entry).append(_gate(live, parameter))
            out.append(twin)
            if twin_type:
                _set(_get(twin, "componentData"), "type", twin_type)
                continue
            veil = copy.deepcopy(twin)
            _set(_get(veil, "componentData"), "name", _name(twin) + VEIL_NAME)
            _set(_get(veil, "componentData"), "type", _veil_kind(ground[id(entry)]))
            mapped = _get(_get(veil, "handle remapping"), "map")
            mapped[:] = [pair for pair in mapped if _get(pair, "key") == "Data"]   # on a tab nothing passes a Data on: without its own the host hides the veil
            out.append(veil)
        entries[:] = out

    for data in files.values():
        for item in _definitions(data):
            expand(_entries(_get(item, "value")))
        for tab in _tabs(data):
            expand(_entries(_get(tab, "componentDefinition")))
    for index, picture in enumerate([PICTURE] + [picture for _, picture in veils]):
        _definitions(files[DEFINITIONS]).append(to_obj({"key": _veil_kind(index), "value": veil_definition(picture)}))
