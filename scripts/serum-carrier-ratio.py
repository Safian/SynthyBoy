#!/usr/bin/env python3
# SynthyBoy - how much of the power around the harmonics of a sustained tone stays in the carrier (the modulation depth of a modulated unit seen from the outside).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-carrier-ratio.py FILE.wav... [--f0 261.6256] [--harm 1,2,3,4] [--band 12] [--core 0.35] [--start 1.0] [--len 2.5] [--channel L|R|M|S]

For every file a Hann-windowed spectrum of the window is taken; around each harmonic (n * f0) the power within +-core Hz is the carrier and the power between core and
+-band Hz is the sideband power. Prints one line per file: carrier-to-sideband ratio in dB per harmonic. Exit 0; 1 on a bad file."""
import argparse
import os
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description="carrier to sideband power around the harmonics of a sustained tone")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--f0", type=float, default=261.6256)
    ap.add_argument("--harm", default="1,2,3,4")
    ap.add_argument("--band", type=float, default=12.0)
    ap.add_argument("--core", type=float, default=0.35)
    ap.add_argument("--start", type=float, default=1.0)
    ap.add_argument("--len", type=float, default=2.5)
    ap.add_argument("--channel", default="L", choices=["L", "R", "M", "S"])
    a = ap.parse_args()
    harms = [int(h) for h in a.harm.split(",")]
    for path in a.files:
        try:
            rate, x = wavfile.read(path)
        except (OSError, ValueError) as e:
            print(e, file=sys.stderr)
            return 1
        x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
        ch = {"L": x[:, 0], "R": x[:, 1], "M": 0.5 * (x[:, 0] + x[:, 1]), "S": 0.5 * (x[:, 0] - x[:, 1])}[a.channel]
        seg = ch[int(a.start * rate):int((a.start + a.len) * rate)]
        spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
        freq = np.fft.rfftfreq(len(seg), 1.0 / rate)
        cells = []
        for h in harms:
            c = h * a.f0
            core = spec[np.abs(freq - c) <= a.core].sum()
            side = spec[(np.abs(freq - c) > a.core) & (np.abs(freq - c) <= a.band)].sum()
            cells.append(f"h{h} {10 * np.log10(core / (side + 1e-30)):6.1f} dB")
        print(f"{os.path.splitext(os.path.basename(path))[0]:12s} | " + "  ".join(cells))
    return 0


if __name__ == "__main__":
    sys.exit(main())
