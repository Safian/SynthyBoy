#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Static transfer curve of a warp type: a slow ramp table through the warp, output against input, reference against native.

Usage: scripts/serum-warp-transfer-probe.py OUT_DIR [--case h-brass] [--warp kDistDiode2] [--warp-key kParamWarpMenu] [--amount-key kParamWarp]
                                            [--amps "0.01 0.05 0.2 1"] [--amounts "0 0.25 0.5 1"] [--note 24] [--points 9] [--shape ramp] [--csv FILE]
  One oscillator of the case alone (no filter, no modulation, one unison voice, table position 0, no random phase), an embedded ramp table
  (-A .. +A over the cycle) per amplitude A, the warp type at every amount, plus a kNoWarp variant per amplitude. The note is low and long;
  the cycle is folded over 256 phase bins from 0.5 s to 1.0 s of each capture, the ramp reset (largest step down of the kNoWarp capture of the same
  engine) is the phase origin. Prints per amplitude and amount `ref` and `nat` rows: the output at --points evenly spaced inputs (input = -A + 2 A x phase),
  as a multiple of the kNoWarp output peak of the same engine at A = 1 (so the numbers are output / (level of the preset), input in units of the full ramp).
  Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools. Exit 0 / 1.
"""
import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent
BINS = 256


def tag(v: float) -> str:
    return format(v, "g").replace(".", "p").replace("-", "m")


def make_table(path: Path, amp: float, shape: str) -> None:
    subprocess.run([sys.executable, str(HERE / "serum-make-table.py"), str(path), "--shape", shape, "--amp", str(amp)], check=True, capture_output=True)


def fold(wav: Path, hz: float, start: float, length: float, t_on: float):
    rate, x = wavfile.read(wav)
    x = np.asarray(x, dtype=np.float64)
    x = x[:, 0] if x.ndim > 1 else x
    n = np.arange(int(start * rate), int((start + length) * rate))
    ph = ((n / rate - t_on) * hz) % 1.0
    b = np.minimum((ph * BINS).astype(int), BINS - 1)
    sums = np.bincount(b, weights=x[n], minlength=BINS)
    cnt = np.maximum(np.bincount(b, minlength=BINS), 1)
    return sums / cnt


def estimate_hz(wav: Path, hz0: float, start: float = 0.5, length: float = 0.5) -> float:
    """Fundamental of a capture near hz0 (or half / double of it): the frequency that maximises the coherent first harmonic."""
    rate, x = wavfile.read(wav)
    x = np.asarray(x, dtype=np.float64)
    x = x[:, 0] if x.ndim > 1 else x
    n = np.arange(int(start * rate), int((start + length) * rate))
    seg, t = x[n] * np.hanning(len(n)), n / rate
    best = (0.0, hz0)
    for cand in (hz0 * 0.5, hz0, hz0 * 2.0):
        for f in np.linspace(cand * 0.97, cand * 1.03, 241):
            m = abs(np.sum(seg * np.exp(-2j * np.pi * f * t)))
            if m > best[0]:
                best = (m, f)
    f0 = best[1]
    for step in (f0 * 2e-4, f0 * 2e-5, f0 * 2e-6):
        grid = np.linspace(f0 - 10 * step, f0 + 10 * step, 21)
        f0 = grid[int(np.argmax([abs(np.sum(seg * np.exp(-2j * np.pi * f * t))) for f in grid]))]
    return f0


def reset_bin(curve: np.ndarray) -> int:
    d = np.diff(np.concatenate([curve, curve[:1]]))
    return (int(np.argmin(d)) + 1) % BINS


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--case", default="h-brass")
    ap.add_argument("--osc", type=int, default=0)
    ap.add_argument("--warp", default="kDistDiode2")
    ap.add_argument("--warp-key", default="kParamWarpMenu")
    ap.add_argument("--amount-key", default="kParamWarp")
    ap.add_argument("--amps", default="0.01 0.05 0.2 1")
    ap.add_argument("--amounts", default="0 0.25 0.5 1")
    ap.add_argument("--note", type=int, default=24)
    ap.add_argument("--points", type=int, default=9)
    ap.add_argument("--shape", default="ramp")
    ap.add_argument("--csv", type=Path, help="write every folded curve (input, output; amount -1 = kNoWarp) to this CSV file")
    a = ap.parse_args()
    o, hz = a.osc, 440.0 * 2.0 ** ((a.note - 69) / 12.0)
    a.out_dir.mkdir(parents=True, exist_ok=True)
    wt = f"Oscillator{o}/WTOsc{o}"
    amps = [float(v) for v in a.amps.split()]
    amounts = [float(v) for v in a.amounts.split()]
    if 1.0 not in amps:
        amps.append(1.0)
    variants = []
    for amp in amps:
        tab = a.out_dir / f"table_{amp:g}.wav"
        make_table(tab, amp, a.shape)
        base = (f"only:osc{o};nofilter0;nofilter1;nomod;embed:{o}={tab};set:{wt}.kParamTablePos=0;set:{wt}.kParamRandomPhase=0;set:{wt}.kParamInitialPhase=0;"
                f"set:{wt}.kParamWarpMenu2=\"kNoWarp\";set:Oscillator{o}.kParamUnison=1;set:Oscillator{o}.kParamVolume=1")
        variants.append(f"A{tag(amp)}_nowarp={base};set:{wt}.{a.warp_key}=\"kNoWarp\"")
        for am in amounts:
            variants.append(f"A{tag(amp)}_W{tag(am)}={base};set:{wt}.{a.warp_key}=\"{a.warp}\";set:{wt}.{a.amount_key}={am}")
    cmd = [sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir / "v"), "--cache", str(a.out_dir / "cache"), "--notes", f"{a.note}:100:0.1:1.5", "--duration", "2"] + variants
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    run = a.out_dir / "v" / "run"
    scale, origin, theta, hzs = {}, {}, {}, {}
    for eng in ("reference", "native"):
        hzs[eng] = estimate_hz(run / "A1_nowarp" / f"{eng}.wav", hz)
        c = fold(run / "A1_nowarp" / f"{eng}.wav", hzs[eng], 0.5, 0.5, 0.1)
        if a.shape == "sine":
            s1 = np.sum(c * np.exp(-2j * np.pi * (np.arange(BINS) + 0.5) / BINS))
            theta[eng] = -np.pi / 2 - np.angle(s1)
            scale[eng] = 2.0 * abs(s1) / BINS
            origin[eng] = 0
        else:
            origin[eng] = reset_bin(c)
            c = np.roll(c, -origin[eng])
            scale[eng] = (c.max() - c.min()) / 2.0
    rows = []
    pts = np.linspace(0, BINS - 1, a.points).astype(int)
    print(f"# {a.warp} on {a.case} osc {o}; output / full scale of the kNoWarp {a.shape} of amplitude 1 at {a.points} inputs of one cycle (x 1000)")
    for amp in amps:
        for am in [None] + amounts:
            name = f"A{tag(amp)}_nowarp" if am is None else f"A{tag(amp)}_W{tag(am)}"
            for eng, lab in (("reference", "ref"), ("native", "nat")):
                c = np.roll(fold(run / name / f"{eng}.wav", hzs[eng], 0.5, 0.5, 0.1), -origin[eng]) / scale[eng]
                phase = (np.arange(BINS) + 0.5) / BINS
                x = amp * np.sin(2.0 * np.pi * phase - theta[eng]) if a.shape == "sine" else -amp + 2.0 * amp * phase
                rows.extend((lab, amp, -1.0 if am is None else am, x[i], c[i]) for i in range(BINS))
                print(f"A={amp:<5g} W={'off' if am is None else format(am, 'g'):<5s} {lab}  " + " ".join(f"{c[i] * 1000:8.2f}" for i in pts))
    if a.csv:
        with open(a.csv, "w") as f:
            f.write("engine,amp,amount,input,output\n")
            for r in rows:
                f.write(f"{r[0]},{r[1]:g},{r[2]:g},{r[3]:.7f},{r[4]:.7f}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
