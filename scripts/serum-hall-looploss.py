#!/usr/bin/env python3
# SynthyBoy - extra loss per pass of the source Hall loop against ours, per octave band, and a two-shelf fit of it.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-hall-looploss.py REF.wav OURS.wav [REF2.wav OURS2.wav ...] [--loop-sec 0.2877] [--start 2.1] [--win 0.25] [--drop 40] [--fit]

Each pair is the source capture and our replay of the same noise burst through the Hall (mono mean of both channels). Per octave band the 60 dB decay time
T60 comes from the slope of the band energy between its peak and --drop dB below it (as scripts/serum-fx-probe.py band-decay). The extra loss per pass of
the feedback loop that ours needs is (60 / T60 source - 60 / T60 ours) * --loop-sec in dB (positive = ours must lose more). The values of all pairs are
averaged per band and printed; with --fit two first order high shelves (a cut and a boost, corner and gain each) are fitted to the negative of that curve
(the correction filter is a gain, so its dB is minus the loss) over the band centres and printed. Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares

EDGES = [(50, 100), (100, 200), (200, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 12800), (12800, 20000)]


def band_t60(path, start, win, drop):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64)
    m = 0.5 * (x[:, 0] + x[:, 1]) if x.ndim > 1 else x
    n = int(win * rate)
    frames = [m[i:i + n] * np.hanning(n) for i in range(int(start * rate), len(m) - n, n)]
    spec = np.array([np.abs(np.fft.rfft(f)) ** 2 for f in frames])
    f = np.fft.rfftfreq(n, 1.0 / rate)
    out = []
    for lo, hi in EDGES:
        e = 10 * np.log10(np.maximum(spec[:, (f >= lo) & (f < hi)].sum(axis=1), 1e-20))
        top = int(np.argmax(e))
        end = top
        while end + 1 < len(e) and e[end + 1] > e[top] - drop:
            end += 1
        if end - top < 2:
            out.append(np.nan)
            continue
        slope = np.polyfit(np.arange(top, end + 1) * win, e[top:end + 1], 1)[0]
        out.append(-60.0 / slope if slope < -0.5 else np.nan)
    return np.array(out)


def shelf_db(f, fc, gain_db, sr=48000.0):
    """Magnitude in dB of a first order high shelf made by the bilinear transform at rate sr: unity at DC, gain_db far above fc (pole at fc, zero at fc / gain)."""
    k = 10.0 ** (gain_db / 20.0)
    u = np.tan(np.pi * f / sr)
    wp = np.tan(np.pi * fc / sr)
    wz = wp / k
    return 10 * np.log10((1 + (u / wz) ** 2) / (1 + (u / wp) ** 2))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("wavs", nargs="+")
    ap.add_argument("--loop-sec", type=float, default=0.2877)
    ap.add_argument("--start", type=float, default=2.1)
    ap.add_argument("--win", type=float, default=0.25)
    ap.add_argument("--drop", type=float, default=40.0)
    ap.add_argument("--fit", action="store_true")
    a = ap.parse_args()
    if len(a.wavs) % 2:
        print("pairs of REF OURS expected", file=sys.stderr)
        return 1
    try:
        rows = []
        for i in range(0, len(a.wavs), 2):
            tr = band_t60(a.wavs[i], a.start, a.win, a.drop)
            to = band_t60(a.wavs[i + 1], a.start, a.win, a.drop)
            rows.append((60.0 / tr - 60.0 / to) * a.loop_sec)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    rows = np.array(rows)
    mean = np.nanmean(rows, axis=0)
    centres = np.array([np.sqrt(lo * hi) for lo, hi in EDGES])
    for (lo, hi), c, m, r in zip(EDGES, centres, mean, rows.T):
        print(f"{lo:6d}-{hi:6d} Hz  extra loss per pass {m:+.2f} dB   per pair " + " ".join(f"{v:+.2f}" for v in r))
    if a.fit:
        target = -(mean - mean[1])           # a gain in dB, relative to the 100 .. 200 Hz band
        ok = ~np.isnan(target)

        def resid(p):
            return shelf_db(centres[ok], p[0], p[1]) + shelf_db(centres[ok], p[2], p[3]) - target[ok]

        best = None
        for fa in (1500.0, 3000.0, 6000.0):
            for fb in (8000.0, 12000.0, 16000.0):
                r = least_squares(resid, [fa, -1.0, fb, 2.0], bounds=([300, -6, 3000, -1], [12000, 1, 22000, 10]))
                if best is None or r.cost < best.cost:
                    best = r
        p = best.x
        print(f"fit: cut shelf corner {p[0]:.0f} Hz {p[1]:+.2f} dB, boost shelf corner {p[2]:.0f} Hz {p[3]:+.2f} dB, rms {np.sqrt(2 * best.cost / ok.sum()):.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
