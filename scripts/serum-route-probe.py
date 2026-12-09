#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Value of one modulation route (a macro driven slot onto any destination) on the reference instrument and on the native engine, over a grid of slot amounts and macro values.

Usage: scripts/serum-route-probe.py OUT_DIR --target-type TYPE --target-id ID --target PARAM --target-param-id N [--case h2-bell] [--osc 1] [--slot 11] [--macro 4]
                                    [--measure level|pitch|centroid|noise-level] [--amounts "25 50 100"] [--values "0 25 50 75 100"] [--key 60] [--curve C]
                                    [--extra OP;OP...] [--only osc0|osc1|osc2|noise|sub] [--notes NOTES] [--duration SEC] [--from 0.5] [--to 1.0]
  Builds, from the calibration case CASE, one variant per (amount, macro value): the oscillator OSC alone (or --only), no filter, no warp, table position 0, only modulation
  slot SLOT kept, its source the macro MACRO (0 based), its destination the given type / module id / parameter name / parameter id, amount and macro value from the grid
  (--curve sets kParamCurveIn of the slot). --extra appends serum-variants.py ops (set:/key:/...) to every variant. Each variant is rendered by the reference runner and by the
  native import. The measure is read from the window --from .. --to (seconds of the capture) of the mean channel:
    hz        the strongest spectral line in Hz, absolute
    level     rms in dB relative to the row amount 0 / value 0
    pitch     the strongest spectral line in octaves relative to the same row
    centroid  the spectral centroid in Hz (20 Hz .. 20 kHz), absolute
  Prints `amount value  reference  native` per row. Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools (scripts/serum-variants.py). Exit 0 / 1.
"""
import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent


def load(path: Path):
    sr, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.dtype.kind == "i" or np.abs(d).max() > 4:
        d /= 32768.0
    return (d.mean(axis=1) if d.ndim > 1 else d), sr


def tag(amt: float, val: float) -> str:
    return f"a{amt:g}_v{val:g}".replace("-", "m").replace(".", "p")


def measure(path: Path, kind: str, t0: float, t1: float) -> float:
    y, sr = load(path)
    y = y[int(t0 * sr):int(t1 * sr)]
    if kind == "level":
        return float(20 * np.log10(np.sqrt((y ** 2).mean()) + 1e-12))
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)), len(y) * 2))
    f = np.fft.rfftfreq(len(y) * 2, 1.0 / sr)
    band = (f >= 20) & (f <= 20000)
    if kind == "centroid":
        return float((f[band] * sp[band] ** 2).sum() / ((sp[band] ** 2).sum() + 1e-30))
    k = int(np.argmax(np.where(band, sp, 0.0)))
    return float(f[k])  # pitch: the spectral line in Hz, turned into octaves by the caller


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--target-type", required=True)
    ap.add_argument("--target-id", type=int, required=True)
    ap.add_argument("--target", required=True)
    ap.add_argument("--target-param-id", type=int, required=True)
    ap.add_argument("--case", default="h2-bell")
    ap.add_argument("--osc", type=int, default=1)
    ap.add_argument("--only", help="the one source kept (default osc<OSC>)")
    ap.add_argument("--slot", type=int, default=11)
    ap.add_argument("--macro", type=int, default=4)
    ap.add_argument("--measure", choices=["level", "pitch", "hz", "centroid"], default="level")
    ap.add_argument("--amounts", default="25 50 100")
    ap.add_argument("--values", default="0 25 50 75 100")
    ap.add_argument("--key", type=int, default=60)
    ap.add_argument("--curve", type=float)
    ap.add_argument("--bipolar", type=int, choices=[0, 1], help="kParamBipolar of the slot (default: the case slot as it is)")
    ap.add_argument("--extra", default="")
    ap.add_argument("--notes")
    ap.add_argument("--duration", type=float, default=2.0)
    ap.add_argument("--from", dest="t0", type=float, default=0.5)
    ap.add_argument("--to", dest="t1", type=float, default=1.0)
    a = ap.parse_args()
    o = a.osc
    only = a.only or f"osc{o}"
    base = (f"only:{only};nofilter0;nofilter1;keep:{a.slot};"
            f"set:Oscillator{o}/WTOsc{o}.kParamWarpMenu=\"kNoWarp\";set:Oscillator{o}/WTOsc{o}.kParamTablePos=0;set:Oscillator{o}.kParamVolume=0.5;"
            f"key:ModSlot{a.slot}.source=[{25 + a.macro},0];key:ModSlot{a.slot}.destModuleTypeString=\"{a.target_type}\";key:ModSlot{a.slot}.destModuleID={a.target_id};"
            f"key:ModSlot{a.slot}.destModuleParamName=\"{a.target}\";key:ModSlot{a.slot}.destModuleParamID={a.target_param_id}")
    if a.curve is not None:
        base += f";set:ModSlot{a.slot}.kParamCurveIn={a.curve}"
    if a.bipolar is not None:
        base += f";set:ModSlot{a.slot}.kParamBipolar={a.bipolar}"
    if a.extra:
        base += ";" + a.extra
    grid = [(0.0, 0.0)] + [(float(amt), float(val)) for amt in a.amounts.split() for val in a.values.split()]
    grid = [g for i, g in enumerate(grid) if g not in grid[:i]]
    variants = [f"{tag(amt, val)}={base};set:ModSlot{a.slot}.kParamAmount={amt};set:Macro{a.macro}.kParamValue={val}" for amt, val in grid]
    notes = a.notes or f"{a.key}:100:0.1:1.5"
    cmd = [sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir), "--notes", notes, "--duration", str(a.duration)] + variants
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    ref0 = nat0 = None
    unit = {"level": "dB re row 0", "pitch": "octaves re row 0", "hz": "Hz of the strongest line", "centroid": "Hz"}[a.measure]
    print(f"{'amount':>6s} {'value':>6s} {'reference':>10s} {'native':>10s}  ({unit})")
    for amt, val in grid:
        d = a.out_dir / "run" / tag(amt, val)
        r = measure(d / "reference.wav", a.measure, a.t0, a.t1)
        n = measure(d / "native.wav", a.measure, a.t0, a.t1)
        if ref0 is None:
            ref0, nat0 = r, n
        if a.measure == "level":
            r, n = r - ref0, n - nat0
        elif a.measure == "pitch":
            r, n = float(np.log2(r / ref0)), float(np.log2(n / nat0))
        print(f"{amt:6g} {val:6g} {r:10.4f} {n:10.4f}")
    for amt, val in grid:  # the per-variant import copy is not needed after the renders
        import shutil
        shutil.rmtree(a.out_dir / "run" / tag(amt, val) / "content", ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
