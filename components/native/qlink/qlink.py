# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The Q-Link banks of the skin: the frame of the active bank is drawn by the host.

Every tab maps its sixteen Q-Links to the proxies "Q 1" .. "Q 16" (skin/Q-Links.json); the page of the plugin decides what a proxy turns (shell-mpc/overlay/q_publish.h).
Bank n of a page is on Q 4n-3 .. 4n and stands on area n of its tab. This module writes, for the whole skin at once (scripts/sync-skin-from-components.py):
- `qlinkBoundsData` of every tab: the areas of `page.q_zones` (components/sizes.json; key: the tab name without its number or letter);
- the `Q-Link` action on every cell that stands in an area: a touch chooses the bank. The cell's own parameter is not in Q-Links.json, so the action has a handle of its own (QBank) that every instance
  maps to the first proxy of its bank; an instance outside the areas maps it to a parameter no bank holds. An instance without a map stays without one (the host hides an instance whose map has no Data):
  the handle passes through and the instance of its container maps it;
- the component QLinkFrameOff in every tab: `hideQLinkBounds` while the plugin says the banks do not stand on the areas (nativeui::kQFrameOff).
  The host asks only components that can hold the focus (`acceptsHWFocus` "Children" is enough) and only when the focus or the visible cells change: it leaves the lines of the frame on the page.
  So a second instance, QLinkFrameRedraw, comes over the whole tab for one tick and goes: the host draws the page again (nativeQFramePoll).
