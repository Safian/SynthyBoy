#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Reads the rank 0 start draw of several note serials of one phrase against a saved reference render (one scan per serial).

Usage: scripts/serum-takes-scan.py OUT_DIR --preset SERUMPRESET --reference WAV --notes SPEC --duration S --serials N[,N..] [--window-length S] [--coarse C] [--fine F] [--serum-root DIR]
  SPEC is the whole note script (KEY:VEL:START:LEN,.., lead-in included, as in the native.tsv of a parity run). The serial of a note is its position in SPEC sorted by start
  (the order of the note starts of the engine). For every serial N the draw is scanned with scripts/serum-draw-scan.py over the window from the start of that note for
  --window-length seconds (default 0.45, cut at the next different start). Prints one line per serial: `serial N key K start T: draw D residual R dB (unforced U dB)`.
  Exit 0; 1 on a failed scan.
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--preset", type=Path, required=True)
    ap.add_argument("--reference", type=Path, required=True)
    ap.add_argument("--notes", required=True)
    ap.add_argument("--duration", type=float, required=True)
    ap.add_argument("--serials", required=True)
    ap.add_argument("--window-length", type=float, default=0.45)
    ap.add_argument("--coarse", type=int, default=1024)
    ap.add_argument("--fine", type=int, default=32)
    ap.add_argument("--serum-root", default=os.environ.get("SERUM_ROOT", "/Library/Audio/Presets/Xfer Records/Serum 2 Presets"))
    a = ap.parse_args()
    notes = [n.split(":") for n in a.notes.split(",")]
    order = sorted(range(len(notes)), key=lambda i: (float(notes[i][2]), i))
    starts = sorted({float(n[2]) for n in notes})
    for s in (int(x) for x in a.serials.split(",")):
        key, _, t0, _ = notes[order[s]]
        t0 = float(t0)
        later = [t for t in starts if t > t0 + 1e-6]
        t1 = min(t0 + a.window_length, later[0] if later else t0 + a.window_length)
        r = subprocess.run([sys.executable, str(HERE / "serum-draw-scan.py"), str(a.out_dir), "--preset", str(a.preset), "--reference", str(a.reference), "--notes", a.notes,
                            "--duration", str(a.duration), "--serial", str(s), "--window", f"{t0:.3f},{t1:.3f}", "--coarse", str(a.coarse), "--fine", str(a.fine),
                            "--serum-root", a.serum_root], capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stderr[-300:], file=sys.stderr)
            return 1
        m = re.search(r"best draw (\d+) residual (-?[\d.]+) dB \(unforced (-?[\d.]+) dB\)", r.stdout)
        print(f"serial {s} key {key} start {t0:.2f}: draw {m.group(1)} residual {m.group(2)} dB (unforced {m.group(3)} dB)" if m else r.stdout.strip())
    return 0


if __name__ == "__main__":
    sys.exit(main())
