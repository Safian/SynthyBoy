#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The strongest spectral lines of a window of the reference and the native render of one case directory.

Usage: scripts/serum-spectrum-peaks.py CASE_DIR [--from 0.1] [--to 0.5] [--top 6] [--fmin 10] [--fmax 12000]
  CASE_DIR holds reference.wav and native.wav (serum-variants.py / serum-parity.py run directory). The window FROM .. TO (seconds of the file) of the mean channel is
  Hann windowed and zero padded to 16 times its length; the TOP strongest local maxima (frequency Hz, level dB relative to the strongest) are printed per engine. Exit 0.
"""
import argparse
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def peaks(path: Path, t0: float, t1: float, top: int, fmin: float, fmax: float):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    x = x[int(t0 * sr):int(t1 * sr)]
    n = len(x)
    pad = 16 * n
    spec = np.abs(np.fft.rfft(x * np.hanning(n), pad))
    freq = np.fft.rfftfreq(pad, 1.0 / sr)
    ok = (freq >= fmin) & (freq <= fmax)
    idx = [i for i in range(1, len(spec) - 1) if ok[i] and spec[i] >= spec[i - 1] and spec[i] > spec[i + 1]]
    idx.sort(key=lambda i: -spec[i])
    chosen = []
    for i in idx:
        if all(abs(freq[i] - freq[j]) > 0.1 * freq[j] for j in chosen):
            chosen.append(i)
        if len(chosen) >= top:
            break
    ref = spec[chosen[0]] if chosen else 1.0
    return [(freq[i], 20 * np.log10(spec[i] / ref + 1e-12)) for i in chosen]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--from", dest="t0", type=float, default=0.1)
    ap.add_argument("--to", dest="t1", type=float, default=0.5)
    ap.add_argument("--top", type=int, default=6)
    ap.add_argument("--fmin", type=float, default=10.0)
    ap.add_argument("--fmax", type=float, default=12000.0)
    a = ap.parse_args()
    for name in ("reference", "native"):
        p = peaks(a.case_dir / f"{name}.wav", a.t0, a.t1, a.top, a.fmin, a.fmax)
        print(f"{name:9s} " + "  ".join(f"{f:8.1f}Hz {d:+6.1f}" for f, d in p))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
