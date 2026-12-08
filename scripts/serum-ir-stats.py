#!/usr/bin/env python3
# SynthyBoy - level statistics of impulse response files (peak, RMS, energy, per channel and mid), to find the normalisation law of a convolver.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-stats.py FILE [FILE ...]

Prints per file: sample rate, frames, channels, peak per channel and of the mid and side signal (dBFS), total energy (dB) and the RMS (dB), the sum of the absolute values (dB).
Every file may be a FLAC or WAV; a relative name is looked up under SERUM_ROOT/Impulses (the library layout of the reference instrument). Exit 0 / 1."""
import argparse
import os
import sys

import numpy as np
import soundfile as sf


def db(x):
    return 20.0 * np.log10(max(float(x), 1e-12))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], usage=__doc__.split("\n\n")[0].replace("Usage: ", ""))
    ap.add_argument("files", nargs="+")
    args = ap.parse_args()
    root = os.environ.get("SERUM_ROOT", "")
    status = 0
    for f in args.files:
        path = f if os.path.isfile(f) else os.path.join(root, "Impulses", f)
        if not os.path.isfile(path):
            print(f"missing: {f}", file=sys.stderr)
            status = 1
            continue
        d, rate = sf.read(path, always_2d=True)
        peaks = [db(np.max(np.abs(d[:, c]))) for c in range(d.shape[1])]
        mid = 0.5 * (d[:, 0] + d[:, -1]) if d.shape[1] > 1 else d[:, 0]
        side = 0.5 * (d[:, 0] - d[:, -1]) if d.shape[1] > 1 else np.zeros(len(d))
        energy = 10.0 * np.log10(max(float(np.sum(d ** 2)), 1e-24))
        rms = db(np.sqrt(np.mean(d ** 2)))
        absum = db(np.sum(np.abs(d)) / d.shape[1])
        gp = np.max(np.abs(d))
        tpeak = float(np.argmax(np.max(np.abs(d), axis=1))) / rate
        within = " ".join(f"first{t:g}s {db(gp) - db(np.max(np.abs(d[: int(t * rate)]))):+.2f}" for t in (0.5, 1.0, 2.0, 3.0, 4.0))
        vec = np.max(np.sqrt(np.sum(d ** 2, axis=1)))
        half = np.max(np.abs(d).sum(axis=1)) / 2.0
        cand = f"peak-vs-global: mean-of-peaks {db(gp) - db(np.mean([np.max(np.abs(d[:, c])) for c in range(d.shape[1])])):+.2f} dB, rms-of-peaks {db(gp) - db(np.sqrt(np.mean([np.max(np.abs(d[:, c])) ** 2 for c in range(d.shape[1])]))):+.2f} dB, vector {db(gp) - db(vec):+.2f} dB, half-sum {db(gp) - db(half):+.2f} dB"
        print(f"{os.path.basename(path)}: {rate} Hz, {len(d)} frames, {d.shape[1]} ch, peak L/R {' '.join(f'{p:.2f}' for p in peaks)} mid {db(np.max(np.abs(mid))):.2f} side {db(np.max(np.abs(side))):.2f} dBFS, energy {energy:.2f} dB, rms {rms:.2f} dB, sum|x| {absum:.2f} dB; peak at {tpeak:.3f} s, global peak over peak within the window (dB): {within}; {cand}")
    return status


if __name__ == "__main__":
    sys.exit(main())
