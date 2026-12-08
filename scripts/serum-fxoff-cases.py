#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Score manifest cases with every FX unit disabled in both engines (voice path alone).

Usage: scripts/serum-fxoff-cases.py OUT_DIR --ids a,b,... [--tier high|low] [--ref-dir DIR ...] [--manifest FILE]
                                      [--importer EXE] [--native EXE] [--reference-runner EXE] [--serum-root DIR]
  Every case of the manifest named by --ids gets a copy of its source preset with all FX units disabled (serum_preset_tool.py),
  and is run through scripts/serum-parity.py into OUT_DIR/run. A saved FX-off reference WAV is looked up as DIR/<id>/reference.wav
  in each --ref-dir (first hit wins); a case without one is captured by the reference runner, and its capture is saved into the
  first --ref-dir so that the next call reuses it. One line per case: level / spectrum / envelope / side-mid (native minus reference).
  Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER (or the arguments) and built importer / render tools in build-dev. Exit 0 / 1.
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


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--ids", required=True, help="comma separated case ids")
    ap.add_argument("--tier", default="high", choices=["high", "low"])
    ap.add_argument("--ref-dir", type=Path, action="append", default=[])
    ap.add_argument("--manifest", type=Path, default=REPO / "tools/preset-render/serum-factory-holdout.json")
    ap.add_argument("--importer", type=Path, default=REPO / "build-dev/tools/serum-import/synthyboy_serum_import")
    ap.add_argument("--native", type=Path, default=REPO / "build-dev/tools/preset-render/synthyboy_ref_render")
    ap.add_argument("--reference-runner", default=os.environ.get("SERUM_REFERENCE_RUNNER"))
    ap.add_argument("--serum-root", default=os.environ.get("SERUM_ROOT"))
    a = ap.parse_args()
    if not a.serum_root or not a.ref_dir and not a.reference_runner:
        print("set SERUM_ROOT (and SERUM_REFERENCE_RUNNER or --ref-dir)", file=sys.stderr)
        return 1
    factory = Path(a.serum_root) / "Presets/Factory"
    out = a.out_dir
    if out.exists():
        shutil.rmtree(out)
    pdir = out / "presets"
    pdir.mkdir(parents=True)
    by_id = {c["id"]: c for c in json.loads(a.manifest.read_text())["cases"]}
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
        saved = next((d / cid / "reference.wav" for d in a.ref_dir if (d / cid / "reference.wav").exists()), None)
        if saved:
            c["reference"] = str(saved.resolve())
        else:
            fresh.append(cid)
        cases.append(c)
    mpath = out / "manifest.json"
    mpath.write_text(json.dumps({"default_thresholds": {}, "cases": cases}, indent=2) + "\n")
    rdir = out / "run"
    cmd = ["python3", str(REPO / "scripts/serum-parity.py"), str(mpath), "--tier", a.tier, "--out", str(rdir),
           "--importer", str(a.importer), "--native", str(a.native), "--preset-root", str(out), "--serum-root", a.serum_root]
    if a.reference_runner:
        cmd += ["--reference-runner", a.reference_runner]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    for cid in fresh:
        if a.ref_dir:
            (a.ref_dir[0] / cid).mkdir(parents=True, exist_ok=True)
            shutil.copy2(rdir / cid / "reference.wav", a.ref_dir[0] / cid / "reference.wav")
    for row in json.loads((rdir / "results.json").read_text()):
        s = row["scores"]
        sm = s.get("stereo", {}).get("side_mid_delta_db", 0.0)
        print(f"  {row['id']:<10s} lvl={s['level_delta_db']:+6.2f}  spec={s['spectrum_db']:6.2f}  env={s['envelope_db']:5.2f}  sm={sm:+6.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
