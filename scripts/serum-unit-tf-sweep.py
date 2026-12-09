#!/usr/bin/env python3
# SynthyBoy - transfer table (each side against its own dry render) of an isolated source FX unit against ours over the values of one or two parameters (noise probe).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-unit-tf-sweep.py TEMPLATE.SerumPreset OUTDIR RACK SLOT PARAM V1,V2,... [--set kParamX=V ...] [--also kParamY=W1,W2,...] [--points N] [--fmin HZ] [--fmax HZ] [--only src|ours] [--fresh] [--fit lowpass|highpass]

The unit at SLOT of RACK in the template is isolated behind a noise oscillator (scripts/serum-fx-unit-probe.sh --clean --noise --sustain, Wet 100 unless --set says otherwise). A dry capture
(unit disabled) and, for every value of PARAM (and every value of the --also parameter, one capture per pair), the source capture and our render are made; scripts/serum-tf-table.py gives
the gain of each against the dry capture. Output per variant: `NAME src g1 g2 ...` and `NAME ours g1 g2 ...` (dB at --points log-spaced frequencies, header line lists them), then the
rms difference ours - source. Captures are reused by name (--fresh deletes them). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1."""
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent


def gains(dry, wet, points, fmin, fmax):
    out = subprocess.run([sys.executable, str(ROOT / "scripts/serum-tf-table.py"), str(dry), str(wet), "--start", "1", "--end", "5", "--points", str(points),
                          "--fmin", str(fmin), "--fmax", str(fmax)], capture_output=True, text=True).stdout.strip().splitlines()
    f = [float(l.split()[0]) for l in out]
    g = [float(l.split()[2]) for l in out]
    return f, g


def main():
    ap = argparse.ArgumentParser(description="transfer table of an isolated unit, source against ours, over parameter values")
    ap.add_argument("template")
    ap.add_argument("outdir")
    ap.add_argument("rack")
    ap.add_argument("slot")
    ap.add_argument("param")
    ap.add_argument("values")
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--also", default=None, help="kParamY=W1,W2,..: a second parameter, one variant per pair")
    ap.add_argument("--points", type=int, default=16)
    ap.add_argument("--fmin", type=float, default=40.0)
    ap.add_argument("--fmax", type=float, default=16000.0)
    ap.add_argument("--only", choices=["src", "ours"], default=None)
    ap.add_argument("--fresh", action="store_true")
    ap.add_argument("--free", default=None, help="FMIN:FMAX Hz: also fit a free second order section to the complex transfer function (scripts/serum-fit-biquad-free.py) and print b, a, poles and zeros")
    ap.add_argument("--no-table", action="store_true", help="print only the fit lines")
    ap.add_argument("--fit", choices=["lowpass", "highpass"], default=None, help="also print the RBJ biquad fit (corner, Q, passband gain) of the source and of ours over --fmin .. --fmax (scripts/serum-fit-biquad.py)")
    ap.add_argument("--notes", default="60:100:0.5:5")
    ap.add_argument("--duration", default="6.2")
    args = ap.parse_args()
    out = Path(args.outdir)
    out.mkdir(parents=True, exist_ok=True)
    probe = ROOT / "scripts/serum-fx-unit-probe.sh"
    sets = []
    for s in args.set:
        sets += ["--set", s]

    def run(name, extra):
        cmd = ["bash", str(probe), args.template, str(out), name, args.rack, args.slot, args.notes, args.duration, "--clean", "--noise", "--sustain", "--set", "kParamWet=100"] + sets + extra
        if args.fresh:
            cmd.append("--fresh")
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(f"{name}: probe failed: {r.stderr.strip()[-300:]}")
            sys.exit(1)
        shutil.rmtree(out / "imp" / name, ignore_errors=True)   # the import's content copy is large and not needed after the render

    run("dry", ["--set", "kParamEnable=0"])
    also_name, also_vals = (None, [None])
    if args.also:
        also_name, v = args.also.split("=")
        also_vals = v.split(",")
    header = False
    for v in args.values.split(","):
        for w in also_vals:
            name = f"{args.param}={v}" + (f",{also_name}={w}" if w is not None else "")
            run(name, ["--set", f"{args.param}={v}"] + (["--set", f"{also_name}={w}"] if w is not None else []))
            res = {}
            for tag, path in (("src", out / "ref" / f"{name}.wav"), ("ours", out / "rep-high" / f"{name}.wav")):
                f, g = gains(out / ("ref" if tag == "src" else "rep-high") / "dry.wav", path, args.points, args.fmin, args.fmax)
                res[tag] = np.array(g)
                fgrid = f
                if not header and not args.no_table:
                    print("freq    " + " ".join(f"{x:7.0f}" for x in f))
                    header = True
                if args.only in (None, tag) and not args.no_table:
                    print(f"{name} {tag} " + " ".join(f"{x:7.1f}" for x in g))
            if args.fit:
                for tag in ("src", "ours"):
                    if args.only in (None, tag):
                        pts = " ".join(f"{fq:.2f}:{gg:.3f}" for fq, gg in zip(fgrid, res[tag]))
                        fit = subprocess.run([sys.executable, str(ROOT / "scripts/serum-fit-biquad.py"), "--kind", args.fit, "--points", pts, "--free-gain"], capture_output=True, text=True).stdout.strip()
                        print(f"{name} {tag} fit {fit}")
            if args.free:
                lo, hi = args.free.split(":")
                for tag, path in (("src", out / "ref" / f"{name}.wav"), ("ours", out / "rep-high" / f"{name}.wav")):
                    if args.only in (None, tag):
                        csv = out / f"{name}-{tag}.csv"
                        subprocess.run([sys.executable, str(ROOT / "scripts/serum-tf-table.py"), str(out / ("ref" if tag == "src" else "rep-high") / "dry.wav"), str(path), "--start", "1", "--end", "5",
                                        "--points", "3", "--csv", str(csv)], capture_output=True)
                        rows = [l.replace(",", " ") for l in csv.read_text().splitlines()[1:]][7::8]
                        tab = out / f"{name}-{tag}.tab"
                        tab.write_text("\n".join(rows) + "\n")
                        fit = subprocess.run([sys.executable, str(ROOT / "scripts/serum-fit-biquad-free.py"), str(tab), "--fmin", lo, "--fmax", hi, "--starts", "30"],
                                             capture_output=True, text=True).stdout.strip().splitlines()
                        csv.unlink()
                        tab.unlink()
                        print(f"{name} {tag} free " + " | ".join(l.strip() for l in fit[:1]))
                        m = re.search(r"b \[(.*?)\] a \[(.*?)\]", fit[0]) if fit else None
                        if m:
                            b = [float(x) for x in m.group(1).split(",")]
                            a = [float(x) for x in m.group(2).split(",")]
                            pole = np.roots([1.0, a[0], a[1]])[0]
                            sigma, wd = -np.log(abs(pole)), abs(np.angle(pole))
                            w0 = float(np.hypot(sigma, wd))
                            dc = sum(b) / (1.0 + sum(a))
                            ny = (b[0] - b[1] + b[2]) / (1.0 - a[0] + a[1])
                            print(f"{name} {tag} matched f0 {w0 * 24000.0 / np.pi:.2f} Hz Q {w0 / (2.0 * sigma):.4f} dc {20 * np.log10(abs(dc) + 1e-12):.3f} dB nyq {20 * np.log10(abs(ny) + 1e-12):.3f} dB b/b0 "
                                  f"{b[1] / b[0]:.4f} {b[2] / b[0]:.4f}")
            if args.only is None:
                print(f"{name} rms ours-src {float(np.sqrt(np.mean((res['ours'] - res['src']) ** 2))):.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
