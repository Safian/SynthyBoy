#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Reads a mod source of an LFO (its X or Y output) on the reference instrument through the level of a sine oscillator.

Usage: scripts/serum-lfo-level-probe.py OUT_DIR [--case h2-pad] [--osc 2] [--lfo 2] [--slot 24] [--outputs X,Y] [--rates 0.25,0.5124,1.0] [--modes Free,Trig]
                                        [--polarities 0,1] [--amount 50] [--base-volume 0.3] [--length 20] [--note 72] [--note-start 0.1] [--extra-note KEY:VEL:START:LEN] [--type Lorenz] [--lfo-ops OPS] [--calibrate-only] [--no-capture] [--engine reference|native] [--compare-to SEC]|native]
  Builds from the case preset an oscillator alone (no filter, no warp, table position 0, octave 0, flat envelope) whose Volume is modulated by ONE slot SLOT of amount
  --amount percent and polarity P (kParamBipolar 0 / 1). Calibration: the same slot driven by macro 1 at the values 0, 10 .. 100 (a source of known value 0 .. 1) gives the
  level gain (rms over ten periods of the note, relative to the unmodulated note) per source value; the LFO captures (--length seconds, every rate x mode x polarity x
  output, source ids 5 + LFO (X) and 38 + LFO (Y)) are read back through that table: one series `time source_value` per capture (OUT_DIR/series/NAME.txt, source value in
  macro units 0 .. 1 of the same polarity) and one summary line: mean, min, max, number of clipped windows. Rerunning reuses the captures (cache in OUT_DIR/cache).
  --calibrate-only stops after the table, --no-capture only reads OUT_DIR/run*/ again. Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built tools (scripts/serum-variants.py). Exit 0 / 1.
