#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Reads the start draw of the second note of a two-note phrase on the reference runner for a list of gaps between the first note's release and the second start.

Usage: scripts/serum-start-tail-scan.py OUT_DIR --preset SERUMPRESET --gaps G[,G..] [--keys 48,60] [--first-length S] [--second-length S] [--start S] [--serial N] [--coarse C] [--fine F] [--serum-root DIR]
  For every gap G (seconds from the release of the first note to the start of the second) the phrase is rendered on the reference runner (SERUM_REFERENCE_RUNNER) and the
  rank 0 start draw of the note with serial N (default 1, the second start) is searched with scripts/serum-draw-scan.py (the render tool of the build, --force-start-draw).
  Prints one line per gap: the best draw, its residual and the residual of the unforced render. Draws that differ between gaps are different rows of the reference.
  Exit 0; 1 on a failed render.
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REF = os.environ.get("SERUM_REFERENCE_RUNNER", "/Users/szabi/Documents/Projects/Safian/.hw-local/tools/serum-reference/build/synthyboy_serum_reference")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--preset", type=Path, required=True)
    ap.add_argument("--gaps", required=True)
    ap.add_argument("--keys", default="48,60")
    ap.add_argument("--first-length", type=float, default=0.5)
    ap.add_argument("--second-length", type=float, default=0.65)
    ap.add_argument("--start", type=float, default=0.1, help="start of the first note (seconds)")
    ap.add_argument("--serial", type=int, default=1)
    ap.add_argument("--coarse", type=int, default=1024)
    ap.add_argument("--fine", type=int, default=32)
    ap.add_argument("--serum-root", default=os.environ.get("SERUM_ROOT", "/Library/Audio/Presets/Xfer Records/Serum 2 Presets"))
    a = ap.parse_args()
    k1, k2 = (int(x) for x in a.keys.split(","))
    env = {**os.environ, "AB_SAMPLE_RATE": "48000", "AB_FORMAT": "serum", "AB_BPM": "120", "AB_TRANSPORT_PLAYING": "0"}
    for gap in (float(x) for x in a.gaps.split(",")):
        tag = f"g{int(round(gap * 1000))}"
        work = a.out_dir / tag
        work.mkdir(parents=True, exist_ok=True)
        s1 = a.start
        s2 = s1 + a.first_length + gap
        notes = f"{k1}:64:{s1}:{a.first_length},{k2}:96:{s2:.3f}:{a.second_length}"
        length = s2 + a.second_length + 0.3
        wav = work / "reference.wav"
        if not wav.exists():
            r = subprocess.run([REF, "--preset", str(a.preset), "--out", str(wav), "--id", tag, "--notes", notes, "--length", f"{length:.2f}", "--timeout", "90"], capture_output=True, env=env)
            if r.returncode != 0 or not wav.exists():
                print(f"reference render failed: {tag}", file=sys.stderr)
                return 1
        cmd = [sys.executable, str(HERE / "serum-draw-scan.py"), str(work), "--preset", str(a.preset), "--reference", str(wav), "--notes", notes, "--duration", f"{length:.2f}",
               "--serial", str(a.serial), "--window", f"{s2:.3f},{s2 + 0.5:.3f}", "--coarse", str(a.coarse), "--fine", str(a.fine)]
        if a.serum_root:
            cmd += ["--serum-root", a.serum_root]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stderr[-300:], file=sys.stderr)
            return 1
        print(f"gap {gap:5.2f}  {r.stdout.strip()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
