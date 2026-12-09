#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The values of a per-note modulation source (default 21, Random) on the reference instrument and on the native engine, read through the volume of one oscillator.

Usage: scripts/serum-random-source.py OUT_DIR [--case s22-mal-hybrid-balafon] [--manifest FILE] [--source 21] [--sub 0] [--osc 1] [--slot 21] [--notes N] [--key 60] [--gap 0.5]
                                       [--length 0.3] [--bipolar 0] [--extra OP;OP...]
  Variant `cal`: one note per macro value 0, 10, .. 100 (slot onto the oscillator volume, amount 100, oscillator volume 0, no filter, no warp): the level table of the route (rms dB of
  the note body). Variant `src`: N notes of the same key GAP seconds apart with the source in the slot; the level of each note is turned into a source value by the table. Prints per
  note: the reference value, the native value (the table of each engine for its own render). Every capture is cached by scripts/serum-variants.py (--cache OUT_DIR/cache).
  Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools. Exit 0 / 1.
"""
import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parent


def load(path):
    sr, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.dtype.kind == "i" or np.abs(d).max() > 4:
        d /= 32768.0
    return (d.mean(axis=1) if d.ndim > 1 else d), sr


def rms_db(y):
    return float(20 * np.log10(np.sqrt((y ** 2).mean()) + 1e-12))


def levels(path, starts, length):
    y, sr = load(path)
    off = int(0.1 * sr)  # the render carries a 100 ms preroll
    return [rms_db(y[off + int((s + 0.05) * sr): off + int((s + 0.05 + length) * sr)]) for s in starts]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--case", default="s22-mal-hybrid-balafon")
    ap.add_argument("--manifest", type=Path, default=REPO / "tools/preset-render/serum-factory-survey.json")
    ap.add_argument("--source", type=int, default=21)
    ap.add_argument("--sub", type=int, default=0)
    ap.add_argument("--osc", type=int, default=1)
    ap.add_argument("--slot", type=int, default=21)
    ap.add_argument("--notes", type=int, default=20)
    ap.add_argument("--key", type=int, default=60)
    ap.add_argument("--gap", type=float, default=0.5)
    ap.add_argument("--length", type=float, default=0.2)
    ap.add_argument("--bipolar", type=int, default=0)
    ap.add_argument("--extra", default="")
    a = ap.parse_args()
    o, s = a.osc, a.slot
    dest = (f"key:ModSlot{s}.destModuleTypeString=\"Oscillator\";key:ModSlot{s}.destModuleID={o};key:ModSlot{s}.destModuleParamName=\"kParamVolume\";"
            f"key:ModSlot{s}.destModuleParamID=1;set:ModSlot{s}.kParamAmount=100;set:ModSlot{s}.kParamBipolar={a.bipolar}")
    base = (f"only:osc{o};nofilter0;nofilter1;keep:{s};set:Oscillator{o}/WTOsc{o}.kParamWarpMenu=\"kNoWarp\";set:Oscillator{o}/WTOsc{o}.kParamWarpMenu2=\"kNoWarp\";"
            f"set:Oscillator{o}/WTOsc{o}.kParamTablePos=0;set:Oscillator{o}.kParamVolume=0;" + dest)
    if a.extra:
        base += ";" + a.extra
    vals = [2, 5] + list(range(10, 101, 10))
    cal_notes = ",".join(f"{a.key}:100:{0.1 + i * a.gap:g}:{a.length:g}" for i in range(len(vals)))
    # calibration: the macro of the slot takes every value in one variant each (the value is a plain parameter of the macro)
    variants = [f"cal{v}={base};key:ModSlot{s}.source=[25,0];set:Macro0.kParamValue={v}" for v in vals]
    res = subprocess.run([sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir / "cal"), "--manifest", str(a.manifest), "--cache", str(a.out_dir / "cache"),
                          "--notes", f"{a.key}:100:0.1:{a.length:g}", "--duration", "1"] + variants, capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    srcnotes = ",".join(f"{a.key}:100:{0.1 + i * a.gap:g}:{a.length:g}" for i in range(a.notes))
    res = subprocess.run([sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir / "src"), "--manifest", str(a.manifest), "--cache", str(a.out_dir / "cache"),
                          "--notes", srcnotes, "--duration", f"{0.2 + a.notes * a.gap:g}", f"src={base};key:ModSlot{s}.source=[{a.source},{a.sub}]"], capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    out = []
    for who in ("reference", "native"):
        table = np.array([levels(a.out_dir / "cal" / "run" / f"cal{v}" / f"{who}.wav", [0.0], a.length)[0] for v in vals])
        lv = np.array(levels(a.out_dir / "src" / "run" / "src" / f"{who}.wav", [i * a.gap for i in range(a.notes)], a.length))
        order = np.argsort(table)
        out.append(np.interp(lv, table[order], np.array(vals)[order] / 100.0))
        print(f"{who} table dB: " + " ".join(f"{t:.1f}" for t in table))
    print("note  reference  native")
    for i in range(a.notes):
        print(f"{i:4d}  {out[0][i]:9.3f}  {out[1][i]:7.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
