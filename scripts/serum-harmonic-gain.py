#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Gain of a unit at the harmonics of held notes: wet capture against dry capture of the same oscillator.

Usage: scripts/serum-harmonic-gain.py DRY.wav WET.wav NOTES --octave N [--harmonics N] [--min-db DB] [--channel m|0|1] [--csv FILE]
  NOTES is the note list of the capture (key:velocity:start:length,...); the oscillator plays the pitch of the key shifted by --octave octaves.
  Per note and harmonic k the complex amplitudes of both captures are read over the steady part of the note (start + 0.10 s to start + min (0.35, length - 0.05));
  a harmonic whose dry amplitude is more than --min-db (default 40) below the strongest one of the note is skipped. Prints `f Hz  gain dB  phase deg` sorted by
  frequency (one line per note and harmonic); --csv writes the same table.
  Exit 0.
"""
import argparse
import sys

import numpy as np
import soundfile as sf


def amplitudes(x, sr, f0, a, b, count):
    i0, i1 = int(a * sr), int(b * sr)
    periods = max(1, int((b - a) * f0))
    n = int(round(periods * sr / f0))
    seg = x[i0:i0 + n]
    t = (np.arange(len(seg)) + i0) / sr
    return np.array([2 * np.mean(seg * np.exp(-2j * np.pi * k * f0 * t)) for k in range(1, count + 1)])


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("notes")
    ap.add_argument("--octave", type=int, default=0)
    ap.add_argument("--harmonics", type=int, default=40)
    ap.add_argument("--min-db", type=float, default=40.0)
    ap.add_argument("--channel", default="m")
    ap.add_argument("--csv")
    a = ap.parse_args()
    dry, sr = sf.read(a.dry)
    wet, _ = sf.read(a.wet)
    pick = (lambda x: x.mean(axis=1)) if a.channel == "m" else (lambda x: x[:, int(a.channel)])
    dry, wet = pick(dry), pick(wet)
    rows = []
    for item in a.notes.split(","):
        key, _, ts, ln = item.split(":")
        key, ts, ln = int(key), float(ts), float(ln)
        f0 = 440.0 * 2.0 ** ((key - 69 + 12 * a.octave) / 12.0)
        lo, hi = ts + 0.10, ts + min(0.35, ln - 0.05)
        d, w = amplitudes(dry, sr, f0, lo, hi, a.harmonics), amplitudes(wet, sr, f0, lo, hi, a.harmonics)
        top = np.max(np.abs(d))
        for k in range(a.harmonics):
            f = f0 * (k + 1)
            if f > 0.45 * sr or abs(d[k]) < top * 10 ** (-a.min_db / 20):
                continue
            g = w[k] / d[k]
            rows.append((f, 20 * np.log10(max(abs(g), 1e-9)), np.degrees(np.angle(g))))
    rows.sort()
    for f, g, p in rows:
        print(f"{f:9.1f}  {g:+7.2f}  {p:+8.1f}")
    if a.csv:
        with open(a.csv, "w") as fh:
            fh.write("f_hz,gain_db,phase_deg\n" + "".join(f"{f:.2f},{g:.3f},{p:.2f}\n" for f, g, p in rows))
    return 0


if __name__ == "__main__":
    sys.exit(main())
