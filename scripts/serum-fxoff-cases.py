#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Score manifest cases with every FX unit disabled in both engines (voice path alone), on one take or on all takes.

Usage: scripts/serum-fxoff-cases.py OUT_DIR --ids a,b,... [--tier high|low|both] [--takes] [--ref-dir DIR ...] [--manifest FILE]
                                      [--importer EXE] [--native EXE] [--reference-runner EXE] [--serum-root DIR]
  Every case of the manifest named by --ids gets a copy of its source preset with all FX units disabled (serum_preset_tool.py)
  and is run through scripts/serum-parity.py into OUT_DIR/run.
  Default: one take without lead-in (take 1 of the experiment). --takes: the experiment of the manifest (its `repeats` takes, each with
  its own lead-in note script, as in the cohort run); one line per case and tier shows the worst of the takes, and one line per take.
  A saved FX-off reference WAV is looked up as DIR/<id>/reference.wav (one take) or DIR/<id>/take-N.wav (--takes) in each --ref-dir
  (first hit wins); a missing one is captured by the reference runner and saved into the first --ref-dir for the next call.
  Line: level / spectrum / envelope / side-mid (native minus reference).
  Needs SERUM_ROOT (and SERUM_REFERENCE_RUNNER unless every reference is saved) and built importer / render tools in build-dev. Exit 0 / 1.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import apply_modifications, load_preset, save_preset  # noqa: E402


def find_saved(ref_dirs, cid, name):
    return next((d / cid / name for d in ref_dirs if (d / cid / name).exists()), None)


def line(s):
    sm = s.get("stereo", {}).get("side_mid_delta_db", 0.0)
    return f"lvl={s['level_delta_db']:+6.2f}  spec={s['spectrum_db']:6.2f}  env={s['envelope_db']:5.2f}  sm={sm:+6.2f}"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--ids", required=True, help="comma separated case ids")
    ap.add_argument("--tier", default="high", choices=["high", "low", "both"])
    ap.add_argument("--takes", action="store_true")
    ap.add_argument("--ref-dir", type=Path, action="append", default=[])
    ap.add_argument("--manifest", type=Path, default=REPO / "tools/preset-render/serum-factory-holdout.json")
    ap.add_argument("--importer", type=Path, default=REPO / "build-dev/tools/serum-import/synthyboy_serum_import")
    ap.add_argument("--native", type=Path, default=REPO / "build-dev/tools/preset-render/synthyboy_ref_render")
    ap.add_argument("--reference-runner", default=os.environ.get("SERUM_REFERENCE_RUNNER"))
    ap.add_argument("--serum-root", default=os.environ.get("SERUM_ROOT"))
    a = ap.parse_args()
    if not a.serum_root:
        print("set SERUM_ROOT", file=sys.stderr)
        return 1
    if a.tier == "both" and not a.takes:
        print("--tier both needs --takes", file=sys.stderr)
        return 1
    factory = Path(a.serum_root) / "Presets/Factory"
    out = a.out_dir
    if out.exists():
        shutil.rmtree(out)
    pdir = out / "presets"
    pdir.mkdir(parents=True)
    mdata = json.loads(a.manifest.read_text())
    repeats = mdata["repeats"] if a.takes else 1
    by_id = {c["id"]: c for c in mdata["cases"]}
    cases, fresh = [], []
    for cid in a.ids.split(","):
        if cid not in by_id:
            print(f"unknown case {cid}", file=sys.stderr)
            return 1
        c = dict(by_id[cid])
        c.pop("preset_sha256", None)
        x, fx, raw = load_preset(factory / c["preset"])
        dst = pdir / f"{cid}.SerumPreset"
        save_preset(dst, x, fx, apply_modifications(raw, disable_fx=True))
        c["preset"] = str(dst.relative_to(out))
        names = [f"take-{n}.wav" for n in range(1, repeats + 1)] if a.takes else ["reference.wav"]
        saved = [find_saved(a.ref_dir, cid, n) for n in names]
        if all(saved):
            c["references" if a.takes else "reference"] = [str(p.resolve()) for p in saved] if a.takes else str(saved[0].resolve())
        else:
            fresh.append(cid)
        if not a.takes:
            c.pop("cohort", None)
        else:
            c["cohort"] = "calibration" if len(cases) % 2 == 0 else "holdout"   # the experiment runner needs both labels; they change no score
        cases.append(c)
    manifest = {"default_thresholds": {}, "cases": cases}
    if a.takes:
        manifest.update(repeats=repeats, lead_ins=mdata["lead_ins"])
    mpath = out / "manifest.json"
    mpath.write_text(json.dumps(manifest, indent=2) + "\n")
    rdir = out / "run"
    cmd = ["python3", str(REPO / "scripts/serum-parity.py"), str(mpath), "--tier", a.tier, "--out", str(rdir),
           "--importer", str(a.importer), "--native", str(a.native), "--preset-root", str(out), "--serum-root", a.serum_root]
    if a.reference_runner:
        cmd += ["--reference-runner", a.reference_runner]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    tiers = ["high", "low"] if a.tier == "both" else [a.tier]
    for cid in fresh:
        if not a.ref_dir:
            continue
        (a.ref_dir[0] / cid).mkdir(parents=True, exist_ok=True)
        for n in range(1, repeats + 1):
            src = rdir / tiers[0] / f"take-{n}" / cid / "reference.wav" if a.takes else rdir / cid / "reference.wav"
            shutil.copy2(src, a.ref_dir[0] / cid / (f"take-{n}.wav" if a.takes else "reference.wav"))
    rows = json.loads((rdir / "results.json").read_text())
    for tier in tiers:
        for cid in a.ids.split(","):
            mine = [r for r in rows if r["id"] == cid and (not a.takes or r["tier"] == tier)]
            if a.takes:
                worst = {k: max((r["scores"][k] for r in mine), key=abs) for k in ("level_delta_db", "spectrum_db", "envelope_db")}
                worst["stereo"] = {"side_mid_delta_db": max((r["scores"].get("stereo", {}).get("side_mid_delta_db", 0.0) for r in mine), key=abs)}
                print(f"  {cid:<10s} {tier:<4s} worst {line(worst)}")
            for r in mine:
                print(f"  {cid:<10s} {tier:<4s} {'take ' + str(r['take']) if a.takes else '':<7s}      {line(r['scores'])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
