#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Phase and level of the fundamental of every note of two renders of the same phrase, reference against native.

Usage: scripts/serum-note-phase-diff.py REF.wav NATIVE.wav --notes KEY:VEL:START:LEN,... [--shift S] [--harmonics N] [--from S] [--to S] [--semis ST]
  For each note the complex amplitude of the fundamental (key frequency, optionally shifted by --semis, default 0; the reference plays one octave lower in some
  presets: use --semis -12) and of its harmonics 2 .. N is fitted by least squares over the window start + FROM .. start + min(TO, LEN) (default 0.15 .. 0.6 s) in the
  mid channel; the line shows native / reference level in dB and the phase of native minus reference in turns (Q0.16 in brackets) for each harmonic.
  A start phase that differs between the engines shows as the same phase offset (in turns, times the harmonic number) on every harmonic of the note.
  --shift moves every note start (the lead-in takes shift the phrase by 3 s). Exit 0; 1 on unreadable files.
"""
import argparse
import sys

import numpy as np
import soundfile as sf


def fit(x, sr, f, a, b, harmonics):
    i0, i1 = int(a * sr), int(b * sr)
    t = np.arange(i1 - i0) / sr
    basis = np.stack([np.exp(2j * np.pi * f * h * t) for h in range(1, harmonics + 1)], axis=1)
    sol, *_ = np.linalg.lstsq(basis, x[i0:i1].astype(complex), rcond=None)
    return sol


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref")
    ap.add_argument("native")
    ap.add_argument("--notes", required=True)
    ap.add_argument("--shift", type=float, default=0.0)
    ap.add_argument("--harmonics", type=int, default=3)
    ap.add_argument("--from", dest="t0", type=float, default=0.15)
    ap.add_argument("--to", dest="t1", type=float, default=0.6)
    ap.add_argument("--semis", type=float, default=0.0)
    a = ap.parse_args()
    r, sr = sf.read(a.ref)
    n, sr2 = sf.read(a.native)
    if sr != sr2:
        print("sample rates differ", file=sys.stderr)
        return 1
    r = r.mean(axis=1) if r.ndim > 1 else r
    n = n.mean(axis=1) if n.ndim > 1 else n
    for item in a.notes.split(","):
        key, vel, start, ln = item.split(":")
        ts, ln = float(start) + a.shift, float(ln)
        f = 440.0 * 2.0 ** ((int(key) - 69.0 + a.semis) / 12.0)
        lo, hi = ts + a.t0, ts + min(a.t1, ln)
        if hi - lo < 0.05:
            print(f"{key:>3s} {ts:6.2f}  window too short")
            continue
        cr, cn = fit(r, sr, f, lo, hi, a.harmonics), fit(n, sr, f, lo, hi, a.harmonics)
        cells = []
        for h in range(a.harmonics):
            db = 20 * np.log10(max(abs(cn[h]), 1e-12) / max(abs(cr[h]), 1e-12))
            ph = (np.angle(cn[h] / cr[h]) / (2 * np.pi)) % 1.0
            cells.append(f"h{h + 1} {db:+6.1f} dB {ph:6.3f} ({int(round(ph * 65536)) & 65535:5d})")
        print(f"{key:>3s} {ts:6.2f}  " + "  ".join(cells))
    return 0


if __name__ == "__main__":
    sys.exit(main())
