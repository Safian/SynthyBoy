# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""STEPPED DIAL: our dial face without the gradient value arc, with N stops (2..8), catalogue pictures.

The face is `level.render_dial_frame(diameter, position / (N - 1), value_arc=False, stops=N)`: the Level dial recipe with only the
dark track ring, the white thumb and the pointer line, plus a dot on the track at each of the N stop angles of the 270 degree
sweep (`knob.start.degrees`, `knob.sweep.degrees`); the selected stop is in the pointer colour, the others dim. The pointer jumps
to the stop angle: N positions are N frames. Diameters: `stepped_dial.diameters` (36 / 40 / 48 / 56). Disabled: the inactive dial
(`active=False`) and `style.dim_artwork`. Docs: docs/ui-components/stepped_dial.md.
"""
import json
from pathlib import Path

from components.native.level.level import render_dial_frame
from components.style import dim_artwork, size as _style_size

STATES = ("enabled", "disabled")
SAMPLE_KEYS = {"id", "file", "alt", "caption", "stops", "position", "diameter", "state"}


def stop_angle(index, count):
    """The pointer angle (degrees, screen, clockwise from 3 o'clock) of stop `index` of `count`."""
    return _style_size("knob.start.degrees") + index * _style_size("knob.sweep.degrees") / (count - 1)


def _validate_frame_args(diameter, position, count):
    diameters = _style_size("stepped_dial")["diameters"]
    if diameter not in diameters:
        raise ValueError(f"diameter must be one of {diameters}: {diameter!r}")
    max_stops = _style_size("stepped_dial")["max_stops"]
    if not 2 <= count <= max_stops or not 0 <= position < count:
        raise ValueError(f"a stepped dial has 2 to {max_stops} stops and a position among them")


def render_frame(diameter, position, count, *, active=True):
    """The dial picture with the pointer on stop `position` of `count`."""
    _validate_frame_args(diameter, position, count)
    return render_dial_frame(diameter, position / (count - 1), value_arc=False, stops=count, active=active)


def render_sample(sample):
    image = render_frame(sample["diameter"], sample["position"], sample["stops"], active=True)
    return image if sample["state"] == "enabled" else dim_artwork(image)


def stepped_samples(entry):
    if not isinstance(entry, dict) or set(entry) != {"samples"} or not entry["samples"]:
        raise ValueError("stepped_dial entry needs a nonempty samples list")
    for item in entry["samples"]:
        if set(item) != SAMPLE_KEYS or item["state"] not in STATES:
            raise ValueError(f"stepped dial sample needs exactly {sorted(SAMPLE_KEYS)} and state in {STATES}")
        _validate_frame_args(item["diameter"], item["position"], item["stops"])
    if len({i["id"] for i in entry["samples"]}) != len(entry["samples"]):
        raise ValueError("stepped dial sample ids must be unique")
    return entry["samples"]


def catalog_sections(entry):
    samples = stepped_samples(entry)
    groups = (("Állások és átmérők", lambda i: i["state"] == "enabled"), ("Disabled", lambda i: i["state"] == "disabled"))
    sections = []
    for heading, pick in groups:
        images = [{"presentation": "sample", "file": i["file"], "alt": i["alt"], "caption": i["caption"]} for i in samples if pick(i)]
        if images:
            sections.append({"heading": heading, "images": images})
    sections.append({"heading": "Helyigény", "table": {"head": ["Példa", "Méret (px)"], "rows": [
        [i["caption"], "{0} × {0}".format(i["diameter"])] for i in samples]}})
    return sections


def render_catalog(output_dir=None):
    directory = Path(__file__).resolve().parent
    out = Path(output_dir) if output_dir is not None else directory / "img"
    for stale in out.glob("*.png"):
        stale.unlink()
    out.mkdir(parents=True, exist_ok=True)
    entry = json.loads((directory / "catalog.json").read_text(encoding="utf-8"))["stepped_dial"]
    written = []
    for sample in stepped_samples(entry):
        target = out / sample["file"]
        render_sample(sample).save(target)
        written.append(target)
    return tuple(written)


__all__ = [
    "STATES",
    "SAMPLE_KEYS",
    "stop_angle",
    "render_frame",
    "render_sample",
    "stepped_samples",
    "catalog_sections",
    "render_catalog",
]


if __name__ == "__main__":
    render_catalog()
