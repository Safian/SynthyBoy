#!/usr/bin/env python3
# SynthyBoy - the time after each click at which a capture falls to exact digital silence (and the level of the last non-zero sample before it).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-zero-after.py WET.wav TIME[,TIME...] [--within 1.0] [--run-ms 5] [--threshold 0]

For every click time (seconds) the first instant after which both channels stay at or below --threshold (absolute value, default exactly 0) for --run-ms is printed, as seconds after the click
(searched up to --within seconds), with the amplitude of the last sample above the threshold in dBFS. Used to read when a source effect switches its output off after a click (the chorus tail
is cut to exact zero a fixed time after the sweep stops). Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("wav")
    ap.add_argument("times")
    ap.add_argument("--within", type=float, default=1.0)
    ap.add_argument("--run-ms", type=float, default=5.0)
    ap.add_argument("--threshold", type=float, default=0.0)
    a = ap.parse_args()
    try:
        rate, x = wavfile.read(a.wav)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    m = np.max(np.abs(x), axis=1) if x.ndim == 2 else np.abs(x)
    run = int(a.run_ms * 0.001 * rate)
    out = []
    for t in [float(v) for v in a.times.split(",")]:
        s = int(t * rate)
        seg = m[s:s + int(a.within * rate)]
        above = np.nonzero(seg > a.threshold)[0]
        last = None
        for k in above[::-1]:
            # the last sample above the threshold that is followed by a run of silence
            if k + run < len(seg) and np.all(seg[k + 1:k + 1 + run] <= a.threshold):
                last = k
                break
        if last is None:
            out.append("   -     ")
        else:
            out.append(f"{(last + 1) / rate:.4f} ({20 * np.log10(seg[last] + 1e-30):.0f} dB)")
    print("  ".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
