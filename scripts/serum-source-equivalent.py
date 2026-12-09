#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The macro value that makes our engine sound like a mod source value of the reference (velocity or key), for one slot.

Usage: scripts/serum-source-equivalent.py CASE OUT_DIR --ops OPS --slot N --values 1,32,64,... [--what velocity|key] [--macros 0:5:100] [--note 48] [--velocity 100]
                                           [--duration 4] [--cache DIR] [--against reference|native]
  OPS is the isolated-variant op string of scripts/serum-variants.py (only the source, filters, `keep:N` ... but NOT the source key). For every value V the reference plays two notes
  (48 and 60 start 0.1 / 2 s, 1.5 s long) with velocity V (--what velocity) or at key V (--what key, velocity --velocity) through the slot with its own source; our engine renders the
  same slot with macro 1 as the source at every macro value of --macros (start:step:stop, percent) and every render is scored against that reference capture. One line per value:
  the best macro value by spectrum and by level, with the scores. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def variants(case, out, cache, notes, duration, names_ops, reference=None):
    cmd = [sys.executable, str(HERE / "serum-variants.py"), case, str(out), "--cache", str(cache), "--notes", notes, "--duration", str(duration)]
    if reference:
        cmd += ["--reference", str(reference)]
    cmd += [f"{n}={o}" for n, o in names_ops]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout + r.stderr, file=sys.stderr)
        sys.exit(1)
    return json.loads((out / "run" / "results.json").read_text())


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case")
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--ops", required=True)
    ap.add_argument("--slot", type=int, required=True)
    ap.add_argument("--values", required=True)
    ap.add_argument("--what", default="velocity", choices=("velocity", "key"))
    ap.add_argument("--macros", default="0:5:100")
    ap.add_argument("--note", type=int, default=48)
    ap.add_argument("--velocity", type=int, default=100)
    ap.add_argument("--duration", type=float, default=4.0)
    ap.add_argument("--cache", type=Path)
    ap.add_argument("--against", default="reference", choices=("reference", "native"), help="match the macro renders to the reference capture (default) or to our own render of the same notes")
    a = ap.parse_args()
    cache = a.cache or a.out_dir / "cache"
    lo, step, hi = (int(x) for x in a.macros.split(":"))
    macros = list(range(lo, hi + 1, step))
    for v in (int(x) for x in a.values.split(",")):
        if a.what == "velocity":
            notes = f"48:{v}:0.1:1.5,60:{v}:2:1.5"
        else:
            notes = f"{v}:{a.velocity}:0.1:1.5,{v}:{a.velocity}:2:1.5"
        d = a.out_dir / f"v{v}"
        variants(a.case, d / "ref", cache, notes, a.duration, [("src", a.ops)])
        ref = d / "ref" / "run" / "src" / ("native.wav" if a.against == "native" else "reference.wav")
        # native macro renders at the same notes
        rows = variants(a.case, d / "mac", cache, notes, a.duration,
                        [(f"m{m}", f"{a.ops};key:ModSlot{a.slot}.source=[25,0];set:Macro0.kParamValue={m}") for m in macros], reference=ref)
        sc = {row["id"]: row["scores"] for row in rows}
        best_s = min(sc, key=lambda k: sc[k]["spectrum_db"])
        best_l = min(sc, key=lambda k: abs(sc[k]["level_delta_db"]))
        print(f"{a.what} {v:3d}: best macro by spectrum {best_s[1:]:>3s} (spec {sc[best_s]['spectrum_db']:.2f}, lvl {sc[best_s]['level_delta_db']:+.2f}), by level {best_l[1:]:>3s} (lvl {sc[best_l]['level_delta_db']:+.2f})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
