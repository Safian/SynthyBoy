#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List the importer's fallback of every voice-path parameter rule next to the source's default.

Usage: scripts/serum-defaults-table.py [--scope Osc,Filter,...] [--nan-only] [--host PARAMS.txt]
  Reads the rule rows (`{ "Scope", "kParamName", "our.key", Conv::x, a, b, Fid, serumDefault, ...}`) of core/serum-import/serum_map.cpp up to the FX rules and prints per row: scope,
  parameter, our key, the importer's fallback in the file unit (`NaN` = the row has none: our engine default stays), our engine default of the key (docs/params.json, instance 1) and,
  with --host, the host-visible default of the matching parameter of the reference instrument (`synthyboy_serum_reference --list-params`, value and text of the initial state; the
  matching name comes from HOST_NAMES below). A row whose fallback is NaN, or whose host text disagrees by eye, is an entry of the defaults pass. Exit 0.
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ROW = re.compile(r'^\s*\{\s*"(\w+)",\s*"(\w+)",\s*"([^"]*)",\s*Conv::(\w+),\s*([-\d.eE+]+),\s*([-\d.eE+]+),\s*(\w),\s*([-\w.+]+(?:\s*\*\s*\w+)?),')

# (scope, parameter) -> host parameter name of the first instance of the module
HOST_NAMES = {
    ("Osc", "kParamVolume"): "A Level", ("Osc", "kParamPan"): "A Pan", ("Osc", "kParamFine"): "A Fine", ("Osc", "kParamCoarsePit"): "A Coarse Pitch",
    ("Osc", "kParamUnison"): "A Unison", ("Osc", "kParamDetune"): "A Uni Detune", ("Osc", "kParamDetuneWid"): "A Uni Blend", ("Osc", "kParamUnisonStereo"): "A Uni Width",
    ("Osc", "kParamUnisonStack"): "A Uni Stack", ("Osc", "kParamPitchTrack"): "A Pitch Track", ("Osc", "kParamUnisonWarp"): "A Uni Warp", ("Osc", "kParamUnisonWarp2"): "A Uni Warp 2",
    ("Osc", "kParamStart"): "A Start", ("Osc", "kParamEnd"): "A End", ("Osc", "kParamLoopStart"): "A Loop Start", ("Osc", "kParamLoopEnd"): "A Loop End",
    ("Osc", "kParamLoopMode"): "A Loop Mode", ("Osc", "kParamReverse"): "A Reverse", ("Osc", "kParamRandomStart"): "A Uni Rand Start", ("Osc", "kParamUnisonSpan"): "A Uni Span",
    ("Warp", "kParamWarp"): "A Warp", ("Warp", "kParamWarp2"): "A Warp 2", ("Warp", "kParamWarpVar"): "A Warp Var", ("Warp", "kParamWarpVar2"): "A Warp 2 Var",
    ("WT", "kParamInitialPhase"): "A Phase", ("WT", "kParamRandomPhase"): "A Rand Phase", ("WT", "kParamUnisonWTPos"): "A Uni WT Pos",
    ("Noise", "kParamVolume"): "Noise Level", ("Noise", "kParamPan"): "Noise Pan", ("Noise", "kParamEnable"): "Noise Enable",
    ("NoiseOsc", "kParamFine"): "Noise Fine", ("NoiseOsc", "kParamInitialPhase"): "Noise Phase", ("NoiseOsc", "kParamRandomPhase"): "Noise Rand Phase",
    ("Sub", "kParamVolume"): "Sub Level", ("Sub", "kParamPan"): "Sub Pan", ("Sub", "kParamEnable"): "Sub Enable", ("Sub", "kParamFine"): "Sub Coarse Pitch",
    ("SubOsc", "kParamShape"): "Sub Shape", ("SubOsc", "kParamInitialPhase"): "Sub Phase", ("SubOsc", "kParamContiguousPhase"): "Sub Cont. Phase",
    ("Filter", "kParamEnable"): "Filter 1 On", ("Filter", "kParamFreq"): "Filter 1 Freq", ("Filter", "kParamReso"): "Filter 1 Res", ("Filter", "kParamDrive"): "Filter 1 Drive",
    ("Filter", "kParamVar"): "Filter 1 Var", ("Filter", "kParamWet"): "Filter 1 Wet", ("Filter", "kParamLevelOut"): "Filter 1 Level", ("Filter", "kParamStereo"): "Filter 1 Stereo",
    ("Filter", "kParamX"): "Filter 1 X", ("Filter", "kParamY"): "Filter 1 Y",
    ("Env", "kParamAttack"): "Env 1 Attack", ("Env", "kParamHold"): "Env 1 Hold", ("Env", "kParamDecay"): "Env 1 Decay", ("Env", "kParamSustain"): "Env 1 Sustain",
    ("Env", "kParamRelease"): "Env 1 Release", ("Env", "kParamCurve1"): "Env 1 Atk Curve", ("Env", "kParamCurve2"): "Env 1 Dec Curve", ("Env", "kParamCurve3"): "Env 1 Rel Curve",
    ("Macro", "kParamValue"): "Macro 1",
    ("Global", "kParamMasterVolume"): "Main Vol", ("Global", "kParamPortamentoTime"): "Porta Time", ("Global", "kParamPortamentoCurve"): "Porta Curve", ("Global", "kParamBendRangeUp"): "Bend Up",
    ("Global", "kParamLegato"): "Legato", ("Global", "kParamPortaAlways"): "Porta Always", ("Global", "kParamPortaScaled"): "Porta Scaled", ("Global", "kParamTranspose"): "Transpose",
    ("Global", "kParamMasterTuning"): "Main Tuning", ("Global", "kParamDirectVol"): "Direct Vol", ("Global", "kParamFXBus1Vol"): "Bus 1 Vol", ("Global", "kParamFXBus2Vol"): "Bus 2 Vol",
    ("Routing", "kParamFXBus1Level"): "A>BUS1", ("Routing", "kParamFXBus2Level"): "A>BUS2", ("Routing", "kParamFilterBalance"): "A>Filter Balance",
}


def host_table(path):
    out = {}
    for line in Path(path).read_text().splitlines():
        m = re.match(r'param \d+ name="([^"]*)" value=([-\d.]+) text="([^"]*)"', line)
        if m:
            out[m.group(1)] = (float(m.group(2)), m.group(3).strip())
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--scope", default="")
    ap.add_argument("--nan-only", action="store_true")
    ap.add_argument("--host", default="")
    a = ap.parse_args()
    scopes = set(a.scope.split(",")) if a.scope else None
    params = {p["key"]: p for p in json.loads((ROOT / "docs/params.json").read_text())["params"]} if True else {}
    host = host_table(a.host) if a.host else {}
    text = (ROOT / "core/serum-import/serum_map.cpp").read_text().splitlines()
    stop = next(i for i, l in enumerate(text) if l.startswith("const Rule kChorus"))
    for line in text[:stop]:
        m = ROW.match(line)
        if not m:
            continue
        scope, param, key, conv, ca, cb, fid, dflt = m.groups()
        if scopes and scope not in scopes:
            continue
        nan = dflt == "kNaN"
        if a.nan_only and not nan:
            continue
        ours = params.get(key.replace("#", "1"), {}).get("default", "-")
        h = host.get(HOST_NAMES.get((scope, param), ""), None)
        print(f"{scope:9s} {param:26s} {key:28s} {conv:12s} fallback {'NaN' if nan else dflt:>8s}  ours {ours}" + (f"  host {h[0]:.4f} '{h[1]}'" if h else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
