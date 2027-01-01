# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Single source of truth for mirrored choice-list replacementStrings in skin/TUI.json."""

from __future__ import annotations

import re
from pathlib import Path

from components.native.host_params import host_params

ROOT = Path(__file__).resolve().parents[2]


def _read(relpath: str) -> str:
    return (ROOT / relpath).read_text(encoding="utf-8")


def _parse_c_strings(relpath: str, symbol: str) -> list[str]:
    text = _read(relpath)
    match = re.search(rf"{re.escape(symbol)}(?:\[[^\]]*\])?\s*=\s*\{{(.*?)\}};", text, re.S)
    if not match:
        raise ValueError(f"{symbol} not found in {relpath}")
    body = re.sub(r"//[^\n]*", "", match.group(1))
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    return re.findall(r'"([^"]*)"', body)


def _parse_c_ints(relpath: str, symbol: str) -> list[int]:
    text = _read(relpath)
    match = re.search(rf"{re.escape(symbol)}\[[^\]]*\]\s*\{{(.*?)\}};", text, re.S)
    if not match:
        raise ValueError(f"{symbol} not found in {relpath}")
    return [int(x) for x in re.findall(r"-?\d+", match.group(1))]


def _parse_fx_add_names() -> list[str]:
    types_text = _read("core/src/fx_types.cpp")
    m_types = re.search(r"kTypes\[[^\]]*\]\s*=\s*\{(.*?)\n\};", types_text, re.S)
    if not m_types:
        raise ValueError("kTypes not found in core/src/fx_types.cpp")
    fx_names = re.findall(r'\{\s*"([^"]+)",\s*"[^"]*",\s*"[^"]*"\s*\}', m_types.group(1))
    splitters = _parse_c_strings("core/src/fx_rack.cpp", "kSplitterName")
    return ["Select an effect"] + [n for n in fx_names if n != "None"] + splitters


def _lfo_shape_host_labels(shapes: list[str]) -> list[str]:
    return ["Drawn" if s == "Custom" else s for s in shapes]


def _lfo_mode_host_labels(modes: list[str]) -> list[str]:
    short = {"Sustain envelope": "Sustain env", "Loop and hold": "Loop + hold"}
    return [short.get(m, m) for m in modes]


def expected_replacement_strings() -> dict[str, list[str]]:
    """Return {Parameter N: [labels]} derived from C++ single sources and host_params."""
    eng = host_params.engine_parameters(
        "osc1.destination",
        "osc2.destination",
        "osc3.destination",
        "osc4.destination",
        "noise.destination",
        "filter1.model",
        "filter2.model",
        "filter.routing",
        "master.scale.key",
        "master.scale.type",
        "master.scale.mode",
        "master.tuning.scale",
        "master.same_note",
        "master.voice_override",
        "master.steal_priority",
    )
    nat = host_params.parameters(
        "kOscRoutingBySource + 1",
        "kOscRoutingBySource + 4",
        "kOscAbcSettings + osc::AbcType",
        "kPlayOscRoute",
        "kPlayOscType",
        "kOscSettings + 8",
        "kLfoBase + lfo::kShape",
        "kLfoBase + lfo::kStyle",
        "kLfoBase + lfo::kMode",
        "kLfoBase + lfo::kDirection",
        "kPlayEnvLfo + 1",
        "kPlayEnvLfo + 3",
        "kPlayLfoRetrig",
        "kFilterChainMenu",
        "kModNavigation + mod::SourceGroup",
        "kModNavigation + mod::DestinationGroup",
        "kFxChain + 34",
    )

    osc_dest = _parse_c_strings("core/src/param_table.cpp", "kOscDestinations")
    osc_types_core = _parse_c_strings("core/src/param_table.cpp", "kOscTypes")
    type_order = _parse_c_ints("shell-mpc/native_osc_controls.h", "kTypeChoices")
    osc_types = [osc_types_core[i] for i in type_order]
    lfo_shapes = _lfo_shape_host_labels(_parse_c_strings("core/src/param_table.cpp", "kLfoShapes"))
    rnd_styles = _parse_c_strings("core/src/param_table.cpp", "kRandomStyles")
    lfo_modes = _lfo_mode_host_labels(_parse_c_strings("core/src/param_table.cpp", "kLfoSyncTypes"))
    lfo_dirs = _parse_c_strings("core/src/param_table.cpp", "kLfoDirections")
    noise_samples = _parse_c_strings("core/src/param_table.cpp", "kNoiseSamples")
    filter_models = _parse_c_strings("core/src/param_rows.h", "kFilterModels")
    filter_routing = _parse_c_strings("core/src/param_table.cpp", "kFilterRouting")
    filter_chain = _parse_c_strings("shell-mpc/native_ui_params.h", "kFilterChainNames")
    scale_keys = _parse_c_strings("core/src/param_table.cpp", "kScaleKeys")
    scale_types = _parse_c_strings("core/src/param_table.cpp", "kScaleTypes")
    scale_modes = _parse_c_strings("core/src/param_table.cpp", "kScaleModes")
    tuning_scales = _parse_c_strings("core/src/param_table.cpp", "kTuningScales")
    same_note = _parse_c_strings("core/src/param_table.cpp", "kSameNoteModes")
    voice_override = _parse_c_strings("core/src/param_table.cpp", "kVoiceOverrides")
    steal_prio = _parse_c_strings("core/src/param_table.cpp", "kVoiceStealPriorities")
    fx_add = _parse_fx_add_names()
    mod_src_groups = _parse_c_strings("shell-mpc/native_choice_list.h", "kModSourceGroupNames")
    mod_dst_groups = _parse_c_strings("shell-mpc/native_choice_list.h", "kModDestinationGroupNames")

    out: dict[str, list[str]] = {
        eng["osc1.destination"]: osc_dest,
        eng["osc2.destination"]: osc_dest,
        eng["osc3.destination"]: osc_dest,
        eng["osc4.destination"]: osc_dest,
        eng["noise.destination"]: osc_dest,
        nat["kOscRoutingBySource + 1"]: osc_dest,
        nat["kOscRoutingBySource + 4"]: osc_dest,
        nat["kPlayOscRoute"]: osc_dest,
        nat["kOscAbcSettings + osc::AbcType"]: osc_types,
        nat["kPlayOscType"]: osc_types + ["Sound"],
        nat["kLfoBase + lfo::kShape"]: lfo_shapes,
        nat["kPlayEnvLfo + 1"]: lfo_shapes,
        nat["kLfoBase + lfo::kStyle"]: rnd_styles,
        nat["kPlayEnvLfo + 3"]: rnd_styles,
        nat["kLfoBase + lfo::kMode"]: lfo_modes,
        nat["kPlayLfoRetrig"]: lfo_modes,
        nat["kLfoBase + lfo::kDirection"]: lfo_dirs,
        nat["kOscSettings + 8"]: noise_samples,
        eng["filter1.model"]: filter_models,
        eng["filter2.model"]: filter_models,
        eng["filter.routing"]: filter_routing,
        nat["kFilterChainMenu"]: filter_chain,
        eng["master.scale.key"]: scale_keys,
        eng["master.scale.type"]: scale_types,
        eng["master.scale.mode"]: scale_modes,
        eng["master.tuning.scale"]: tuning_scales,
        eng["master.same_note"]: same_note,
        eng["master.voice_override"]: voice_override,
        eng["master.steal_priority"]: steal_prio,
        nat["kFxChain + 34"]: fx_add,
        nat["kModNavigation + mod::SourceGroup"]: mod_src_groups,
        nat["kModNavigation + mod::DestinationGroup"]: mod_dst_groups,
    }
    return out
