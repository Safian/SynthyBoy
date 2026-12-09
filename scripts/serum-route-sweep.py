#!/usr/bin/env python3
# SynthyBoy - route law sweep: a macro route onto one FX unit parameter against the static capture at the routed value.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-route-sweep.py OUTDIR UNIT PARAM BASE RANGE [--amounts 50,-50] [--set kParamX=V ...] [--template-index N] [--static-only]
#   UNIT is the module type (FXFilter, FXEQ, ...), PARAM the destination, BASE the stored value of PARAM, RANGE the span of PARAM that an amount of 100 percent moves (the source range of the
#   knob, in the unit of BASE). A template with an enabled unit of the type is found by `serum-fx-probe.py find-unit`. For every amount the route variant (Macro 8 = 100, one route of `amount`
#   percent onto PARAM, scripts/serum-route-law-probe.sh) and the static variant (PARAM = clamp (BASE + amount / 100 * RANGE), no route) are captured on the isolated unit with a noise source,
#   and the score of ours minus source (spectrum, envelope, level, side-mid) is printed for both with the difference. A route law that equals the static law gives difference 0.
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0.
import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def scores(output):
    """The last line of the probe: `NAME s,e,l,m, ...` -> four floats."""
    line = output.strip().splitlines()[-1]
    nums = line.split()[1].split(",")[:4]
    return [float(n) for n in nums]


def main():
    ap = argparse.ArgumentParser(description="Route law sweep: a macro route onto one FX parameter against the static capture at the routed value (see the header)")
    ap.add_argument("outdir")
    ap.add_argument("unit")
    ap.add_argument("param")
    ap.add_argument("base", type=float)
    ap.add_argument("range", type=float)
    ap.add_argument("--amounts", default="50,-50")
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--template-index", type=int, default=0)
    ap.add_argument("--template", default=None, help="a .SerumPreset path to use instead of the first factory preset with the unit; --rack and --slot name the unit in it")
    ap.add_argument("--rack", default="FXRack0")
    ap.add_argument("--slot", type=int, default=0)
    ap.add_argument("--static-only", action="store_true", help="only the static capture at BASE + amount / 100 * RANGE per amount (a static sweep of the parameter: score of ours minus source)")
    ap.add_argument("--lo", type=float, default=None, help="lower clamp of the static value (default 0)")
    ap.add_argument("--hi", type=float, default=None, help="upper clamp of the static value (default BASE + RANGE)")
    args = ap.parse_args()
    root = Path(os.environ["SERUM_ROOT"])
    if args.template:
        rel, rack, slot = args.template, args.rack, str(args.slot)
        template = Path(args.template)
    else:
        found = subprocess.run([sys.executable, str(ROOT / "scripts/serum-fx-probe.py"), "find-unit", args.unit, "--serum-root", str(root),
                                "--count", str(args.template_index + 1)], capture_output=True, text=True).stdout.strip().splitlines()
        if len(found) <= args.template_index:
            print(f"no template with {args.unit}")
            return 1
        rel, rack, slot = found[args.template_index].split("\t")
        template = root / "Presets" / "Factory" / rel
    uid = int(slot) + (100 if rack == "FXRack1" else 200 if rack == "FXRack2" else 0)
    out = Path(args.outdir)
    lo = 0.0 if args.lo is None else args.lo
    hi = args.base + args.range if args.hi is None else args.hi
    sets = []
    for s in args.set:
        sets += ["--set", s]

    def run(name, macros, amount, value):
        d = out / name
        cmd = ["bash", str(ROOT / "scripts/serum-route-law-probe.sh"), str(template), str(d), "--rack", rack, "--slot", slot, "--dest-type", args.unit,
               "--dest-id", str(uid), "--param", args.param, "--replay-slot", str(int(slot) + 1), "--macros", str(macros), "--amounts", str(amount)] + sets
        cmd += ["--set", f"{args.param}={value}"]
        r = subprocess.run(cmd, capture_output=True, text=True)
        return scores(r.stdout)

    print(f"{args.unit} {args.param} base {args.base} range {args.range} template {rel} {rack} {slot}")
    for a in [float(x) for x in args.amounts.split(",")]:
        static_value = min(hi, max(lo, args.base + a / 100.0 * args.range))
        tag = f"{args.param}-a{int(a)}"
        static = run(tag + "-static", 0, 50, static_value)
        if args.static_only:
            print(f"  static {args.param} {static_value:g}: {', '.join(f'{v:+.2f}' for v in static)}")
            continue
        route = run(tag + "-route", 100, int(a), args.base)
        diff = [r - s for r, s in zip(route, static)]
        print(f"  amount {a:+.0f}: route {', '.join(f'{v:+.2f}' for v in route)} | static at {static_value:g} {', '.join(f'{v:+.2f}' for v in static)} | diff {', '.join(f'{v:+.2f}' for v in diff)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