`page.q_cells` [[expression, bank], ...] decides by the path of a cell ("container>cell") before the areas do; bank 0: the cell has none.
The keys are taken out again by `strip`, so the generators and the instance checks never see them.
"""
import re

from components.style import size
from components.native.host_params import host_params

HANDLE = "QBank"
OUTER = "QBankOuter"   # the bank of a cell inside a container that stands in several banks: the instance of the container maps it
KEYS = (HANDLE, OUTER)
FRAME_OFF = "qLinkFrameOff"
FRAME_OFF_NAME = "Q-Link Frame Off"
REDRAW_NAME = "Q-Link Frame Redraw"
DEFINITIONS = "defs_common.json"   # the skin file that holds FRAME_OFF
ACTION = {"version": 1, "onAction": "Mouse Down", "handler": "Q-Link", "handleName": HANDLE, "additionalData": ""}


def _get(obj, key, default=None):
    return next((value for k, value in obj if k == key), default)


def _set(obj, key, value):
    for index, (k, _) in enumerate(obj):
        if k == key:
            obj[index] = (key, value)
            return
    raise KeyError(key)


def _entries(definition):
    return _get(definition, "componentsData")


def _map(entry):
    return _get(_get(entry, "handle remapping"), "map")


def _name(entry):
    return _get(_get(entry, "componentData"), "name")


def _definitions(data):
    return _get(_get(data, "componentDefinitions", []), "localComponentDefinitions", [])


def _tabs(data):
    return _get(_get(data, "pageData", []), "tabs", [])


def strip(data):
    """Take everything this module writes out of one skin file (in place)."""
    definitions = _definitions(data)
    definitions[:] = [item for item in definitions if _get(item, "key") != FRAME_OFF]
    roots = [_get(item, "value") for item in definitions]
    for tab in _tabs(data):
        _set(tab, "qlinkBoundsData", [])
        root = _get(tab, "componentDefinition")
        entries = _entries(root)
        entries[:] = [entry for entry in entries if _name(entry) not in (FRAME_OFF_NAME, REDRAW_NAME)]
        roots.append(root)
    for definition in roots:
        actions = _get(definition, "actions")
        actions[:] = [action for action in actions if _get(action, "handleName") != HANDLE]
        for entry in _entries(definition):
            remapping = _map(entry)
            remapping[:] = [pair for pair in remapping if _get(pair, "key") not in KEYS]
    return data


def family(tab_name):
    """`Osc A` -> `Osc`, `LFO 10` -> `LFO`, `Mix` -> `Mix`."""
    return re.sub(r" (\d+|[A-Z])$", "", tab_name)


def _rect(text):
    return tuple(float(part) for part in text.split())


def _bank_of(path, x, y, zones, cells):
    for expression, bank in cells:
        if expression.search(path):
            return bank
    for index, (zx, zy, zw, zh) in enumerate(zones):
        if zx <= x < zx + zw and zy <= y < zy + zh:
            return index + 1
    return 0


def frame_off_definition():
    face = {"version": 1, "colour": "0", "image": ""}
    return {"version": 4, "actions": [], "backgroundData": {"version": 1, "focussed": face, "unfocussed": dict(face)},
            "ignoreMousePresses": True, "disableCoarseDataWheel": False, "hideQLinkBounds": True, "componentsData": []}


def frame_off_instance(name=FRAME_OFF_NAME, bounds="0 0 1 1", steps="RangedEnabling/1/3/4"):
    """Hides the frame from step 1 of kQFrameOff on; as REDRAW_NAME over the whole tab in step 2 only: the host draws what lies under it again when it goes."""
    frame_off = host_params.parameter("kQFrameOff")
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": FRAME_OFF, "data": {"version": 1, "handleName": "Data"}},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": frame_off}]},
            "bounds": {"version": 2, "acceptsHWFocus": "Children", "showWhenDataModelInvalid": "Hide", "whenVisible": "Always",
                       "boundsType": "Absolute", "bounds": bounds, "additionalInvalidatingHandles": [f"{steps}/{frame_off}"]}}


def apply(files, to_obj):
    """Write the banks into the loaded skin files ({name: data}, all of them, stripped)."""
    zones_of, cells = size("page.q_zones"), [(re.compile(expression), bank) for expression, bank in size("page.q_cells")]
    knobs = _get(_get(_get(files["Q-Links.json"], "Screen Mode Q-Links"), "map")[0], "Q-Links")
    proxies = [f"Parameter {int(_get(knobs, f'Q-Link {4 * bank + 1}'))}" for bank in range(4)]
    definitions = {_get(item, "key"): _get(item, "value") for data in files.values() for item in _definitions(data)}
    places = {}     # id (cell) -> [(the instance of the container it is in, bank, path)]
    bare = set()    # id (cell) of the instances without a handle map
    cell_types = {}   # type -> True: at least one instance has a bank

    def walk(definition, x, y, w, h, path, zones, container=None):
        for entry in _entries(definition):
            component, bounds = _get(entry, "componentData"), _get(entry, "bounds")
            kind = _get(component, "type")
            child = definitions.get(kind)
            if child is None:
                continue
            bx, by, bw, bh = _rect(_get(bounds, "bounds"))
            if _get(bounds, "boundsType") != "Absolute":   # parts of the container
                bx, by, bw, bh = bx * w, by * h, bw * w, bh * h
            here = path + _name(entry)
            if _get(bounds, "acceptsHWFocus") == "Yes" or _get(child, "actions"):
                if bw <= 0 or bh <= 0:
                    continue
                if not _map(entry):
                    bare.add(id(entry))
                bank = _bank_of(here, x + bx + bw / 2, y + by + bh / 2, zones, cells)
                places.setdefault(id(entry), []).append((container, bank, here))
                cell_types[kind] = cell_types.get(kind, False) or bank > 0
            else:
                walk(child, x + bx, y + by, bw, bh, here + ">", zones, entry)

    for data in files.values():
        for tab in _tabs(data):
            name = _get(tab, "tabName")
            areas = zones_of[family(name)]
            _set(tab, "qlinkBoundsData", list(areas))
            root = _get(tab, "componentDefinition")
            walk(root, 0, 0, 1280, 628, "", [_rect(area) for area in areas])
            _entries(root).insert(0, to_obj(frame_off_instance(REDRAW_NAME, "0 0 1280 628", "IndexedEnabling/2/4")))   # the lowest layer: it takes no touch
            _entries(root).append(to_obj(frame_off_instance()))
    banks, outer, through = {}, {}, {}   # id (cell) -> bank (None: its container knows), id (instance of a container) -> bank (OUTER), the same for a cell without a map (HANDLE)
    for cell, found in places.items():
        if cell in bare:
            for container, bank, path in found:
                if container is None or not _map(container) or through.setdefault(id(container), bank) != bank:
                    raise SystemExit(f"q banks: no map takes the bank of {path}")
            continue
        banks[cell] = found[0][1] if len({bank for _, bank, _ in found}) == 1 else None
        if banks[cell] is None:
            for container, bank, path in found:
                if container is None or outer.setdefault(id(container), bank) != bank:
                    raise SystemExit(f"q banks: the container of {path} stands in several banks")
    nowhere = host_params.parameter("kQFrameOff")   # a parameter no bank holds
    used = {kind for kind, has_bank in cell_types.items() if has_bank}
    for kind in used:
        _get(definitions[kind], "actions").append(to_obj(ACTION))

    def bind(node_entries):
        for entry in node_entries:
            if id(entry) in through:
                bank = through[id(entry)]
                _map(entry).append(to_obj({"key": HANDLE, "value": proxies[bank - 1] if bank else nowhere}))
            if id(entry) in outer:
                bank = outer[id(entry)]
                _map(entry).append(to_obj({"key": OUTER, "value": proxies[bank - 1] if bank else nowhere}))
            if _get(_get(entry, "componentData"), "type") in used and id(entry) not in bare:
                bank = banks.get(id(entry), 0)
                _map(entry).append(to_obj({"key": HANDLE, "value": OUTER if bank is None else proxies[bank - 1] if bank else nowhere}))

    for data in files.values():
        for item in _definitions(data):
            bind(_entries(_get(item, "value")))
        for tab in _tabs(data):
            bind(_entries(_get(tab, "componentDefinition")))
    _definitions(files[DEFINITIONS]).append(to_obj({"key": FRAME_OFF, "value": frame_off_definition()}))
