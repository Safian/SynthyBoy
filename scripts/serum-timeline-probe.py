#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Pitch and level over time of a note script on the reference instrument and on the native engine, for variants of one calibration case (a mono / legato probe).

Usage: scripts/serum-timeline-probe.py OUT_DIR --notes NOTES [--case h2-bell] [--osc 1] [--only osc1] [--hop 0.1] [--duration 3] [--ops "set:...;key:..."] NAME=OPS ...
  Every NAME=OPS is one variant (serum-variants.py ops after the base: the oscillator alone, no filter, no warp, a flat envelope, no modulation, FX off). NOTES is the note list
  `key:velocity:start:length,...` of the manifest. Prints per variant and per hop of the capture: time, strongest spectral line (Hz) and rms (dB) of the reference and of the
  native render. Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools (scripts/serum-variants.py). Exit 0 / 1.
"""
import argparse
import shutil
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


def frames(path: Path, hop: float, n: int):
    y, sr = load(path)
    out = []
    win = int(0.08 * sr)
    for k in range(n):
        i = int(k * hop * sr)
        seg = y[i:i + win]
        if len(seg) < win // 2:
            out.append((float("nan"), -120.0))
            continue
        rms = float(np.sqrt((seg ** 2).mean()))
        if rms < 1e-5:
            out.append((float("nan"), -120.0))
            continue
        sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 8 * len(seg)))
        f = np.fft.rfftfreq(8 * len(seg), 1.0 / sr)
        band = (f >= 40) & (f <= 8000)
        out.append((float(f[int(np.argmax(np.where(band, sp, 0.0)))]), 20 * np.log10(rms)))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("variants", nargs="+", help="NAME=OPS")
    ap.add_argument("--notes", required=True)
    ap.add_argument("--case", default="h2-bell")
    ap.add_argument("--osc", type=int, default=1)
    ap.add_argument("--only")
    ap.add_argument("--hop", type=float, default=0.1)
    ap.add_argument("--duration", type=float, default=3.0)
    ap.add_argument("--ops", default="")
    a = ap.parse_args()
    o = a.osc
    base = (f"only:{a.only or f'osc{o}'};nofilter0;nofilter1;nomod;"
            f"set:Oscillator{o}/WTOsc{o}.kParamWarpMenu=\"kNoWarp\";set:Oscillator{o}/WTOsc{o}.kParamTablePos=0;set:Oscillator{o}.kParamVolume=0.5;"
            "set:Env0.kParamAttack=0.0;set:Env0.kParamHold=0.0;set:Env0.kParamDecay=1.0;set:Env0.kParamSustain=1.0;set:Env0.kParamRelease=0.1")
    if a.ops:
        base += ";" + a.ops
    variants = [f"{v.partition('=')[0]}={base};{v.partition('=')[2]}" if v.partition("=")[2] else f"{v.partition('=')[0]}={base}" for v in a.variants]
    cmd = [sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir), "--notes", a.notes, "--duration", str(a.duration)] + variants
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    n = int(a.duration / a.hop)
    for v in a.variants:
        name = v.partition("=")[0]
        d = a.out_dir / "run" / name
        r, c = frames(d / "reference.wav", a.hop, n), frames(d / "native.wav", a.hop, n)
        print(f"== {name}")
        print(f"{'t':>5s} {'ref Hz':>8s} {'nat Hz':>8s} {'ref dB':>8s} {'nat dB':>8s}")
        for k in range(n):
            print(f"{k * a.hop:5.2f} {r[k][0]:8.1f} {c[k][0]:8.1f} {r[k][1]:8.1f} {c[k][1]:8.1f}")
        shutil.rmtree(d / "content", ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
