#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Parity score (spectrum, envelope, level) of a native render with forced start draws against a saved reference render.

Usage: scripts/serum-draw-score.py WORK_DIR --reference WAV --preroll S [--force SERIAL=VALUE[,..]] [--sweep SERIAL --values V[,V..]] [--native EXE]
  WORK_DIR holds the native.tsv and the imported preset of a scan (scripts/serum-draw-scan.py, serum-takes-scan.py). The phrase is rendered with the draws of --force
  (--force-start-draw of the render tool) and scored like scripts/serum-parity.py does, from PREROLL seconds on (the lead-in of a take). With --sweep every
  value of --values is tried for that serial on top of --force and one line per value is printed. Line: `force ...: spectrum S envelope E level L dB`. Exit 0; 1 on a failed render.
"""
import argparse
import importlib.util
import subprocess
import sys
from pathlib import Path

import soundfile as sf

REPO = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("serum_parity", Path(__file__).resolve().parent / "serum-parity.py")
parity = importlib.util.module_from_spec(spec)
spec.loader.exec_module(parity)


def score(a, force):
    cmd = [str(a.native), "--manifest", str(a.work_dir / "native.tsv"), "--user-dir", str(a.work_dir), "--tier", a.tier, "--sr", "48000"]
    if force:
        cmd += ["--force-start-draw", force]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-300:], r.stderr[-300:], file=sys.stderr)
        sys.exit(1)
    nat, sr = sf.read(a.work_dir / "native.wav")
    ref, _ = sf.read(a.reference)
    n, p = min(len(nat), len(ref)), int(a.preroll * sr)
    m = parity.metrics(ref[p:n], nat[p:n], sr)
    return m["spectrum_db"], m["envelope_db"], m["level_delta_db"]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("work_dir", type=Path)
    ap.add_argument("--reference", type=Path, required=True)
    ap.add_argument("--preroll", type=float, required=True)
    ap.add_argument("--force", default="")
    ap.add_argument("--sweep", type=int, default=None)
    ap.add_argument("--values", default="")
    ap.add_argument("--tier", default="high")
    ap.add_argument("--native", type=Path, default=REPO / "build-dev/tools/preset-render/synthyboy_ref_render")
    a = ap.parse_args()
    if a.sweep is None:
        s, e, lv = score(a, a.force)
        print(f"force {a.force or '-'}: spectrum {s:.2f} envelope {e:.2f} level {lv:+.2f} dB")
        return 0
    for v in a.values.split(","):
        force = ",".join(x for x in (a.force, f"{a.sweep}={v}") if x)
        s, e, lv = score(a, force)
        print(f"force {force}: spectrum {s:.2f} envelope {e:.2f} level {lv:+.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
