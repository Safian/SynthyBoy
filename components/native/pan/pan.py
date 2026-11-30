# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native MPC PAN dial: the bipolar face of the shared dial in components/native/level/level.py.

Level owns every dial builder (rects, templates, text style, strips); these are the bipolar entry points, so PAN and LEVEL cannot drift apart.
"""
from components.native.level.level import (
    SIZE,
    compact_side_dial_definition,
    dial_definition,
    sub_dial_definition as _sub_dial_definition,
    synthyboy_dial_data as _dial_data,
    write_strip as _write_strip,
)


def write_strip(path, frame_size=SIZE, bipolar=True, active=True):
    """The PAN filmstrip: the level dial recipe, bipolar."""
    return _write_strip(path, frame_size=frame_size, bipolar=bipolar, active=active)


def synthyboy_dial_data(skins_dir, *, frame_size=SIZE, bipolar=True, active=True):
    return _dial_data(skins_dir, frame_size=frame_size, bipolar=bipolar, active=active)


def sub_dial_definition(template, skins_dir, *, bipolar=True):
    return _sub_dial_definition(template, skins_dir, bipolar=bipolar)


def pan_definition(template=None, skins_dir=None, rects=None):
    return dial_definition(template, skins_dir, rects, bipolar=True)


def compact_pan_definition(template=None, skins_dir=None):
    return compact_side_dial_definition(template, skins_dir, bipolar=True)


__all__ = [
    "write_strip",
    "synthyboy_dial_data",
    "sub_dial_definition",
    "pan_definition",
    "compact_pan_definition",
]
