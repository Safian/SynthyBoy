#!/usr/bin/env python3
# SynthyBoy - compare the fine magnitude response (and the group of resonances) of two extracted impulse responses channel by channel.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-fine.py A.wav B.wav [--len-ms N] [--lo HZ] [--hi HZ] [--smooth HZ] [--channel N]

A and B are multichannel impulse responses (serum-ir-extract.py extract). Per channel the magnitude responses of the first --len-ms of both (default 1500) are compared on the band
--lo .. --hi (default 100 .. 4000 Hz) after a --smooth Hz moving average (default 0, the raw bins): the rms and the mean of B - A in dB, the correlation of the two dB curves,
and the worst 5 bins. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description="fine magnitude comparison of two impulse responses")
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--len-ms", type=float, default=1500.0)
    ap.add_argument("--lo", type=float, default=100.0)
    ap.add_argument("--hi", type=float, default=4000.0)
    ap.add_argument("--smooth", type=float, default=0.0)
    ap.add_argument("--channel", type=int, default=-1)
    a = ap.parse_args()
    try:
        rate, x = wavfile.read(a.a)
        _, y = wavfile.read(a.b)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    n = int(a.len_ms * rate / 1000.0)
    nfft = 1 << int(np.ceil(np.log2(n)))
    f = np.fft.rfftfreq(nfft, 1.0 / rate)
    sel = (f >= a.lo) & (f <= a.hi)
    for ch in range(x.shape[1]):
        if a.channel >= 0 and ch != a.channel:
            continue
        ha = 20 * np.log10(np.abs(np.fft.rfft(x[:n, ch].astype(float), nfft)) + 1e-12)
        hb = 20 * np.log10(np.abs(np.fft.rfft(y[:n, ch].astype(float), nfft)) + 1e-12)
        if a.smooth > 0:
            k = max(1, int(a.smooth / (rate / nfft)))
            ker = np.ones(k) / k
            ha, hb = np.convolve(ha, ker, "same"), np.convolve(hb, ker, "same")
        d = (hb - ha)[sel]
        c = float(np.corrcoef(ha[sel], hb[sel])[0, 1])
        worst = np.argsort(-np.abs(d))[:5]
        print(f"ch{ch}: B-A mean {d.mean():+.2f} dB rms {np.sqrt(np.mean(d ** 2)):.2f} dB, curve correlation {c:+.3f}; worst " + ", ".join(f"{f[sel][i]:.0f} Hz {d[i]:+.1f}" for i in worst))
    return 0


if __name__ == "__main__":
    sys.exit(main())
