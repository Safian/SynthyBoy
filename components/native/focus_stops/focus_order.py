# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The way of the hardware cursor over a page: every container of stops spans the page.

The host sorts the stops of a page by their place, in rows from the top down and from left to right (docs/dsp-knowledge/skin-host-behaviour.md). A stop inside a container that does not start at the
corner of the page comes at a wrong place or is left out. So the last pass of scripts/sync-skin-from-components.py gives such an instance (`acceptsHWFocus` Children) the rectangle of its parent and a copy of its
definition whose parts are moved by the old place; nothing moves on the screen. `strip` puts the places back, so the generators, the other passes and the instance checks never see the copies.
"""
import copy

from components.native.qlink.qlink import _definitions, _entries, _get, _set, _tabs

PREFIX = "pageSpan "   # `pageSpan <x>,<y>,<width>,<height> <key of the definition>`


def _kind(entry):
    return _get(_get(entry, "componentData"), "type")


def _numbers(text):
    return [float(value) for value in text.split()]


def _text(values):
    return " ".join(str(round(value)) if abs(value - round(value)) < 1e-6 else str(round(value, 3)) for value in values)


def _rect(bounds, width, height):
    """The rectangle of an instance in a parent of this size, in pixels."""
    x, y, w, h = _numbers(_get(bounds, "bounds"))
    return (x * width, y * height, w * width, h * height) if _get(bounds, "boundsType") == "Proportional" else (x, y, w, h)


def _home(kind):
    """(key of the definition, bounds type, bounds) of a copy's name."""
    place, key = kind[len(PREFIX):].split(" ", 1)
    return key, "Proportional" if place.startswith("p") else "Absolute", place.lstrip("p").replace(",", " ")


def strip_plain(data):
    """`strip` for a skin file read as plain JSON (the tools that read or set places)."""
    definitions = data.get("componentDefinitions", {}).get("localComponentDefinitions", [])
    definitions[:] = [item for item in definitions if not item["key"].startswith(PREFIX)]
    for root in [item["value"] for item in definitions] + [tab["componentDefinition"] for tab in data.get("pageData", {}).get("tabs", [])]:
        for entry in root["componentsData"]:
            if entry["componentData"]["type"].startswith(PREFIX):
                entry["componentData"]["type"], entry["bounds"]["boundsType"], entry["bounds"]["bounds"] = _home(entry["componentData"]["type"])
    return data


def strip(data):
    """Put the containers of one skin file back on their own places (in place)."""
    definitions = _definitions(data)
    definitions[:] = [item for item in definitions if not _get(item, "key").startswith(PREFIX)]
    for root in [_get(item, "value") for item in definitions] + [_get(tab, "componentDefinition") for tab in _tabs(data)]:
        for entry in _entries(root):
            if _kind(entry).startswith(PREFIX):
                key, bounds_type, bounds = _home(_kind(entry))
                _set(_get(entry, "componentData"), "type", key)
                _set(_get(entry, "bounds"), "boundsType", bounds_type)
                _set(_get(entry, "bounds"), "bounds", bounds)
    return data


def apply(files, to_obj, page=(1280, 628)):
    """Span the containers in the loaded skin files ({name: data}, all of them, after the other passes)."""
    home = {_get(item, "key"): data for data in files.values() for item in _definitions(data)}
    original = {_get(item, "key"): copy.deepcopy(_get(item, "value")) for data in files.values() for item in _definitions(data)}
    live = {_get(item, "key"): _get(item, "value") for data in files.values() for item in _definitions(data)}
    holds, made, done = {}, {}, set()

    def has_stop(key):
        if key not in holds:
            holds[key] = False
            holds[key] = any(_get(_get(entry, "bounds"), "acceptsHWFocus") == "Yes" or _get(_get(entry, "bounds"), "acceptsHWFocus") == "Children" and _kind(entry) in original and has_stop(_kind(entry))
                             for entry in _entries(original[key]))
        return holds[key]

    def span(definition, width, height):
        """The containers directly in `definition`, a definition that stands at the corner of the page."""
        for entry in _entries(definition):
            key, bounds = _kind(entry), _get(entry, "bounds")
            if key not in original or _get(bounds, "acceptsHWFocus") != "Children" or not has_stop(key):
                continue
            x, y, w, h = _rect(bounds, width, height)
            if (x, y) == (0, 0):
                if key not in done:
                    done.add(key)
                    span(live[key], w, h)
                continue
            if _get(original[key], "ignoreMousePresses") is not True:
                raise SystemExit(f"cursor order: the container {key!r} takes touches of its own; it cannot span the page (ignoreMousePresses true)")
            faces = [_get(_get(original[key], "backgroundData"), state) for state in ("focussed", "unfocussed")]
            if any(_get(face, "image") or int(str(_get(face, "colour")) or "0", 16) for face in faces):
                raise SystemExit(f"cursor order: the container {key!r} has a background; give it a picture part instead")
            place = ("p" if _get(bounds, "boundsType") == "Proportional" else "") + ",".join(_get(bounds, "bounds").split())
            name = f"{PREFIX}{place} {key}"
            size = (name, width, height)
            if name in made and made[name] != size:
                raise SystemExit(f"cursor order: {name!r} stands in parents of two sizes")
            _set(_get(entry, "componentData"), "type", name)
            _set(bounds, "boundsType", "Absolute")
            _set(bounds, "bounds", _text((0, 0, width, height)))
            if name in made:
                continue
            made[name] = size
            moved = copy.deepcopy(original[key])
            for part in _entries(moved):
                px, py, pw, ph = _rect(_get(part, "bounds"), w, h)
                _set(_get(part, "bounds"), "boundsType", "Absolute")
                _set(_get(part, "bounds"), "bounds", _text((x + px, y + py, pw, ph)))
            span(moved, width, height)
            item = to_obj({"key": name, "value": None})
            _set(item, "value", moved)
            _definitions(home[key]).append(item)

    for data in files.values():
        for tab in _tabs(data):
            span(_get(tab, "componentDefinition"), *page)
