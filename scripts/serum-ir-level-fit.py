#!/usr/bin/env python3
# SynthyBoy - which statistic of an impulse response file explains the level difference of a convolution (ours with the peak normalised law against the source).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-level-fit.py TABLE.txt [--rate HZ] [--top N]

TABLE.txt: lines of the output of scripts/serum-conv-file-scan.sh (`fNN Factory/.../File.flac fNN spec S env E level L s/m M`; the level is ours minus the source, dB).
For every candidate statistic S of the files (peak, true peak, RMS, energy, mean absolute value, of the file, of the file resampled to HZ, per channel, of the mid signal, of the first milliseconds, ...)
the model  level = a + c [file is resampled] + b * 20 log10 (S / peak)  is fitted by least squares over the files, and the candidates are printed by the rms of the residual (dB), best first, with a and b.
A law whose slope b is close to 1 and whose residual is far below the spread of the level is the normalisation of the source. Files are looked up under SERUM_ROOT/Impulses. Exit 0 / 1."""
import argparse
import math
import os
import sys
from fractions import Fraction

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly


def db(x):
    return 20.0 * math.log10(max(float(x), 1e-30))


def candidates(x, rate, host):
    """x: frames x channels float array. Returns {name: value} of statistics (linear amplitude units)."""
    out = {}
    ch = x.shape[1]
    mid = x.mean(axis=1)
    both = x.reshape(-1)

    def add(prefix, sig, per_channel):
        out[prefix + "peak"] = np.max(np.abs(sig))
        out[prefix + "rms"] = math.sqrt(np.mean(sig ** 2))
        out[prefix + "energy"] = math.sqrt(np.sum(sig ** 2))
        out[prefix + "l1"] = np.mean(np.abs(sig))
        out[prefix + "l1sum"] = np.sum(np.abs(sig))
        if per_channel is not None:
            out[prefix + "peakL"] = np.max(np.abs(per_channel[:, 0]))
            out[prefix + "peakR"] = np.max(np.abs(per_channel[:, -1]))
            out[prefix + "rmsL"] = math.sqrt(np.mean(per_channel[:, 0] ** 2))
            out[prefix + "rmsR"] = math.sqrt(np.mean(per_channel[:, -1] ** 2))
            out[prefix + "energyL"] = math.sqrt(np.sum(per_channel[:, 0] ** 2))
            out[prefix + "energyR"] = math.sqrt(np.sum(per_channel[:, -1] ** 2))
    add("file ", both, x)
    add("file mid ", mid, None)
    if rate != host:
        f = Fraction(host, int(rate)).limit_denominator(1000)
        y = np.stack([resample_poly(x[:, c], f.numerator, f.denominator) for c in range(ch)], axis=1)
        add("host ", y.reshape(-1), y)
        add("host mid ", y.mean(axis=1), None)
    else:
        y = x
    for tag, sig in (("file", x), ("host", y)):
        up = np.stack([resample_poly(sig[:, c], 8, 1) for c in range(ch)], axis=1)
        out[tag + " truepeak"] = np.max(np.abs(up))
    r = host if rate != host else rate
    for ms in (5, 10, 20, 50, 100, 250, 500):
        n = int(ms * 1e-3 * r)
        seg = y[:n]
        out[f"host first {ms} ms energy"] = math.sqrt(np.sum(seg ** 2))
        out[f"host first {ms} ms rms"] = math.sqrt(np.mean(seg ** 2))
    nfft = 1 << int(math.ceil(math.log2(len(y) * 2)))
    spec = np.abs(np.fft.rfft(y, nfft, axis=0)) / math.sqrt(nfft / 2.0)
    freq = np.fft.rfftfreq(nfft, 1.0 / r)
    out["host spec max"] = np.max(spec)
    out["host spec max mid"] = np.max(np.abs(np.fft.rfft(y.mean(axis=1), nfft)) / math.sqrt(nfft / 2.0))
    out["host dc sum"] = np.max(np.abs(y.sum(axis=0))) + 1e-9
    for lo, hi in ((20, 200), (200, 2000), (2000, 8000), (8000, 20000), (100, 5000), (20, 20000)):
        sel = (freq >= lo) & (freq < hi)
        out[f"host band {lo}-{hi} rms"] = math.sqrt(np.mean(spec[sel] ** 2))
        out[f"host band {lo}-{hi} max"] = np.max(spec[sel])
    for n in (1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072, 262144):
        out[f"file first {n} frames peak"] = np.max(np.abs(x[:n]))
        out[f"file first {n} frames rms"] = math.sqrt(np.mean(x[:n] ** 2))
        out[f"file last {n} frames peak"] = np.max(np.abs(x[-n:]))
    out["file peak position"] = float(np.argmax(np.max(np.abs(x), axis=1)) + 1)
    out["frames"] = float(len(x))
    out["sqrt frames"] = math.sqrt(len(x))
    out["host max |sum of 8|"] = np.max(np.abs(np.convolve(y.mean(axis=1), np.ones(8) / 8.0)))
    return out


def main():
    ap = argparse.ArgumentParser(usage=__doc__.split("\n\n")[0].replace("Usage: ", ""), description=__doc__.split("\n")[0])
    ap.add_argument("table")
    ap.add_argument("--rate", type=int, default=48000)
    ap.add_argument("--top", type=int, default=15)
    args = ap.parse_args()
    root = os.environ.get("SERUM_ROOT", "")
    rows = []
    for line in open(args.table):
        p = line.split()
        if "level" not in p:
            continue
        lvl = float(p[p.index("level") + 1])
        name = " ".join(p[1:p.index(p[0], 1)]) if p[0] in p[1:] else p[1]
        rows.append((name, lvl))
    stats = {}
    for name, lvl in rows:
        path = os.path.join(root, "Impulses", name)
        x, rate = sf.read(path, always_2d=True)
        stats[name] = (candidates(x, rate, args.rate), x.shape[1], rate, len(x))
    levels = np.array([lvl for _, lvl in rows])
    print(f"{len(rows)} files; level (ours - source) mean {levels.mean():+.3f} sd {levels.std():.3f} min {levels.min():+.2f} max {levels.max():+.2f}")
    results = []
    names = list(next(iter(stats.values()))[0].keys())
    for cname in names:
        if any(cname not in stats[n][0] for n, _ in rows):
            continue
        px = np.array([db(stats[n][0][cname]) - db(stats[n][0].get("file peak", 1.0)) for n, _ in rows])
        if px.std() < 1e-9:
            continue
        resampled = np.array([1.0 if stats[n][2] != args.rate else 0.0 for n, _ in rows])
        a_mat = np.stack([np.ones_like(px), resampled, px], axis=1)   # the files that are resampled to the host rate get their own constant
        coef, *_ = np.linalg.lstsq(a_mat, levels, rcond=None)
        res = levels - a_mat @ coef
        results.append((math.sqrt(np.mean(res ** 2)), cname, coef[0], coef[2], coef[1]))
    results.sort()
    for r, cname, a, b, c in results[: args.top]:
        print(f"{cname:34s} residual {r:.3f} dB  a {a:+.3f}  b {b:+.3f}  resampled files {c:+.3f}")
    print("per file:")
    for (name, lvl) in rows:
        c, ch, rate, frames = stats[name]
        print(f"  {name:55s} level {lvl:+.2f}  {ch}ch {rate} Hz {frames} fr  peak {db(c['file peak']):+.1f} dBFS  rms {db(c['file rms']):+.1f}  true/sample peak {db(c['file truepeak']) - db(c['file peak']):+.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
