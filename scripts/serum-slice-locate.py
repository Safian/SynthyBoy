#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Where in a source sample the notes of a sample-oscillator render start (the slice boundaries of the reference).

Usage: scripts/serum-slice-locate.py SAMPLE REFERENCE.wav NOTES [--start-ms 100] [--window-ms 60] [--min-corr 0.5]
  SAMPLE is the audio file the oscillator plays (any format soundfile reads), REFERENCE.wav the capture (rendered with the oscillator alone, no filter, no pitch
  tracking), NOTES the note list `key:vel:start:length,...` of the render. For every note the first --window-ms after its onset (the first sample above --onset (absolute, default 0.001) in the first 40 ms
  of the note is taken as the onset, else the loudest 5 ms) are matched against the sample resampled to the capture rate by normalised cross-correlation. Prints per note: key, matched sample
  position (seconds and fraction of the sample length) and the correlation (a match below --min-corr prints `none`). Exit 0 / 1.
"""
import argparse
import sys
from math import gcd
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.io import wavfile
from scipy.signal import fftconvolve, resample_poly


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("sample", type=Path)
    ap.add_argument("reference", type=Path)
    ap.add_argument("notes")
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--window-ms", type=float, default=60.0)
    ap.add_argument("--min-corr", type=float, default=0.5)
    ap.add_argument("--onset", type=float, default=0.001)
    a = ap.parse_args()
    try:
        src, sr_src = sf.read(a.sample, dtype="float64")
        sr, ref = wavfile.read(a.reference)
    except (OSError, RuntimeError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ref = ref.astype(np.float64)
    if np.abs(ref).max() > 4:
        ref /= 32768.0
    ref = ref.mean(axis=1) if ref.ndim > 1 else ref
    src = src.mean(axis=1) if src.ndim > 1 else src
    g = gcd(sr, sr_src)
    src = resample_poly(src, sr // g, sr_src // g)
    n = int(a.window_ms * sr / 1000)
    energy = np.convolve(src ** 2, np.ones(n), mode="valid")
    for item in a.notes.split(","):
        key, _, start, _len = item.split(":")
        i0 = int((float(start) + a.start_ms / 1000) * sr)
        seg = ref[i0:i0 + int(0.04 * sr)]
        step = int(0.005 * sr)
        if len(seg) < step or np.abs(seg).max() < 1e-6:
            print(f"key {key:>3s}  none (silent)")
            continue
        hit = np.nonzero(np.abs(seg) > a.onset)[0]
        on = int(hit[0]) if len(hit) else int(np.argmax([np.abs(seg[k:k + step]).max() for k in range(0, len(seg) - step + 1, step)])) * step
        w = ref[i0 + on:i0 + on + n]
        if len(w) < n:
            print(f"key {key:>3s}  none (short)")
            continue
        corr = fftconvolve(src, w[::-1], mode="valid") / np.sqrt(np.maximum(energy, 1e-18) * float((w ** 2).sum()) + 1e-18)
        pos = int(np.argmax(corr))
        ok = corr[pos] >= a.min_corr
        print(f"key {key:>3s}  " + (f"sample {pos / sr:8.4f} s  fraction {pos / len(src):.5f}  corr {corr[pos]:.3f}" if ok else f"none (best corr {corr[pos]:.3f})"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
