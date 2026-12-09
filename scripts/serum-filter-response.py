#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Measure the gain table of one voice filter setting grid, reference against native (held notes of one oscillator, wet against dry).

Usage: scripts/serum-filter-response.py BASE.SerumPreset OUT_DIR --module VoiceFilter0 --case NAME=PARAM=JSON[,PARAM=JSON...] [--case ...]
       scripts/serum-filter-response.py --rerun-native PREV_DIR OUT_DIR
                                        [--tier high|low] [--notes LIST] [--harmonics N] [--octave N]
  BASE is the dry preset (one oscillator, the filter module present but disabled). Every --case writes BASE with the listed plainParams of --module changed
  (kParamEnable is set to 1 unless given); the dry case `dry` is the BASE itself. The cases run through scripts/serum-run-manifest.sh (needs SERUM_ROOT and
  SERUM_REFERENCE_RUNNER and the built tools of build-dev), then scripts/serum-harmonic-gain.py writes OUT_DIR/g_NAME_reference.txt and g_NAME_native.txt
  (`f Hz  gain dB  phase deg`, input for scripts/serum-fit-shelf.py). OUT_DIR must be new or empty. Prints one line per case. Exit 0 / 1.
  --rerun-native PREV_DIR re-renders only the native side of an earlier run (the saved reference WAVs of PREV_DIR are used, the reference runner is not started) into the new
  OUT_DIR and rewrites the native tables; the reference tables are copied.
  A parameter value null removes it from the case (absent: the source default applies).
  Example: --case f84r71=kParamFreq=0.84,kParamReso=71,kParamVar=3.23,kParamType='"HEQ12"'
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import ensure_plain, load_preset, save_preset  # noqa: E402

DEFAULT_NOTES = "48:64:0.1:0.5,60:96:0.7:0.65,64:84:0.7:0.65,67:112:1.2:0.45,72:76:1.9:0.3"


def table(a, run, n, which):
    out = subprocess.run([sys.executable, str(REPO / "scripts/serum-harmonic-gain.py"), str(run / "dry" / f"{which}.wav"), str(run / n / f"{which}.wav"), a.notes,
                          "--octave", str(a.octave), "--harmonics", str(a.harmonics)], capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stderr, file=sys.stderr)
        return False
    (a.out_dir / f"g_{n}_{which}.txt").write_text(out.stdout)
    return True


def rerun(a):
    prev = a.rerun_native
    manifest = json.loads((prev / "manifest.json").read_text())
    r = subprocess.run([sys.executable, str(REPO / "scripts/serum-rerun-native.py"), str(prev / "manifest.json"), str(prev / f"run-{a.tier}"), str(a.out_dir), "--tier", a.tier],
                       cwd=REPO, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr, file=sys.stderr)
        return 1
    a.notes = manifest["cases"][0]["notes"]
    run = a.out_dir / "run"
    for c in manifest["cases"]:
        n = c["id"]
        if n == "dry":
            continue
        if not table(a, run, n, "native"):
            return 1
        (a.out_dir / f"g_{n}_reference.txt").write_text((prev / f"g_{n}_reference.txt").read_text())
        print(f"{n}: g_{n}_reference.txt g_{n}_native.txt")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", type=Path, nargs="+")
    ap.add_argument("--module")
    ap.add_argument("--case", action="append", default=[])
    ap.add_argument("--rerun-native", type=Path)
    ap.add_argument("--tier", default="high")
    ap.add_argument("--notes", default=DEFAULT_NOTES)
    ap.add_argument("--harmonics", type=int, default=170)
    ap.add_argument("--octave", type=int, default=0)
    a = ap.parse_args()
    a.out_dir = a.paths[-1]
    a.base = a.paths[0]
    if a.rerun_native:
        return rerun(a)
    if len(a.paths) != 2 or not a.module or not a.case:
        print("BASE OUT_DIR --module and --case are required", file=sys.stderr)
        return 1
    if a.out_dir.exists() and any(a.out_dir.iterdir()):
        print(f"{a.out_dir} is not empty", file=sys.stderr)
        return 1
    pres = a.out_dir / "presets"
    pres.mkdir(parents=True, exist_ok=True)
    cases = [{"id": "dry", "preset": "presets/dry.SerumPreset", "notes": a.notes, "duration": 4, "phase": "stochastic", "cohort": "calibration"}]
    pr, fmt, d = load_preset(a.base)
    save_preset(pres / "dry.SerumPreset", pr, fmt, d)
    names = []
    for spec in a.case:
        name, _, rest = spec.partition("=")
        pr, fmt, d = load_preset(a.base)
        pp = ensure_plain(d[a.module])
        pp["kParamEnable"] = 1.0
        for kv in rest.split(","):
            k, _, v = kv.partition("=")
            val = json.loads(v.replace("'", ""))
            if val is None:
                pp.pop(k, None)   # null removes the parameter: the file leaves it at the source default
            else:
                pp[k] = val
        save_preset(pres / f"{name}.SerumPreset", pr, fmt, d)
        cases.append({"id": name, "preset": f"presets/{name}.SerumPreset", "notes": a.notes, "duration": 4, "phase": "stochastic", "cohort": "calibration"})
        names.append(name)
    (a.out_dir / "manifest.json").write_text(json.dumps({"default_thresholds": {}, "cases": cases}, indent=2))
    r = subprocess.run(["bash", str(REPO / "scripts/serum-run-manifest.sh"), str(a.out_dir / "manifest.json"), str(a.out_dir), "--tier", a.tier], cwd=REPO)
    run = a.out_dir / f"run-{a.tier}"
    if r.returncode != 0 or not (run / "dry" / "native.wav").exists():
        print(f"run failed, see {run}.log", file=sys.stderr)
        return 1
    for n in names:
        for which in ("reference", "native"):
            out = subprocess.run([sys.executable, str(REPO / "scripts/serum-harmonic-gain.py"), str(run / "dry" / f"{which}.wav"), str(run / n / f"{which}.wav"), a.notes,
                                  "--octave", str(a.octave), "--harmonics", str(a.harmonics)], capture_output=True, text=True)
            if out.returncode != 0:
                print(out.stderr, file=sys.stderr)
                return 1
            (a.out_dir / f"g_{n}_{which}.txt").write_text(out.stdout)
        print(f"{n}: g_{n}_reference.txt g_{n}_native.txt")
    return 0


if __name__ == "__main__":
    sys.exit(main())