"""
import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent
SR = 48000


def base_ops(a) -> str:
    o = a.osc
    return (f"only:osc{o};nofilter0;nofilter1;keep:{a.slot};"
            f"set:Oscillator{o}/WTOsc{o}.kParamWarpMenu=\"kNoWarp\";set:Oscillator{o}/WTOsc{o}.kParamTablePos=0;"
            f"set:Oscillator{o}.kParamOctave=0;set:Oscillator{o}.kParamVolume={a.base_volume};"
            "set:Env0.kParamAttack=0;set:Env0.kParamHold=0;set:Env0.kParamDecay=0;set:Env0.kParamSustain=1.0;set:Env0.kParamRelease=0.01;"
            f"key:ModSlot{a.slot}.destModuleID={o};key:ModSlot{a.slot}.destModuleParamID=1;key:ModSlot{a.slot}.destModuleParamName=\"kParamVolume\";"
            f"set:ModSlot{a.slot}.kParamAmount={a.amount}")


def run_variants(a, out: Path, names_ops: list, notes: str, duration: float, tag: str) -> None:
    cmd = [sys.executable, str(HERE / "serum-variants.py"), a.case, str(out / tag), "--cache", str(out / "cache"), "--notes", notes, "--duration", str(duration)]
    cmd += [f"{n}={o}" for n, o in names_ops]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)


def windowed_rms(path: Path, win: int, hop: int, t0: float, t1: float):
    sr, d = wavfile.read(path)
    d = d.astype(np.float64)
    if d.dtype.kind == "i" or np.abs(d).max() > 4:
        d /= 32768.0
    x = d.mean(axis=1) if d.ndim > 1 else d
    starts = np.arange(int(t0 * sr), min(int(t1 * sr), len(x)) - win, hop)
    return (starts + win / 2) / sr, np.array([np.sqrt(np.mean(x[s:s + win] ** 2)) for s in starts])


def compare(ref_file: Path, m, t, upto: float) -> str:
    ref = np.loadtxt(ref_file)
    n = min(len(ref), len(m))
    keep = t[:n] <= t[0] + upto
    d = ref[:n, 1][keep] - m[:n][keep]
    return f"  vs reference over {upto:g} s: rms {np.sqrt(np.mean(d * d)):.4f} max {np.abs(d).max():.4f}"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--case", default="h2-pad")
    ap.add_argument("--osc", type=int, default=2)
    ap.add_argument("--lfo", type=int, default=2)
    ap.add_argument("--slot", type=int, default=24)
    ap.add_argument("--outputs", default="X,Y")
    ap.add_argument("--rates", default="0.25,0.5124,1.0")
    ap.add_argument("--modes", default="Free,Trig")
    ap.add_argument("--polarities", default="0,1")
    ap.add_argument("--amount", type=float, default=50.0)
    ap.add_argument("--base-volume", type=float, default=0.3)
    ap.add_argument("--length", type=float, default=20.0)
    ap.add_argument("--note", type=int, default=72)
    ap.add_argument("--note-start", type=float, default=0.1)
    ap.add_argument("--extra-note", default="", help="a second note `key:vel:start:length` played after the first (the series then covers both)")
    ap.add_argument("--type", default="Lorenz")
    ap.add_argument("--lfo-ops", default="", help="more serum-variants.py ops appended to every LFO capture, e.g. `set:LFO1.kParamSmooth=0.5`")
    ap.add_argument("--calibrate-only", action="store_true")
    ap.add_argument("--no-capture", action="store_true")
    ap.add_argument("--engine", default="reference", choices=("reference", "native"))
    ap.add_argument("--compare-to", type=float, default=0.0, help="with --engine native: also print the rms and max difference to the reference series over this many seconds from the note on")
    a = ap.parse_args()
    a.analyse_to = (a.note_start + a.length) if not a.extra_note else float(a.extra_note.split(":")[2]) + float(a.extra_note.split(":")[3])
    out = a.out_dir
    out.mkdir(parents=True, exist_ok=True)
    pols = [int(p) for p in a.polarities.split(",")]
    values = list(range(0, 101, 10))
    base = base_ops(a)
    period_win = int(round(10 * SR / (440.0 * 2 ** ((a.note - 69) / 12.0))))
    pol_ops = lambda p: f"set:ModSlot{a.slot}.kParamBipolar={float(p)}"  # noqa: E731

    cal = [("plain", f"{base};set:ModSlot{a.slot}.kParamAmount=0")]
    for p in pols:
        for v in values:
            cal.append((f"m{p}_{v}", f"{base};{pol_ops(p)};key:ModSlot{a.slot}.source=[25,0];set:Macro0.kParamValue={v}"))
    if not a.no_capture:
        run_variants(a, out, cal, f"{a.note}:100:0.1:2.5", 3.0, "run_cal")

    def static_gain(name: str) -> float:
        _, r = windowed_rms(out / "run_cal/run" / name / f"{a.engine}.wav", period_win, period_win, 0.6, 2.4)
        return float(np.mean(r))

    plain = static_gain("plain")
    table = {p: np.array([static_gain(f"m{p}_{v}") / plain for v in values]) for p in pols}
    for p in pols:
        print(f"calibration polarity {p}: gain at macro 0 .. 100 step 10: " + " ".join(f"{g:.3f}" for g in table[p]))
    if a.calibrate_only:
        return 0

    lfo_key = f"LFO{a.lfo - 1}"
    caps = []
    for out_name in a.outputs.split(","):
        sid = (5 if out_name == "X" else 38) + a.lfo
        for mode in a.modes.split(","):
            for rate in a.rates.split(","):
                for p in pols:
                    name = f"{out_name}_{mode}_r{rate.replace('.', 'p')}_p{p}"
                    ops = (f"{base};{pol_ops(p)};key:ModSlot{a.slot}.source=[{sid},0];set:{lfo_key}.kParamRate={rate};set:{lfo_key}.kParamMode=\"{mode}\";"
                           f"set:{lfo_key}.kParamBeatSync=0;set:{lfo_key}.kParamType=\"{a.type}\"" + (";" + a.lfo_ops if a.lfo_ops else ""))
                    caps.append((name, ops, p))
    if not a.no_capture:
        run_variants(a, out, [("plain", f"{base};set:ModSlot{a.slot}.kParamAmount=0")] + [(n, o) for n, o, _ in caps], f"{a.note}:100:{a.note_start}:{a.length}" + (f",{a.extra_note}" if a.extra_note else ""), a.analyse_to + 0.9, "run_lfo")
    (out / ("series" if a.engine == "reference" else "series_native")).mkdir(exist_ok=True)
    _, rp = windowed_rms(out / "run_lfo/run/plain" / f"{a.engine}.wav", period_win, period_win, a.note_start + 0.2, a.note_start + min(a.length - 0.1, 2.0))
    plain_l = float(np.mean(rp))
    for name, _, p in caps:
        t, r = windowed_rms(out / "run_lfo/run" / name / f"{a.engine}.wav", period_win, 960, a.note_start, a.analyse_to)
        g = r / plain_l
        gs, ms = table[p], np.array(values) / 100.0
        order = np.argsort(gs)
        m = np.interp(g, gs[order], ms[order])
        clipped = int(np.sum((g < gs.min()) | (g > gs.max())))
        np.savetxt(out / ("series" if a.engine == "reference" else "series_native") / f"{name}.txt", np.column_stack([t, m]), fmt="%.5f")
        print(f"{name}: mean {m.mean():.4f} min {m.min():.4f} max {m.max():.4f} clipped {clipped}/{len(m)}" + (compare(out / "series" / f"{name}.txt", m, t, a.compare_to) if a.engine == "native" and a.compare_to > 0 else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
