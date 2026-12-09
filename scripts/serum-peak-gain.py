#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Gain of a unit at the strongest partials of an unfiltered capture: filtered reference and filtered native against the same partials of the dry capture.

Usage: scripts/serum-peak-gain.py DRY.wav REF.wav NAT.wav [--nat-dry NATDRY.wav] [--start S] [--len S] [--top N] [--fmin HZ] [--fmax HZ] [--channel M|L|R]
  The window is read from every file (Hann, mid channel by default). The --top strongest local maxima of DRY between --fmin and --fmax are taken as partials; per partial the
  peak level (maximum within +-0.4 percent (at least 3 Hz) of its frequency) of REF and NAT is read and the gain against DRY printed: `f Hz  dry dB  ref gain  nat gain  nat - ref`.
  Prints the mean and the rms of `nat - ref` at the end. Exit 0 / 1.
"""
import argparse
import sys
from scipy.io import wavfile

import numpy as np


def read(path, channel):
    sr, x = wavfile.read(path)
    x = np.asarray(x, dtype=np.float64).reshape(len(x), -1)
    ch = x.shape[1]
    if ch == 1:
        return x[:, 0], sr
    return {"L": x[:, 0], "R": x[:, 1], "M": 0.5 * (x[:, 0] + x[:, 1])}[channel], sr


def spectrum(x, sr, start, length):
    seg = x[int(start * sr):int((start + length) * sr)]
    seg = seg * np.hanning(len(seg))
    nfft = 1 << int(np.ceil(np.log2(len(seg) * 4)))
    mag = np.abs(np.fft.rfft(seg, nfft))
    return mag, np.fft.rfftfreq(nfft, 1.0 / sr)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("ref")
    ap.add_argument("nat")
    ap.add_argument("--start", type=float, default=0.2)
    ap.add_argument("--len", type=float, default=0.4)
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--fmin", type=float, default=200.0)
    ap.add_argument("--fmax", type=float, default=12000.0)
    ap.add_argument("--channel", default="M")
    ap.add_argument("--nat-dry", help="dry capture of the native side (default: DRY)")
    a = ap.parse_args()
    spectra = []
    for p in (a.dry, a.ref, a.nat, a.nat_dry or a.dry):
        x, sr = read(p, a.channel)
        spectra.append(spectrum(x, sr, a.start, a.len))
    dmag, freqs = spectra[0]
    sel = (freqs >= a.fmin) & (freqs <= a.fmax)
    peak = np.zeros(len(dmag), bool)
    peak[1:-1] = (dmag[1:-1] > dmag[:-2]) & (dmag[1:-1] >= dmag[2:])
    idx = np.where(peak & sel)[0]
    idx = idx[np.argsort(dmag[idx])[::-1][:a.top]]
    idx = np.sort(idx)
    ref_db = []
    rows = []
    for i in idx:
        f = freqs[i]
        w = max(0.004 * f, 3.0)
        lo, hi = np.searchsorted(freqs, f - w), np.searchsorted(freqs, f + w)
        d = 20 * np.log10(dmag[i] + 1e-12)
        r = 20 * np.log10(spectra[1][0][lo:hi].max() + 1e-12) - d
        n = 20 * np.log10(spectra[2][0][lo:hi].max() + 1e-12) - 20 * np.log10(spectra[3][0][lo:hi].max() + 1e-12)
        rows.append((f, d, r, n))
        ref_db.append(n - r)
        print(f"{f:9.1f} Hz  dry {d:7.2f}  ref {r:7.2f}  nat {n:7.2f}  diff {n - r:6.2f}")
    diff = np.array(ref_db)
    print(f"mean {diff.mean():.2f} dB, rms {np.sqrt((diff ** 2).mean()):.2f} dB over {len(diff)} partials")
    return 0


if __name__ == "__main__":
    sys.exit(main())
