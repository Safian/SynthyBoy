#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Played frequency of one oscillator in Ratio pitch mode over a macro driven modulation slot on its ratio, measured on the reference instrument.

Usage: scripts/serum-ratio-mod-probe.py OUT_DIR [--case h2-bell] [--osc 1] [--slot 11] [--macro 4] [--ratio R] [--hz HZ] [--curve C]
                                        [--amounts "25 50 100"] [--values "0 25 50 75 100"] [--key 60] [--target kParamPitchRatio] [--target-id 7] [--native]
  Builds, from the case preset, one variant per (amount, macro value): the oscillator alone, no filter, no warp, table position 0 (a sine),
  Ratio mode with ratio R and Hz offset HZ, only modulation slot SLOT kept, its source the macro MACRO (0 based), amount and macro value from the grid
  (CURVE sets kParamCurveIn of the slot when given). Prints `amount value  f_hz  f/f_unmodulated` with f the strongest spectral line of the reference
  capture (0.5 s .. 1.0 s of the capture). The unmodulated frequency is the value 0 / amount 0 row (always added). --native also prints the
  score lines of serum-variants.py. Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools. Exit 0 / 1.
"""
import argparse
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def peak_hz(wav: Path) -> float:
    out = subprocess.run([sys.executable, str(HERE / "serum-spectrum-peaks.py"), str(wav), "--start", "0.5", "--len", "0.5", "--top", "1", "--fmin", "20", "--fmax", "20000"],
                         capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1] == "Hz":
            return float(parts[0])
    raise SystemExit(f"no peak in {wav}: {out}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--case", default="h2-bell")
    ap.add_argument("--osc", type=int, default=1)
    ap.add_argument("--slot", type=int, default=11)
    ap.add_argument("--macro", type=int, default=4)
    ap.add_argument("--ratio", type=float, default=1.0)
    ap.add_argument("--hz", type=float, default=0.0)
    ap.add_argument("--curve", type=float)
    ap.add_argument("--amounts", default="25 50 100")
    ap.add_argument("--values", default="0 25 50 75 100")
    ap.add_argument("--key", type=int, default=60)
    ap.add_argument("--target", default="kParamPitchRatio")
    ap.add_argument("--target-id", type=int, default=7)
    ap.add_argument("--native", action="store_true")
    a = ap.parse_args()
    o = a.osc
    base = (f"only:osc{o};nofilter0;nofilter1;keep:{a.slot};"
            f"set:Oscillator{o}/WTOsc{o}.kParamWarpMenu=\"kNoWarp\";set:Oscillator{o}/WTOsc{o}.kParamTablePos=0;"
            f"set:Oscillator{o}.kParamPitchMode=\"Ratio\";set:Oscillator{o}.kParamPitchRatio={a.ratio};set:Oscillator{o}.kParamHzOffset={a.hz};"
            f"set:Oscillator{o}.kParamVolume=0.5;key:ModSlot{a.slot}.source=[{25 + a.macro},0];key:ModSlot{a.slot}.destModuleParamName=\"{a.target}\";key:ModSlot{a.slot}.destModuleParamID={a.target_id}")
    if a.curve is not None:
        base += f";set:ModSlot{a.slot}.kParamCurveIn={a.curve}"
    grid = [(0.0, 0.0)]
    for amt in a.amounts.split():
        for val in a.values.split():
            grid.append((float(amt), float(val)))
    variants = [f"a{amt:g}_v{val:g}={base};set:ModSlot{a.slot}.kParamAmount={amt};set:Macro{a.macro}.kParamValue={val}" for amt, val in grid]
    cmd = [sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir), "--notes", f"{a.key}:100:0.1:1.5", "--duration", "2"] + variants
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    if a.native:
        print(res.stdout)
    f0 = None
    for amt, val in grid:
        f = peak_hz(a.out_dir / "run" / f"a{amt:g}_v{val:g}" / "reference.wav")
        f0 = f0 or f
        print(f"{amt:6g} {val:6g}  {f:9.2f} Hz  x{f / f0:.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
