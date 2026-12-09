#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Amount sweep of one modulation route onto one destination of a probe preset: depth in the reference instrument against the native engine.

Usage: scripts/serum-global-sweep.py discover REGEX [--limit N]
       scripts/serum-global-sweep.py sweep OUT_DIR --dest TYPE:ID:PARAM:PARAM_ID --amounts 10,25,50,100 [--measure pitch|level|glide|offset]|level|glide] [--source ID,SUB]
                                           [--lfo-rate HZ] [--shape tri|sine] --base PRESET [--set MODULE.PARAM=JSON]... [--notes NOTES] [--duration SEC]
                                           [--bipolar 0|1] [--tier high|low] [--center-fixed]
  discover: lists the distinct (type, module id, parameter name, parameter id) of the modulation slots of the factory presets whose destination parameter
    matches REGEX (needs SERUM_ROOT).
  sweep: one probe preset per amount (FX off, every other slot bypassed, one oscillator, a triangle or sine LFO in Trig mode on slot 0), rendered by the
    reference runner and the native engine. Prints per amount the peak to peak swing of the reference and the native render: --measure pitch gives octaves
    (zero crossing pitch track), --measure level gives dB (RMS per 20 ms). Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools of build-dev.
  Default source: LFO 1 of the file (source id 6,25 = the first LFO module `LFO0`); --lfo-rate is in Hz (free rate). Exit 0 / 1.
