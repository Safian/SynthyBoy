#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Finds the start draw of one note that makes the native render match the reference render (single-voice rank-0 draw scan).

Usage: scripts/serum-draw-scan.py WORK_DIR --preset SERUMPRESET --reference WAV --notes SPEC --duration S --serial N --window T0,T1
                                  [--coarse STEP] [--fine STEP] [--importer EXE] [--native EXE] [--serum-root DIR]
  Imports SERUMPRESET once into WORK_DIR (with its content), then renders the phrase SPEC (KEY:VEL:START:LEN,..., lead-in included) natively with the rank-0
  start draw of the note whose serial is N forced to every multiple of COARSE (default 512) turns (Q0.16; needs a build whose start code reads SB_FORCE_SERIAL and
  SB_FORCE_VALUE), then around the best one in steps of FINE (default 16). The cost is the residual of reference minus native in the mid channel over the window T0,T1
  (seconds) relative to the reference level, in dB. Prints the best draw, its residual and the residual of the unforced render. Exit 0; 1 on a failed render.
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

REPO = Path(__file__).resolve().parent.parent


def render(a, work, env_extra):
    env = {**os.environ, **env_extra}
    r = subprocess.run([str(a.native), "--manifest", str(work / "native.tsv"), "--user-dir", str(work), "--tier", "high", "--sr", "48000"],
                       capture_output=True, text=True, env=env)
    if r.returncode != 0:
        print(r.stdout[-300:], r.stderr[-300:], file=sys.stderr)
        sys.exit(1)
    x, _ = sf.read(work / "native.wav")
    return x.mean(axis=1) if x.ndim > 1 else x


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("work_dir", type=Path)
    ap.add_argument("--preset", type=Path, required=True)
    ap.add_argument("--reference", type=Path, required=True)
    ap.add_argument("--notes", required=True)
    ap.add_argument("--duration", type=float, required=True)
    ap.add_argument("--serial", type=int, required=True)
    ap.add_argument("--window", required=True)
    ap.add_argument("--coarse", type=int, default=512)
    ap.add_argument("--fine", type=int, default=16)
    ap.add_argument("--importer", type=Path, default=REPO / "build-dev/tools/serum-import/synthyboy_serum_import")
    ap.add_argument("--native", type=Path, default=REPO / "build-dev/tools/preset-render/synthyboy_ref_render")
    ap.add_argument("--serum-root", default=os.environ.get("SERUM_ROOT"))
    a = ap.parse_args()
    work = a.work_dir
    work.mkdir(parents=True, exist_ok=True)
    if not (work / "presets" / f"{a.preset.stem}.sbpreset").exists():
        cmd = [str(a.importer), "--in", str(a.preset), "--out", str(work / "presets"), "--content-dir", str(work / "content"), "--report"]
        if a.serum_root:
            cmd += ["--serum-root", a.serum_root]
        subprocess.run(cmd, check=True, capture_output=True)
    (work / "native.tsv").write_text("\t".join([a.preset.stem, str(work / "presets" / f"{a.preset.stem}.sbpreset"), a.notes, str(a.duration), str(work / "native.wav")]) + "\n")
    ref, _ = sf.read(a.reference)
    ref = ref.mean(axis=1) if ref.ndim > 1 else ref
    t0, t1 = (float(x) for x in a.window.split(","))
    i0, i1 = int(t0 * 48000), int(t1 * 48000)
    rms_ref = np.sqrt(np.mean(ref[i0:i1] ** 2))

    def cost(v):
        env = {} if v is None else {"SB_FORCE_SERIAL": str(a.serial), "SB_FORCE_VALUE": str(v)}
        nat = render(a, work, env)
        n = min(len(nat), len(ref))
        return 20 * np.log10(max(np.sqrt(np.mean((ref[i0:min(i1, n)] - nat[i0:min(i1, n)]) ** 2)), 1e-12) / rms_ref)

    base = cost(None)
    best = min(((cost(v), v) for v in range(0, 65536, a.coarse)))
    fine = min(((cost(v % 65536), v % 65536) for v in range(best[1] - a.coarse, best[1] + a.coarse + 1, a.fine)))
    print(f"serial {a.serial}: best draw {fine[1]} residual {fine[0]:.1f} dB (unforced {base:.1f} dB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
