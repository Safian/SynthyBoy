# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The host parameter numbers of the plugin's native UI handles: ONE source, the C++ headers.

A skin handle `Parameter N` of a native UI parameter is `hostmap::kLegacyNativeUiBase + nativeui::<offset>`
(shell-mpc/host_param_map.h: the base is the sum of the engine, Play and Q blocks; shell-mpc/native_ui_params.h: the offsets).
Both are `constexpr` sums that include other headers, so they are not parsed: the headers are compiled once (`c++ -std=c++20`, stdlib only on the
Python side, the same probe technique as scripts/xl-ui-test/native_ui_params.py and scripts/skin-param-extra.cpp) into a probe that prints the
requested constants. A component that needs a handle asks `parameter("kTextEditContext")`; nothing here or in a component copies a number.

    parameter("kTextEditKey")            -> "Parameter 3866"
    parameter("kTextEditKey", "ResetOnGestureEnd/")   -> "ResetOnGestureEnd/Parameter 3866"
    offset("kTextEditKey")               -> 1179
    native_ui_base()                     -> 2687
"""
import functools
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BASE_EXPRESSION = "hostmap::kLegacyNativeUiBase"

_PROBE = """#include "host_param_map.h"
#include <cstdio>
namespace synthyboy {{ const ParamInfo* findParamByKey (const char*) noexcept {{ return nullptr; }} int findParamIndex (uint32_t) noexcept {{ return -1; }} }}
using namespace synthyboy_mpc;
int main() {{
{body}
}}
"""


@functools.lru_cache(maxsize=None)
def _values(expressions):
    """{expression: int} for C++ constant expressions (`nativeui::` names are unqualified offsets, `hostmap::` ones the host blocks)."""
    body = "\n".join(f'std::printf("%d\\n", (int)({expression}));' for expression in expressions)
    with tempfile.TemporaryDirectory() as tmp:
        source, exe = Path(tmp) / "probe.cpp", Path(tmp) / "probe"
        source.write_text(_PROBE.format(body=body), encoding="utf-8")
        subprocess.run(["c++", "-std=c++20", "-w", "-I", str(ROOT / "shell-mpc"), "-I", str(ROOT / "core/include"), str(source), "-o", str(exe)],
                       check=True, capture_output=True, text=True)
        out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.split()
    return dict(zip(expressions, (int(v) for v in out)))


def _qualified(name):
    return name if "::" in name else f"nativeui::{name}"


def offsets(*names):
    """{name: offset inside the native UI bank} for names of shell-mpc/native_ui_params.h (`kTextEditKey`, `liststate::kX`, `kBase + 3` ...)."""
    values = _values(tuple(_qualified(name) for name in names))
    return {name: values[_qualified(name)] for name in names}


def offset(name):
    return offsets(name)[name]


def native_ui_base():
    """The host index of the first native UI handle (`hostmap::kLegacyNativeUiBase`)."""
    return _values((BASE_EXPRESSION,))[BASE_EXPRESSION]


def parameter_numbers(*names):
    """{name: the N of `Parameter N`} for native UI offset names, one compile for all of them."""
    values = _values((BASE_EXPRESSION,) + tuple(_qualified(name) for name in names))
    return {name: values[BASE_EXPRESSION] + values[_qualified(name)] for name in names}


def parameter(name, modifier=""):
    """The skin handle `[modifier]Parameter N` of the native UI offset `name`."""
    return f"{modifier}Parameter {parameter_numbers(name)[name]}"


def parameters(*names):
    """{name: "Parameter N"} for several names with one compile."""
    return {name: f"Parameter {number}" for name, number in parameter_numbers(*names).items()}
