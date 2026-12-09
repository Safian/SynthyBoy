#!/usr/bin/env python3
# SynthyBoy - the Wet a source effect applies per note, read from the level of a live capture against static captures at known Wet.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-note-wet.py LIVE.wav --windows A:B,C:D,... --map W1=FILE1.wav,W2=FILE2.wav,... [--dry DRY.wav] [--band LO:HI]

Per window (seconds) the rms level of LIVE.wav (mid = (L + R) / 2) is read and the effective Wet is the point where the level of the static captures (the --map files, Wet in the unit of the
file names, all captured with the same notes) at that window crosses it, interpolated linearly in dB between neighbouring maps. --dry adds the level of the effect-off capture. Prints per window: the level
of live, of every static capture and the effective Wet. --band restricts all levels to a zero-phase band (Hz) so that a stage level of the high band can be read. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt


def load(path, band):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    m = x.mean(axis=1) if x.ndim == 2 else x
    if band:
        lo, hi = band
        m = sosfiltfilt(butter(4, [lo, hi], btype="band", fs=rate, output="sos"), m)
    return rate, m


def level(rate, m, a, b):
    seg = m[int(a * rate):int(b * rate)]
    return 20 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("live")
    ap.add_argument("--windows", required=True)
    ap.add_argument("--map", required=True)
    ap.add_argument("--dry")
    ap.add_argument("--band")
    a = ap.parse_args()
    band = tuple(float(v) for v in a.band.split(":")) if a.band else None
    try:
        rate, live = load(a.live, band)
        maps = sorted((float(kv.split("=")[0]), load(kv.split("=", 1)[1], band)[1]) for kv in a.map.split(","))
        dry = load(a.dry, band)[1] if a.dry else None
    except (OSError, ValueError, IndexError) as e:
        print(e, file=sys.stderr)
        return 1
    for w in a.windows.split(","):
        t0, t1 = (float(v) for v in w.split(":"))
        lv = level(rate, live, t0, t1)
        curve = [(wet, level(rate, m, t0, t1)) for wet, m in maps]
        est = None
        for (w0, l0), (w1, l1) in zip(curve, curve[1:]):
            if min(l0, l1) <= lv <= max(l0, l1) and l0 != l1:
                est = w0 + (w1 - w0) * (lv - l0) / (l1 - l0)
                break
        print("window %5.2f-%5.2f  live %+7.2f dB  dry %s  static %s  effective Wet %s" % (
            t0, t1, lv, "%+7.2f" % level(rate, dry, t0, t1) if dry is not None else "n/a",
            " ".join("%g:%+.2f" % (wet, l) for wet, l in curve), "%.1f" % est if est is not None else "out of range"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