"""
import argparse
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
sys.path.insert(0, str(HERE))
from serum_preset_tool import apply_modifications, ensure_plain, load_preset, save_preset  # noqa: E402


def _load(name: str, file: str):
    spec = importlib.util.spec_from_file_location(name, HERE / file)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def discover(a) -> int:
    root = Path(os.environ["SERUM_ROOT"]) / "Presets/Factory"
    rx = re.compile(a.regex)
    seen: dict[tuple, int] = {}
    for n, path in enumerate(sorted(root.rglob("*.SerumPreset"))):
        if n >= a.limit:
            break
        try:
            _, _, data = load_preset(path)
        except Exception:
            continue
        for k in range(64):
            ms = data.get(f"ModSlot{k}")
            if isinstance(ms, dict) and rx.search(str(ms.get("destModuleParamName", ""))):
                key = (ms.get("destModuleTypeString"), ms.get("destModuleID"), ms.get("destModuleParamName"), ms.get("destModuleParamID"))
                seen[key] = seen.get(key, 0) + 1
                if a.files:
                    print(path.relative_to(root), k, ms.get("source"), ms.get("plainParams"))
    for key, count in sorted(seen.items(), key=lambda kv: str(kv[0])):
        print(*key, f"x{count}")
    return 0


def make_preset(base: Path, dst: Path, dest: tuple, amount: float, a) -> None:
    prefix, fmt, raw = load_preset(base)
    data = apply_modifications(raw, disable_fx=True)
    for k in range(64):
        ms = data.get(f"ModSlot{k}")
        if isinstance(ms, dict) and isinstance(ms.get("source"), list) and any(x != 0 for x in ms["source"]):
            ensure_plain(ms)["kParamBypass"] = 1.0
    src = [int(v) for v in a.source.split(",")]
    slot = data["ModSlot0"]
    slot["source"] = src
    slot["destModuleTypeString"], slot["destModuleID"], slot["destModuleParamName"], slot["destModuleParamID"] = dest[0], int(dest[1]), dest[2], int(dest[3])
    pp = ensure_plain(slot)
    pp["kParamAmount"] = float(amount)
    pp["kParamBipolar"] = float(a.bipolar)
    pp["kParamBypass"] = 0.0
    if a.lfo_from:
        import copy
        src_path, _, module = a.lfo_from.rpartition(":")
        data[f"LFO{a.lfo_index}"] = copy.deepcopy(load_preset(Path(src_path))[2][module])
    else:
        ensure_plain(data[f"LFO{a.lfo_index}"]).update({"kParamMode": "Trig", "kParamRate": float(a.lfo_rate), "kParamBeatSync": 0.0, "kParamSmooth": 0.0})
    cd = data[f"LFO{a.lfo_index}"]["curveData"]
    if a.shape == "tri" and not a.lfo_from:
        cd.update({"numPoints": 2, "xVals": [0.0, 0.5, 1.0], "yVals": [0.0, 1.0, 0.0], "curveVals": [0.5, 0.5, 0.5], "loopbackPointNum": 481})
    for item in a.set:
        path, _, value = item.partition("=")
        mod, _, name = path.rpartition(".")
        top, _, sub = mod.partition("/")
        block = data[top][sub] if sub else data[top]
        ensure_plain(block)[name] = json.loads(value)
    save_preset(dst, prefix, fmt, data)


def pitch_frames(y: np.ndarray, sr: int, hop: int) -> np.ndarray:
    """Spectral peak pitch (Hz) per frame of 4096 samples, parabolic interpolation, search band 60 .. 1500 Hz."""
    n, pad = 4096, 4
    w = np.hanning(n)
    freqs = []
    for i in range(0, len(y) - n, hop):
        sp = np.abs(np.fft.rfft(y[i:i + n] * w, n * pad))
        lo, hi = int(60 * n * pad / sr), int(1500 * n * pad / sr)
        k = lo + int(np.argmax(sp[lo:hi]))
        a, b, c = np.log(sp[k - 1] + 1e-12), np.log(sp[k] + 1e-12), np.log(sp[k + 1] + 1e-12)
        freqs.append((k + 0.5 * (a - c) / (a - 2 * b + c)) * sr / (n * pad))
    return np.array(freqs)


def swing(wav: Path, kind: str, start_ms: float, t0: float, t1: float, glide_start: float = 0.7, win_ms: float = 20.0) -> float:
    f0 = _load("f0track", "serum-f0-track.py")
    y, sr = f0.load(wav)
    y = y[int(start_ms * sr / 1000):]
    y = y[int(t0 * sr):int(t1 * sr)]
    if kind == "pitch":
        f = pitch_frames(y, sr, 512)
        return float(np.log2(f.max() / f.min()))
    if kind == "offset":  # octaves of the median pitch over the window above the pitch of note 48 (130.813 Hz)
        return float(np.log2(np.median(pitch_frames(y, sr, 512)) / 130.8128))
    if kind == "glide":  # octaves the pitch has moved 0.5 s after --glide-start (the pitch before it is the median of the frames up to 20 ms before)
        hop = 256
        f = pitch_frames(y, sr, hop)
        t = t0 + (np.arange(len(f)) * hop + 2048) / sr
        before = np.median(f[t < glide_start - 0.02])
        return float(np.log2(f[int(np.argmin(np.abs(t - (glide_start + 0.5))))] / before))
    win = int(win_ms * 0.001 * sr)
    n = len(y) // win
    rms = np.sqrt((y[:n * win].reshape(n, win) ** 2).mean(axis=1)) + 1e-9
    return float(20 * np.log10(rms.max() / rms.min()))


def sweep(a) -> int:
    root, runner = os.environ.get("SERUM_ROOT"), os.environ.get("SERUM_REFERENCE_RUNNER")
    if not root or not runner:
        print("set SERUM_ROOT and SERUM_REFERENCE_RUNNER", file=sys.stderr)
        return 1
    dest = a.dest.split(":")
    out = a.out_dir
    (out / "presets").mkdir(parents=True, exist_ok=True)
    amounts = [float(v) for v in a.amounts.split(",")]
    cases = []
    for amt in amounts:
        name = "a" + f"{amt:g}".replace(".", "p").replace("-", "m")
        make_preset(a.base, out / "presets" / f"{name}.SerumPreset", dest, amt, a)
        cases.append({"id": name, "preset": f"presets/{name}.SerumPreset", "notes": a.notes, "duration": a.duration, "phase": "stochastic", "cohort": "calibration"})
    mpath = out / "manifest.json"
    mpath.write_text(json.dumps({"default_thresholds": {}, "cases": cases}, indent=2) + "\n")
    rdir = out / f"run-{a.tier}"
    if not (a.reuse and rdir.exists()):
        if rdir.exists():
            shutil.rmtree(rdir)
        subprocess.run(["python3", str(HERE / "serum-parity.py"), str(mpath), "--tier", a.tier, "--out", str(rdir), "--preset-root", str(out), "--serum-root", root,
                        "--importer", str(REPO / "build-dev/tools/serum-import/synthyboy_serum_import"), "--native", str(REPO / "build-dev/tools/preset-render/synthyboy_ref_render"),
                        "--reference-runner", runner], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    unit = {"pitch": "oct peak to peak", "level": "dB peak to peak", "glide": "octaves moved 0.5 s after the second note", "offset": "octaves above note 48"}[a.measure]
    print(f"{'amount':>8s} {'reference':>10s} {'native':>10s} {'ratio':>8s}  ({unit})")
    for amt, c in zip(amounts, cases):
        d = rdir / c["id"]
        r = swing(d / "reference.wav", a.measure, 100.0, a.t0, a.t1, a.glide_start, a.win_ms)
        n = swing(d / "native.wav", a.measure, 100.0, a.t0, a.t1, a.glide_start, a.win_ms)
        print(f"{amt:8g} {r:10.4f} {n:10.4f} {n / r if r else float('nan'):8.3f}")
    for c in cases:  # the per-case import copy is not needed after the renders
        shutil.rmtree(rdir / c["id"] / "content", ignore_errors=True)
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    d = sub.add_parser("discover")
    d.add_argument("regex")
    d.add_argument("--limit", type=int, default=100000)
    d.add_argument("--files", action="store_true", help="also print the preset path and the slot of every hit")
    s = sub.add_parser("sweep")
    s.add_argument("out_dir", type=Path)
    s.add_argument("--dest", required=True)
    s.add_argument("--amounts", default="10,25,50,100")
    s.add_argument("--measure", choices=["pitch", "level", "glide", "offset"], default="pitch")
    s.add_argument("--source", default="6,25")
    s.add_argument("--lfo-rate", type=float, default=2.0)
    s.add_argument("--shape", choices=["tri", "sine"], default="tri")
    s.add_argument("--base", type=Path, required=True, help="a one-oscillator probe preset (a WT oscillator, no filter)")
    s.add_argument("--set", action="append", default=[])
    s.add_argument("--notes", default="48:100:0.1:1.4")
    s.add_argument("--duration", type=float, default=2.0)
    s.add_argument("--bipolar", type=int, default=1)
    s.add_argument("--tier", default="high", choices=["high", "low"])
    s.add_argument("--lfo-index", type=int, default=0, help="the LFO module (0 .. 9) that takes the LFO of the probe; pass --source (6+N),0 for it; --set LFO0.* still targets LFO 0")
    s.add_argument("--lfo-from", help="FILE:MODULE, copy this LFO module (shape, mode, rate) of a preset into LFO 1 of the probe instead of the built-in one")
    s.add_argument("--win-ms", type=float, default=20.0, help="RMS window for --measure level")
    s.add_argument("--reuse", action="store_true", help="only analyse the renders of an earlier call")
    s.add_argument("--t0", type=float, default=0.15)
    s.add_argument("--glide-start", type=float, default=0.7, help="start (s) of the second note for --measure glide")
    s.add_argument("--t1", type=float, default=1.4)
    a = ap.parse_args()
    return discover(a) if a.cmd == "discover" else sweep(a)


if __name__ == "__main__":
    sys.exit(main())
