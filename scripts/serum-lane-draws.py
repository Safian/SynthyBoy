#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""RandomPhase start draws of every unison lane of one oscillator on the reference runner, per note of a phrase.

Usage: scripts/serum-lane-draws.py OUT_DIR --base PRESET --osc N --unison U [--raw] [--cents C] [--separate-lanes] [--mono 0|1] [--routed-lfos N] [--also-on I,J --also-unison U] [--notes NOTES] [--length S] [--poly N] [--detune D] [--lead-in NOTES] [--tag T] [--release S] [--env-release N=S,..] [--json FILE]
  The measured oscillator is a sine table with unison stereo 100 and the detune --detune (default 0.5, about 100 cents at the outer lane, so that the lanes sit at
  distinct frequencies); every other oscillator, modulation, filter and FX is off. One capture with RandomPhase 100 and one with 0 per setup. In every note the
  complex amplitude of every lane (frequencies f0 * 2^(m * step / 1200), m = -(U // 2) .. U // 2) is fitted by least squares in both channels over the window
  start + 0.04 s to start + 0.34 s; a lane is the (channel, |m|) cell with the amplitude, its draw the turn of rp100 against rp0. Prints one line per note:
  `key  R1 R2 ... C ... L1 L2 ...` as Q0.16 turns (R = right channel, L = left channel, the number is |m|, C = centre). NOTES are key:velocity:start:length;
  --lead-in NOTES are played before them (the phrase shifts by 3 s, as in the cohort takes). Exit 0; 1 on a failed capture.
"""
import argparse
import copy
import json
import os
import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

EVIDENCE = Path("/Users/szabi/Documents/Projects/Safian/.hw-local/preset-ab/serum-voice-level")
REF = os.environ.get("SERUM_REFERENCE_RUNNER", "/Users/szabi/Documents/Projects/Safian/.hw-local/tools/serum-reference/build/synthyboy_serum_reference")
KEYS = Path("/Library/Audio/Presets/Xfer Records/Serum 2 Presets/Presets/Factory/E Piano/EP - DX Bright Keys.SerumPreset")
CAL_NOTES = "48:64:0.1:0.5,60:96:0.7:0.65,64:84:0.7:0.65,67:112:1.2:0.45,72:76:1.9:0.3"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import apply_modifications, ensure_plain, load_preset, save_preset  # noqa: E402


RAW = [False]
LANES = [False]
SETOCT = [None]
SOLO = [False]
MINAMP = [0.1]
MONO = [None]
LFOS = [0]
ALSO = [{}, 1]   # oscillator index -> unison count (the --also-unison default)
RELEASE = [0.02]
ENV_RELEASE = [{}]


def build(base, sine, osc, unison, rp, detune, poly):
    if RAW[0]:
        d = copy.deepcopy(base)
        o = ensure_plain(d[f"Oscillator{osc}"])
        o.update({"kParamDetune": float(detune), "kParamUnisonStereo": 100.0})
        for k in ("kParamDetuneMode", "kParamDetuneWid", "kParamDetuneWarp", "kParamDetuneRange"):
            o.pop(k, None)
        if LANES[0]:
            # every lane its own known frequency: linear spacing, range 2 semitones, no stack (the stack puts lanes at other pitches); the draws do not depend on them
            o.update({"kParamDetuneMode": "kDetuneLinear", "kParamUnisonRange": 2.0, "kParamUnisonStack": "kNoUnisonStack"})
        if SOLO[0]:
            for i in range(5):
                if i != osc:
                    ensure_plain(d[f"Oscillator{i}"])["kParamEnable"] = 0.0
        if SETOCT[0] is not None:
            o["kParamOctave"] = float(SETOCT[0])
        ensure_plain(d[f"Oscillator{osc}"][f"WTOsc{osc}"]).update({"kParamRandomPhase": float(rp)})
        return d
    d = apply_modifications(base, disable_fx=True, disable_mod=True, disable_filter1=True, disable_filter2=True)
    for k in list(d.keys()):
        if k.startswith("ModSlot"):
            d[k] = {"plainParams": "default"}
    for i in range(5):
        ensure_plain(d[f"Oscillator{i}"])["kParamEnable"] = 0.0
    g = ensure_plain(d["Global0"])
    g["kParamMasterVolume"] = 0.3
    if poly is not None:
        g["kParamPolyCount"] = float(poly)
    if MONO[0] is not None:
        g.update({"kParamMonoToggle": float(MONO[0]), "kParamLegato": float(MONO[0])})
    if LFOS[0]:
        for n in range(10):
            d[f"LFO{n}"] = {"plainParams": "default"}  # every LFO a plain trigger LFO (a free-run one does not move the cursor)
    for n in range(LFOS[0]):  # one routed LFO per slot (a negligible pan amount): each moves the shared draw cursor of a monophonic note (m-408)
        d[f"ModSlot{n}"] = {"source": [6 + n, 0], "plainParams": {"kParamAmount": 1.0, "kParamBipolar": 1.0}, "destModuleID": 0, "destModuleParamID": 2,
                            "destModuleParamName": "kParamPan", "destModuleTypeString": "Oscillator"}
    ensure_plain(d["Env0"]).update({"kParamAttack": 0.001, "kParamDecay": 0.5, "kParamSustain": 1.0, "kParamRelease": RELEASE[0]})
    for n, s in ENV_RELEASE[0].items():
        ensure_plain(d[f"Env{n}"])["kParamRelease"] = s
    o = ensure_plain(d[f"Oscillator{osc}"])
    o["kParamType"] = "kOsc_WT"  # the measured oscillator is a wavetable one whatever the base preset has there
    o.update({"kParamEnable": 1.0, "kParamVolume": 0.4, "kParamUnison": float(unison), "kParamDetune": float(detune), "kParamUnisonStereo": 100.0,
              "kParamOctave": 0.0, "kParamFine": 0.0, "kParamSemi": 0.0, "kParamPan": 0.0, "kParamPitch": 0.0, "kParamCoarsePit": 0.0})
    for k in ("kParamDetuneMode", "kParamDetuneWid", "kParamUnisonWarp", "kParamDetuneWarp", "kParamDetuneRange"):
        o.pop(k, None)
    if LANES[0]:  # every lane its own known frequency (linear spacing, no stack)
        o.update({"kParamDetuneMode": "kDetuneLinear", "kParamUnisonRange": 2.0, "kParamUnisonStack": "kNoUnisonStack"})
    d[f"Oscillator{osc}"][f"WTOsc{osc}"] = copy.deepcopy(sine)
    for j, uni in ALSO[0].items():
        ensure_plain(d[f"Oscillator{j}"]).update({"kParamEnable": 1.0, "kParamVolume": 0.0, "kParamUnison": float(uni)})
        ensure_plain(d[f"Oscillator{j}"][f"WTOsc{j}"]).update({"kParamRandomPhase": float(rp)})
    w = ensure_plain(d[f"Oscillator{osc}"][f"WTOsc{osc}"])
    w.update({"kParamRandomPhase": float(rp), "kParamWarpMenu": "kNone", "kParamWarp": 0.0, "kParamTablePos": 0.0, "kParamInitialPhase": 0.0})
    for k in ("kParamWarpMenu2", "kParamWarp2"):
        w.pop(k, None)
    return d


def lane_amplitudes(x, sr, f0, a, b, offsets_hz):
    i0, i1 = int(a * sr), int(b * sr)
    t = np.arange(i1 - i0) / sr
    basis = np.stack([np.exp(2j * np.pi * (f0 + off) * t) for off in offsets_hz], axis=1)
    out = []
    for ch in (0, 1):
        sol, *_ = np.linalg.lstsq(basis, x[i0:i1, ch].astype(complex), rcond=None)
        out.append(sol)
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--osc", type=int, default=0)
    ap.add_argument("--unison", type=int, default=3)
    ap.add_argument("--notes", default=CAL_NOTES)
    ap.add_argument("--length", type=float, default=4.0)
    ap.add_argument("--poly", type=int, default=None)
    ap.add_argument("--window", type=float, default=0.34, help="length of the fit window after the note start plus 0.04 s (capped by the note length; a longer window gives a more exact phase)")
    ap.add_argument("--detune", type=float, default=0.5)
    ap.add_argument("--lead-in", default="")
    ap.add_argument("--tag", default="")
    ap.add_argument("--dump-amps", action="store_true", help="print the fitted lane amplitudes of the RandomPhase 0 capture")
    ap.add_argument("--octave", type=int, default=0, help="octave offset of the oscillator in the base preset (raw mode)")
    ap.add_argument("--cents", type=float, default=0.0, help="further pitch offset in cents of the oscillator in the base preset (raw mode): its coarse pitch plus fine tune")
    ap.add_argument("--min-amp", type=float, default=0.1, help="lanes weaker than this fraction of the strongest are left out")
    ap.add_argument("--separate-lanes", action="store_true", help="with --raw: linear detune mode, range 2 semitones and no unison stack, so that every lane has its own known frequency")
    ap.add_argument("--set-octave", type=int, default=None, help="with --raw: write this octave into the oscillator (a higher pitch spaces the lanes wider in Hz); pass the same value as --octave")
    ap.add_argument("--solo", action="store_true", help="with --raw: switch every other oscillator off (the lanes of the measured one are not contaminated)")
    ap.add_argument("--mono", type=int, choices=(0, 1), default=None, help="non-raw mode: 1 = monophonic legato voice (notes that overlap a held key continue the phase, notes after a gap draw), 0 = polyphonic")
    ap.add_argument("--routed-lfos", type=int, default=0, help="non-raw mode: LFO0 .. LFO<N-1> each routed to the oscillator pan at 1 percent (the LFO count of the monophonic draw row)")
    ap.add_argument("--also-on", default="", help="non-raw mode: comma separated oscillator indices kept enabled with volume 0 (I or I:UNISON) (they draw their start phases, the measured one is read in their company)")
    ap.add_argument("--also-unison", type=int, default=1, help="unison count of the --also-on oscillators")
    ap.add_argument("--release", type=float, default=0.02, help="non-raw mode: release time of the amplitude envelope in seconds")
    ap.add_argument("--env-release", default="", help="non-raw mode: release times of further envelopes, N=S,.. (Env N, 0 based, seconds; Env 0 is the amplitude envelope)")
    ap.add_argument("--raw", action="store_true", help="keep the base preset as it is (table, other sources, FX): only RandomPhase, detune and unison stereo of the oscillator change")
    ap.add_argument("--json")
    a = ap.parse_args()
    RAW[0] = a.raw
    LANES[0] = a.separate_lanes
    SETOCT[0] = a.set_octave
    SOLO[0] = a.solo
    MINAMP[0] = a.min_amp
    MONO[0] = a.mono
    LFOS[0] = a.routed_lfos
    RELEASE[0] = a.release
    ENV_RELEASE[0] = {int(k): float(v) for k, v in (x.split("=") for x in a.env_release.split(",") if x)}
    ALSO[0] = {int(x.split(":")[0]): int(x.split(":")[1]) if ":" in x else a.also_unison for x in a.also_on.split(",") if x != ""}
    ALSO[1] = a.also_unison
    out = a.out_dir
    (out / "presets").mkdir(parents=True, exist_ok=True)
    (out / "wavs").mkdir(parents=True, exist_ok=True)
    _, _, ky = load_preset(KEYS)
    sine = ky["Oscillator0"]["WTOsc0"]
    pr, fmt, base = load_preset(a.base)
    env = {**os.environ, "AB_SAMPLE_RATE": "48000", "AB_FORMAT": "serum", "AB_BPM": "120", "AB_TRANSPORT_PLAYING": "0"}
    shift = 3.0 if a.lead_in else 0.0
    notes = a.notes.split(",")
    played = a.notes
    if a.lead_in:
        shifted = [f"{k}:{v}:{float(s) + shift}:{ln}" for k, v, s, ln in (n.split(":") for n in notes)]
        played = ",".join(a.lead_in.split(",") + shifted)
    wavs = {}
    for rp in (100, 0):
        cid = f"{a.tag}u{a.unison}o{a.osc}_rp{rp}"
        pp, w = out / "presets" / f"{cid}.SerumPreset", out / "wavs" / f"{cid}.wav"
        if not w.exists():
            save_preset(pp, pr, fmt, build(base, sine, a.osc, a.unison, rp, a.detune, a.poly))
            r = subprocess.run([REF, "--preset", str(pp), "--out", str(w), "--id", cid, "--notes", played, "--length", str(a.length + shift), "--timeout", "90"],
                               capture_output=True, env=env)
            if r.returncode != 0 or not w.exists():
                print(f"capture failed: {cid}", file=sys.stderr)
                return 1
        wavs[rp] = sf.read(w)
    (x1, sr), (x0, _) = wavs[100], wavs[0]
    u = a.unison
    # the outer lane sits at 200 * d ^ 1.25 cents, the lanes evenly spaced: m = -(u // 2) .. u // 2
    half = u // 2
    outer_cents = 200.0 * a.detune ** 1.25
    step_cents = outer_cents / max(half, 1)
    rows = []
    for item in notes:
        key, _, ts, ln = item.split(":")
        key, ts, ln = int(key), float(ts) + shift, float(ln)
        f0 = 440.0 * 2.0 ** ((key - 69.0 + 12.0 * a.octave + a.cents / 100.0) / 12.0)
        ms = list(range(-half, half + 1)) if u % 2 else [m for m in range(-half, half + 1) if m != 0]
        offs = [f0 * (2.0 ** (m * step_cents / 1200.0) - 1.0) for m in ms]
        lo, hi = ts + 0.04, ts + min(a.window, ln - 0.05)
        a1, a0 = lane_amplitudes(x1, sr, f0, lo, hi, offs), lane_amplitudes(x0, sr, f0, lo, hi, offs)
        if a.dump_amps:
            print("amps rp0 " + " ".join(f"{n}{m:+d}={abs(a0[c][i]):.4f}" for c, n in ((0, "L"), (1, "R")) for i, m in enumerate(ms)))
        cells = {}
        for ch, name in ((0, "L"), (1, "R")):
            for i, m in enumerate(ms):
                amp = abs(a0[ch][i])
                if amp < MINAMP[0] * max(np.max(np.abs(a0[0])), np.max(np.abs(a0[1]))):
                    continue
                turn = (np.angle(a1[ch][i] / a0[ch][i]) / (2 * np.pi)) % 1.0
                cells[(name, m)] = int(round(turn * 65536.0)) & 65535
        rows.append({"key": key, "start": ts, "cells": {f"{n}{m:+d}": v for (n, m), v in sorted(cells.items())}})
        print(f"{key:3d}  " + "  ".join(f"{n}{m:+d}={v:5d}" for (n, m), v in sorted(cells.items())))
    if a.json:
        Path(a.json).write_text(json.dumps(rows, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
