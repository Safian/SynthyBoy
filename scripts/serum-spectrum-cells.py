#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Show which bands and which times make the spectrum score of serum-parity.py (the same STFT, weights and error cap).

Usage: scripts/serum-spectrum-cells.py REFERENCE.wav NATIVE.wav [--top N] [--step SEC]
  Prints the score, the share of every band (weighted error, mean signed difference native minus reference in dB) and the share of every time step,
  then the N cells (time step x band) with the largest weighted error. Exit 1 when a file is missing.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.ndimage import uniform_filter1d
from scipy.signal import stft

spec = importlib.util.spec_from_file_location("serum_parity", Path(__file__).with_name("serum-parity.py"))
parity = importlib.util.module_from_spec(spec)
spec.loader.exec_module(parity)


def read(path: Path):
    sr, arr = wavfile.read(str(path))
    x = arr.astype(np.float64)
    if np.issubdtype(arr.dtype, np.integer):
        x /= np.iinfo(arr.dtype).max + 1.0
    return sr, x if x.ndim == 2 else np.stack([x, x], axis=1)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("reference", type=Path)
    ap.add_argument("native", type=Path)
    ap.add_argument("--top", type=int, default=12)
    ap.add_argument("--step", type=float, default=0.25)
    a = ap.parse_args()
    for p in (a.reference, a.native):
        if not p.is_file():
            print(f"missing {p}", file=sys.stderr)
            return 1
    sr, ref = read(a.reference)
    _, nat = read(a.native)
    n = min(len(ref), len(nat))
    ref, nat = ref[:n], nat[:n]
    edges = parity.BAND_EDGES
    nfft = round(sr * 0.064)
    hop = nfft - round(nfft * 0.8125)
    spectra = []
    for x in (ref, nat):
        x = x / max(np.sqrt(np.mean(x ** 2)), 1e-12)
        f, t, tr = stft(x.T, fs=sr, nperseg=nfft, noverlap=round(nfft * 0.8125))
        power = np.mean(abs(tr) ** 2, axis=0)
        bands = np.array([power[(f >= lo) & (f < hi)].sum(axis=0) for lo, hi in zip(edges, edges[1:])])
        spectra.append(10 * np.log10(np.maximum(uniform_filter1d(bands, 5, axis=1), 1e-9)))
    weight = np.clip((spectra[0] + 55) / 38, 0, 1) ** 1.5
    wsum = float(np.sum(weight))
    diff = spectra[1] - spectra[0]
    err = np.minimum(abs(diff), 38)
    contrib = err * weight / wsum
    print(f"spectrum score {contrib.sum():.3f} dB over {weight.shape[1]} frames")
    print("band (Hz)        share  weight  mean|err|  mean diff (native - reference)")
    for b in range(len(edges) - 1):
        w = weight[b].sum()
        md = float(np.sum(diff[b] * weight[b]) / max(w, 1e-9))
        me = float(np.sum(err[b] * weight[b]) / max(w, 1e-9))
        print(f"{edges[b]:6.0f}-{edges[b + 1]:6.0f}  {contrib[b].sum():6.3f}  {w / wsum:6.3f}  {me:8.2f}  {md:+8.2f}")
    frames_per_step = max(1, round(a.step * sr / hop))
    print(f"time step {a.step:.2f} s: share of the score")
    for i in range(0, weight.shape[1], frames_per_step):
        c = contrib[:, i:i + frames_per_step].sum()
        if c > 0.02:
            print(f"  {i * hop / sr:6.2f} s  {c:6.3f}")
    flat = [(contrib[b, i], b, i) for b in range(contrib.shape[0]) for i in range(contrib.shape[1])]
    flat.sort(reverse=True)
    print(f"top {a.top} cells")
    for c, b, i in flat[:a.top]:
        print(f"  t {i * hop / sr:6.2f} s  band {edges[b]:6.0f}-{edges[b + 1]:6.0f}  share {c:.4f}  ref {spectra[0][b, i]:7.1f} dB  native {spectra[1][b, i]:7.1f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
