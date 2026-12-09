#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Reads a mod source of an LFO (its X or Y output) on the reference instrument through the Ratio-mode pitch of an oscillator.

Usage: scripts/serum-lfo-y-probe.py OUT_DIR --base PRESET --lfo N --slot S --source ID,SUB [--type plain|Lorenz|Rossler|...] [--rate R] [--length SEC] [--tag T]
  PRESET is a source preset with one mod slot S that drives the kParamPitchRatio of an oscillator in Ratio mode (the lfq probe presets of the evidence directory).
  The probe writes the variant (LFO N of the given type and rate, slot S with the source ID,SUB), renders it on the reference runner (key 60, 5.5 s) and prints
  `time source` per frame (scripts/serum-source-series.py) followed by a one-line summary: mean, min, max, number of sign changes of the slope. --type plain drops
  kParamType (the plain curve LFO). Exit 0; 1 on a failed capture.
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from serum_preset_tool import ensure_plain, load_preset, save_preset  # noqa: E402

REF = os.environ.get("SERUM_REFERENCE_RUNNER", "")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--lfo", type=int, required=True)
    ap.add_argument("--slot", type=int, required=True)
    ap.add_argument("--source", required=True)
    ap.add_argument("--type", default="")
    ap.add_argument("--rate", type=float, default=None)
    ap.add_argument("--length", type=float, default=5.5)
    ap.add_argument("--tag", default="p")
    ap.add_argument("--hop-ms", type=float, default=40.0)
    a = ap.parse_args()
    out = a.out_dir
    (out / "presets").mkdir(parents=True, exist_ok=True)
    pr, fmt, d = load_preset(a.base)
    lfo = ensure_plain(d[f"LFO{a.lfo}"])
    if a.type == "plain":
        lfo.pop("kParamType", None)
    elif a.type:
        lfo["kParamType"] = a.type
    if a.rate is not None:
        lfo["kParamRate"] = a.rate
    src = [int(x) for x in a.source.split(",")]
    d[f"ModSlot{a.slot}"]["source"] = src
    preset = out / "presets" / f"{a.tag}.SerumPreset"
    save_preset(preset, pr, fmt, d)
    case = out / a.tag
    case.mkdir(exist_ok=True)
    env = {**os.environ, "AB_SAMPLE_RATE": "48000", "AB_FORMAT": "serum", "AB_BPM": "120", "AB_TRANSPORT_PLAYING": "0"}
    r = subprocess.run([REF, "--preset", str(preset), "--out", str(case / "reference.wav"), "--id", a.tag, "--notes", f"60:100:0.1:{a.length}",
                        "--length", str(a.length + 0.5), "--timeout", "90"], capture_output=True, env=env)
    if r.returncode != 0:
        print(r.stderr.decode()[-300:], file=sys.stderr)
        return 1
    s = subprocess.run([sys.executable, str(HERE / "serum-source-series.py"), str(case), "--to", str(a.length - 0.3), "--hop-ms", str(a.hop_ms)],
                       capture_output=True, text=True)
    (case / "series.txt").write_text(s.stdout)
    v = np.array([float(line.split()[1]) for line in s.stdout.splitlines()])
    sl = np.sign(np.diff(v))
    print(f"{a.tag}: mean {v.mean():.4f} min {v.min():.4f} max {v.max():.4f} slope changes {int(np.sum(sl[1:] * sl[:-1] < 0))}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
