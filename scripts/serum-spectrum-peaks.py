#!/usr/bin/env python3
# SynthyBoy - list the strongest spectral peaks of a window of a WAV file, per channel.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-spectrum-peaks.py FILE.wav [--start S] [--len S] [--top N] [--fmax HZ] [--fmin HZ] [--channel L|R|M|S] [--min-db DB]

Hann-windowed FFT (zero padded to 8 times the window) of FILE from --start for --len seconds (default 0.5 s from 0.3 s), the local maxima of the
magnitude between --fmin and --fmax (parabolic interpolation of the frequency), the --top strongest listed as `frequency Hz  level dB` with the level
relative to the strongest peak. Use it on a sustained probe to see where a frequency shifter, a filter or a modulator put the partials.
Exit 0; 1 on a missing or unreadable file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def read(path):
    rate, a = wavfile.read(path)
    if a.dtype.kind == "i":
        a = a.astype(np.float64) / float(np.iinfo(a.dtype).max + 1)
    else:
        a = a.astype(np.float64)
    return (a.reshape(-1, 1) if a.ndim == 1 else a), rate


def main():
    ap = argparse.ArgumentParser(description="strongest spectral peaks of a window of a WAV")
    ap.add_argument("file")
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--len", type=float, default=0.5)
    ap.add_argument("--top", type=int, default=12)
    ap.add_argument("--fmin", type=float, default=20.0)
    ap.add_argument("--fmax", type=float, default=8000.0)
    ap.add_argument("--channel", default="L", choices=["L", "R", "M", "S"])
    ap.add_argument("--min-db", type=float, default=-80.0)
    a = ap.parse_args()
    try:
        x, rate = read(a.file)
    except (OSError, ValueError) as e:
        print(f"{a.file}: {e}", file=sys.stderr)
        return 1
    ch = {"L": x[:, 0], "R": x[:, -1], "M": x.mean(axis=1), "S": (x[:, 0] - x[:, -1]) * 0.5}[a.channel]
    s = int(a.start * rate)
    seg = ch[s:s + int(a.len * rate)]
    if len(seg) < 64:
        print("window outside the file", file=sys.stderr)
        return 1
    seg = seg * np.hanning(len(seg))
    nfft = 1 << int(np.ceil(np.log2(len(seg) * 8)))
    mag = np.abs(np.fft.rfft(seg, nfft))
    f = np.arange(len(mag)) * rate / nfft
    ref = mag.max() or 1.0
    db = 20 * np.log10(np.maximum(mag, 1e-12) / ref)
    idx = [i for i in range(1, len(mag) - 1) if mag[i] >= mag[i - 1] and mag[i] > mag[i + 1] and a.fmin <= f[i] <= a.fmax and db[i] >= a.min_db]
    idx.sort(key=lambda i: -mag[i])
    for i in idx[:a.top]:
        y0, y1, y2 = np.log(np.maximum(mag[i - 1:i + 2], 1e-12))
        d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2) if (y0 - 2 * y1 + y2) != 0 else 0.0
        print(f"{(i + d) * rate / nfft:9.2f} Hz  {db[i]:7.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
