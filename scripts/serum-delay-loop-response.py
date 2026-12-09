#!/usr/bin/env python3
# SynthyBoy - loop response of a feedback delay per third-octave band: the spectrum of echo k + 1 over echo k of a burst capture, source and ours side by side.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-delay-loop-response.py WET.wav [OURS.wav] --t0 1.5 --period 1.0 [--len 0.12] [--echoes 1,2,3] [--channel left|right] [--lo 100] [--hi 12000]

WET is the capture of a short burst through a feedback delay, t0 the start (seconds) of the first echo window, period the time between two echoes that went through the loop filter once
(the loop time). For every k in --echoes the energy of the window k * period after t0 over the window of echo k - 1 is printed per third-octave band between --lo and --hi (dB), then the same for
OURS.wav and the difference (ours - source). A row per band: the loop gain (feedback times the loop filter) of the source, of ours and their difference; the last row is the broadband value.
Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, x = wavfile.read(path)
    return rate, x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)


def band_energy(x, rate, t, length, edges):
    seg = x[int(t * rate):int((t + length) * rate)] * np.hanning(int(length * rate))
    spec = np.abs(np.fft.rfft(seg, 1 << 16)) ** 2
    f = np.fft.rfftfreq(1 << 16, 1.0 / rate)
    return np.array([spec[(f >= lo) & (f < hi)].sum() + 1e-30 for lo, hi in edges])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("wet")
    ap.add_argument("ours", nargs="?")
    ap.add_argument("--t0", type=float, required=True)
    ap.add_argument("--period", type=float, required=True)
    ap.add_argument("--len", type=float, default=0.12)
    ap.add_argument("--echoes", default="1,2,3")
    ap.add_argument("--channel", default="left", choices=["left", "right"])
    ap.add_argument("--lo", type=float, default=100.0)
    ap.add_argument("--hi", type=float, default=12000.0)
    a = ap.parse_args()
    try:
        rate, src = load(a.wet)
        ours = load(a.ours)[1] if a.ours else None
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    ch = 0 if a.channel == "left" else 1
    n = int(np.floor(np.log2(a.hi / a.lo) * 3))
    edges = [(a.lo * 2 ** (i / 3), a.lo * 2 ** ((i + 1) / 3)) for i in range(n)]
    for k in [int(s) for s in a.echoes.split(",")]:
        ref0 = band_energy(src[:, ch], rate, a.t0 + (k - 1) * a.period, a.len, edges)
        ref1 = band_energy(src[:, ch], rate, a.t0 + k * a.period, a.len, edges)
        gs = 10 * np.log10(ref1 / ref0)
        line = "echo %d / %d" % (k + 1, k)
        if ours is None:
            print(line + "  broadband %+.2f dB" % (10 * np.log10(ref1.sum() / ref0.sum())))
            continue
        o0 = band_energy(ours[:, ch], rate, a.t0 + (k - 1) * a.period, a.len, edges)
        o1 = band_energy(ours[:, ch], rate, a.t0 + k * a.period, a.len, edges)
        go = 10 * np.log10(o1 / o0)
        print(line + "  broadband source %+.2f ours %+.2f diff %+.2f dB" % (10 * np.log10(ref1.sum() / ref0.sum()), 10 * np.log10(o1.sum() / o0.sum()), 10 * np.log10(o1.sum() / o0.sum()) - 10 * np.log10(ref1.sum() / ref0.sum())))
        for (lo, hi), s, o, w in zip(edges, gs, go, ref0):
            if 10 * np.log10(w) > 10 * np.log10(ref0.max()) - 40:
                print("   %6.0f-%6.0f Hz  source %+6.2f  ours %+6.2f  diff %+6.2f" % (lo, hi, s, o, o - s))
    return 0


if __name__ == "__main__":
    sys.exit(main())
