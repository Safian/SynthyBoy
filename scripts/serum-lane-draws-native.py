#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""RandomPhase start draws of the native engine next to the reference, for a capture made by scripts/serum-lane-draws.py.

Usage: scripts/serum-lane-draws-native.py OUT_DIR --osc N --unison U [--notes NOTES] [--lead-in NOTES] [--length S] [--detune D] [--tag T] [--octave N] [--cents C] [--min-amp F]
  OUT_DIR is the output directory of scripts/serum-lane-draws.py run with the same --osc / --unison / --notes / --lead-in / --length / --detune / --tag (it holds presets/<id>.SerumPreset
  and wavs/<id>.wav of the RandomPhase 100 and 0 captures). The two presets are imported and rendered by the native engine (build-dev importer and ref_render, through
  scripts/serum-parity.py) and the lane phases of the native captures are fitted the same way. Per note two lines: the reference cells and the native cells with the
  difference in Q0.16 turns in brackets (native minus reference, wrapped). Needs the built tools of build-dev. Exit 0 / 1.
"""
import argparse
import importlib.util
import json
import os
import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

REPO = Path(__file__).resolve().parent.parent
_spec = importlib.util.spec_from_file_location("serum_lane_draws", Path(__file__).resolve().parent / "serum-lane-draws.py")
LD = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(LD)


def fit(a, notes, shift, x1, x0, sr, offset):
    half = a.unison // 2
    step_cents = 200.0 * a.detune ** 1.25 / max(half, 1)
    rows = []
    for item in notes:
        key, _, ts, ln = item.split(":")
        key, ts, ln = int(key), float(ts) + shift, float(ln)
        f0 = 440.0 * 2.0 ** ((key - 69.0 + 12.0 * a.octave + a.cents / 100.0) / 12.0)
        ms = list(range(-half, half + 1)) if a.unison % 2 else [m for m in range(-half, half + 1) if m != 0]
        offs = [f0 * (2.0 ** (m * step_cents / 1200.0) - 1.0) for m in ms]
        lo, hi = ts + offset + 0.04, ts + offset + min(0.34, ln - 0.05)
        a1, a0 = LD.lane_amplitudes(x1, sr, f0, lo, hi, offs), LD.lane_amplitudes(x0, sr, f0, lo, hi, offs)
        cells = {}
        for ch, name in ((0, "L"), (1, "R")):
            for i, m in enumerate(ms):
                if abs(a0[ch][i]) < a.min_amp * max(np.max(np.abs(a0[0])), np.max(np.abs(a0[1]))):
                    continue
                turn = (np.angle(a1[ch][i] / a0[ch][i]) / (2 * np.pi)) % 1.0
                cells[f"{name}{m:+d}"] = int(round(turn * 65536.0)) & 65535
        rows.append({"key": key, "start": ts, "cells": cells})
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--osc", type=int, default=0)
    ap.add_argument("--unison", type=int, default=3)
    ap.add_argument("--notes", default=LD.CAL_NOTES)
    ap.add_argument("--lead-in", default="")
    ap.add_argument("--length", type=float, default=4.0)
    ap.add_argument("--detune", type=float, default=0.5)
    ap.add_argument("--tag", default="")
    ap.add_argument("--octave", type=int, default=0)
    ap.add_argument("--cents", type=float, default=0.0)
    ap.add_argument("--min-amp", type=float, default=0.1)
    a = ap.parse_args()
    out = a.out_dir
    shift = 3.0 if a.lead_in else 0.0
    notes = a.notes.split(",")
    played = a.notes
    if a.lead_in:
        played = ",".join(a.lead_in.split(",") + [f"{k}:{v}:{float(s) + shift}:{ln}" for k, v, s, ln in (n.split(":") for n in notes)])
    cids = [f"{a.tag}u{a.unison}o{a.osc}_rp{rp}" for rp in (100, 0)]
    for cid in cids:
        if not (out / "wavs" / f"{cid}.wav").is_file():
            print(f"missing capture {out / 'wavs' / (cid + '.wav')}: run scripts/serum-lane-draws.py first", file=sys.stderr)
            return 1
    cases = [{"id": cid, "preset": f"presets/{cid}.SerumPreset", "notes": played, "duration": a.length + shift, "phase": "stochastic", "cohort": "calibration",
              "reference": str(out / "wavs" / f"{cid}.wav")} for cid in cids]
    nat = out / "native"
    nat.mkdir(exist_ok=True)
    (nat / "manifest.json").write_text(json.dumps({"default_thresholds": {}, "cases": cases}, indent=2) + "\n")
    done = subprocess.run(["python3", str(REPO / "scripts/serum-parity.py"), str(nat / "manifest.json"), "--tier", "high", "--out", str(nat / "run"),
                           "--importer", str(REPO / "build-dev/tools/serum-import/synthyboy_serum_import"), "--native", str(REPO / "build-dev/tools/preset-render/synthyboy_ref_render"),
                           "--preset-root", str(out), "--serum-root", os.environ.get("SERUM_ROOT", "/Library/Audio/Presets/Xfer Records/Serum 2 Presets"),
                           "--reference-runner", LD.REF], capture_output=True, text=True)
    if done.returncode != 0:
        print(done.stdout[-1500:], done.stderr[-1500:], sep="\n", file=sys.stderr)
        return 1
    ref1, sr = sf.read(out / "wavs" / f"{cids[0]}.wav")
    ref0, _ = sf.read(out / "wavs" / f"{cids[1]}.wav")
    nat1, _ = sf.read(nat / "run" / cids[0] / "native.wav")
    nat0, _ = sf.read(nat / "run" / cids[1] / "native.wav")

    def onset(x):
        return int(np.argmax(np.abs(x[:, 0]) + np.abs(x[:, 1]) > 1e-4))

    offset = (onset(nat0) - onset(ref0)) / sr
    ref_rows = fit(a, notes, shift, ref1, ref0, sr, 0.0)
    nat_rows = fit(a, notes, shift, nat1, nat0, sr, offset)
    for r, n in zip(ref_rows, nat_rows):
        print(f"{r['key']:3d}  ref    " + "  ".join(f"{k}={v:5d}" for k, v in r["cells"].items()))
        print("     native " + "  ".join(f"{k}={n['cells'].get(k, -1):5d}({((n['cells'].get(k, 0) - v + 32768) % 65536) - 32768:+d})" for k, v in r["cells"].items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
