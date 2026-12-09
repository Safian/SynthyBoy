#!/usr/bin/env python3
# SynthyBoy - the feedback passes of one click through a chorus: delay and gain of the strongest taps of the impulse response (Wiener deconvolution of the click window), captures side by side.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-chorus-passes.py DRY.wav TIME WET.wav [WET2.wav ...] [--len-ms 300] [--top 14] [--channel left|right] [--min-gain 0.0005]

DRY is the capture of the click with the stage off, every WET the same clicks through the stage. The window of --len-ms after TIME (seconds) is deconvolved by the dry click (Wiener, eps relative) and the
--top strongest taps (peaks of the absolute response, 0.3 ms apart at least) are printed per capture as `delay ms : gain`, in time order. Used to compare the loop (feedback) passes of the source and the
engine. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    return rate, x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def taps(dry, wet, rate, top, min_gain):
    nfft = 1 << int(np.ceil(np.log2(len(dry) + len(wet))))
    d = np.fft.rfft(dry, nfft)
    w = np.fft.rfft(wet, nfft)
    h = np.fft.irfft(w * np.conj(d) / (np.abs(d) ** 2 + 0.002 * float(np.mean(np.abs(d) ** 2)) + 1e-30), nfft)[:len(wet)]
    h[:int(0.0006 * rate)] = 0.0
    out = []
    guard = int(0.0003 * rate)
    for _ in range(top):
        k = int(np.argmax(np.abs(h)))
        if abs(h[k]) < min_gain:
            break
        out.append((1000.0 * k / rate, float(h[k])))
        h[max(0, k - guard):k + guard + 1] = 0.0
    return sorted(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("time", type=float)
    ap.add_argument("wets", nargs="+")
    ap.add_argument("--len-ms", type=float, default=300.0)
    ap.add_argument("--top", type=int, default=14)
    ap.add_argument("--channel", default="left", choices=["left", "right"])
    ap.add_argument("--min-gain", type=float, default=0.0005)
    a = ap.parse_args()
    try:
        rate, x = load(a.dry)
        ys = [load(p)[1] for p in a.wets]
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ch = 0 if a.channel == "left" else 1
    s = int(a.time * rate)
    w = int(a.len_ms * 0.001 * rate)
    for p, y in zip(a.wets, ys):
        t = taps(x[s:s + w, ch], y[s:s + w, ch], rate, a.top, a.min_gain)
        print(p.split("/")[-2] + "/" + p.split("/")[-1] + ": " + "  ".join(f"{d:.2f}:{g:+.4f}" for d, g in t))
    return 0


if __name__ == "__main__":
    sys.exit(main())
