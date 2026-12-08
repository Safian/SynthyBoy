#!/usr/bin/env python3
# SynthyBoy - table of the decay of the tail after the last note of probe captures, source against ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-tail-table.py DIR [--ref-sub ref] [--ours-sub rep-high] [--release S] [--match REGEX] [--drops 10,20,30] [--band LO,HI]

For every NAME.wav that exists in DIR/<ref-sub> and DIR/<ours-sub> (the layout of scripts/serum-fx-probe.py rescore) the level of the tail
(mean of the two channels, 50 ms energy windows, dB) is taken at the last note-off (--release, default 2.2 s) and the time it takes the
tail to fall by each of the --drops values (dB below the level at the release) is printed for the source and for ours (seconds, "-" when
the capture ends first), then the ratio ours / source of the 30 dB time. Exit 0 / 1.
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def load(path):
    rate, data = wavfile.read(path)
    data = data.astype(np.float64)
    if data.dtype.kind == "i" or np.abs(data).max() > 8.0:
        data = data / 32768.0
    if data.ndim == 1:
        data = data[:, None]
    return rate, data


def envelope_db(data, rate, win_s=0.05):
    n = int(rate * win_s)
    frames = len(data) // n
    mono = data[: frames * n].mean(axis=1) if data.shape[1] > 1 else data[: frames * n, 0]
    energy = (mono.reshape(frames, n) ** 2).mean(axis=1)
    return 10.0 * np.log10(energy + 1e-20), win_s


def fall_times(env, win, release, drops):
    # reference level: mean of the 0.2 s before the release; the tail starts at the release
    start = int(release / win)
    base = env[max(0, start - 4):start].mean()
    out = []
    smooth = np.convolve(env, np.ones(5) / 5.0, mode="same")
    for drop in drops:
        below = np.nonzero(smooth[start:] < base - drop)[0]
        out.append((below[0] * win) if len(below) else None)
    return base, out


def fmt(value):
    return "  -  " if value is None else f"{value:5.2f}"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dir")
    ap.add_argument("--ref-sub", default="ref")
    ap.add_argument("--ours-sub", default="rep-high")
    ap.add_argument("--release", type=float, default=2.2)
    ap.add_argument("--match", default=".*")
    ap.add_argument("--drops", default="10,20,30")
    ap.add_argument("--band", help="LO,HI Hz band-pass applied to both captures before the envelope")
    args = ap.parse_args()
    root = Path(args.dir)
    drops = [float(x) for x in args.drops.split(",")]
    sos = None
    if args.band:
        from scipy.signal import butter
        lo, hi = [float(v) for v in args.band.split(",")]
        sos = (lo, hi, butter)
    names = sorted(p.stem for p in (root / args.ref_sub).glob("*.wav") if re.search(args.match, p.stem) and (root / args.ours_sub / p.name).is_file())
    if not names:
        print("no probe in both directories", file=sys.stderr)
        return 1
    print("name".ljust(14) + "".join(f" src{int(d):>2}" for d in drops) + "".join(f" our{int(d):>2}" for d in drops) + "  ratio30")
    for name in names:
        rate, ref = load(root / args.ref_sub / f"{name}.wav")
        _, ours = load(root / args.ours_sub / f"{name}.wav")
        if sos is not None:
            from scipy.signal import sosfilt
            filt = sos[2](4, [sos[0], sos[1]], btype="bandpass", fs=rate, output="sos")
            ref = sosfilt(filt, ref, axis=0)
            ours = sosfilt(filt, ours, axis=0)
        er, win = envelope_db(ref, rate)
        eo, _ = envelope_db(ours, rate)
        _, fr = fall_times(er, win, args.release, drops)
        _, fo = fall_times(eo, win, args.release, drops)
        ratio = (fo[-1] / fr[-1]) if fr[-1] and fo[-1] else None
        print(name.ljust(14) + "".join(" " + fmt(v) for v in fr) + "".join(" " + fmt(v) for v in fo) + ("   -  " if ratio is None else f"  {ratio:5.2f}"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
