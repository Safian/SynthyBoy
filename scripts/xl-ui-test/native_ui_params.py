# SynthyBoy - the native parameter HOST numbers the XL UI tests use, read from the headers (shell-mpc/native_ui_params.h + shell-mpc/host_list.inc) through
# components/native/host_params (the single source): the number is the N of the skin's `Parameter N`, the host index on the host parameter list.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params  # noqa: E402

_NAMES = {
    "FILTER_DUAL_AVAILABLE": "kFilterDualAvailable", "FILTER_DUAL": "kFilterIndicatorBase",
    "FILTER_FORMANT": "kFilterValueBase + FilterFormantX", "PLAY_OSC_VIEW": "kPlayOsc",
    "FILTER_STATE": "kFilterBase", "FX_CHAIN": "kFxChain", "MOD_DETAIL_DELETE": "kModDetailControl + moddetail::Delete",
    "MOD_NAVIGATION": "kModNavigation", "ENV_TAG_COUNT": "kEnvFields + env::TagCount", "LFO_SELECTION": "kLfoBase",
    "FX_SLOT_1_SELECTED": "kFxChain + fxchain::Select",
    "FX_SLOT_2_SELECTED": "kFxChain + fxchain::Select + 1",
    "TEXT_EDIT_TEXT": "kTextEditText",
}


def _load():
    numbers = host_params.parameter_numbers(*_NAMES.values())
    return {key: numbers[expression] for key, expression in _NAMES.items()}


_INDICES = _load()
globals().update(_INDICES)


def vst_index(name):
    """Resolve a catalog handle, also accepting numeric indices from standalone case files."""
    if str(name).isdecimal():
        return int(name)
    if name not in _INDICES:
        raise ValueError(f"unknown native UI parameter {name!r}")
    return _INDICES[name]


def mod_row(index):
    """The host number of the slot handle of Mod matrix row `index` (0 ..)."""
    expression = f"kModRows + {index}"
    return host_params.parameter_numbers(expression)[expression]


def vst_value(values, key):
    value = values[vst_index(key)]
    # Filter indicator packs power (2) and dual view (1) into four frames.
    return round(value * 3) & 1 if key == "FILTER_DUAL" else value
