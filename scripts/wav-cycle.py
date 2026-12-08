#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the average waveform cycle of a pitched WAV window, one line per phase bin, for several WAVs side by side.

Usage: scripts/wav-cycle.py WAV [WAV...] --f0 HZ [--start SEC] [--length SEC] [--bins N] [--channel mid|left|right]
  The window is folded onto one cycle of F0 (F0 is refined per file by a search within +-3 percent) and averaged; bin 0 is the zero phase of the fundamental.
  Prints the mean per bin and the amplitude of the first six harmonics per file; with --table the best matching frames of a wavetable WAV (frame length --frame-len). Exit 1 when a file is missing.
"""
import argparse
import sys
from pathlib import Path

import numpy as np
import soundfile as sf


def load(path: Path, channel: str):
    x, sr = sf.read(path)
    if x.ndim == 1:
        return x, sr
    return {"mid": 0.5 * (x[:, 0] + x[:, 1]), "left": x[:, 0], "right": x[:, 1]}[channel], sr


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wavs", type=Path, nargs="+")
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--start", type=float, default=0.15)
    ap.add_argument("--length", type=float, default=0.30)
    ap.add_argument("--bins", type=int, default=32)
    ap.add_argument("--channel", default="mid", choices=["mid", "left", "right"])
    ap.add_argument("--table", type=Path, default=None, help="a wavetable WAV: print the best matching frames of each cycle")
    ap.add_argument("--frame-len", type=int, default=2048)
    ap.add_argument("--frames", default="", help="comma list of table frames whose correlation is printed as well")
    a = ap.parse_args()
    cols = []
    for w in a.wavs:
        if not w.is_file():
            print(f"missing {w}", file=sys.stderr)
            return 1
        x, sr = load(w, a.channel)
        seg = x[int(a.start * sr):int((a.start + a.length) * sr)]
        t = np.arange(len(seg)) / sr
        best, bf = -1.0, a.f0
        for f in np.linspace(a.f0 * 0.97, a.f0 * 1.03, 601):
            v = abs(np.sum(seg * np.exp(-2j * np.pi * f * t)))
            if v > best:
                best, bf = v, f
        z = np.sum(seg * np.exp(-2j * np.pi * bf * t))
        ph = (bf * t + np.angle(z) / (2 * np.pi)) % 1.0
        idx = np.minimum((ph * a.bins).astype(int), a.bins - 1)
        cyc = np.array([seg[idx == b].mean() if np.any(idx == b) else 0.0 for b in range(a.bins)])
        harm = [abs(np.sum(seg * np.exp(-2j * np.pi * k * bf * t))) * 2 / len(seg) for k in range(1, 7)]
        cols.append((w.name, bf, cyc, harm))
    print("f0  " + "  ".join(f"{c[1]:9.3f}" for c in cols))
    for b in range(a.bins):
        print(f"{b:3d} " + "  ".join(f"{c[2][b]:9.5f}" for c in cols))
    print("harm " + " | ".join(" ".join(f"{h:.4f}" for h in c[3]) for c in cols))
    if a.table is not None:
        tab, _ = sf.read(a.table)
        tab = tab if tab.ndim == 1 else tab[:, 0]
        frames = tab[: len(tab) // a.frame_len * a.frame_len].reshape(-1, a.frame_len)
        res = np.stack([frames[:, (np.arange(a.bins) * a.frame_len) // a.bins]], axis=0)[0]
        res = res - res.mean(axis=1, keepdims=True)
        for name, _, cyc, _ in cols:
            c = cyc - cyc.mean()
            best = []
            for fi in range(res.shape[0]):
                r = res[fi]
                if np.linalg.norm(r) < 1e-9:
                    continue
                cc = max(float(np.dot(c, np.roll(r, s)) / (np.linalg.norm(c) * np.linalg.norm(r) + 1e-30)) for s in range(a.bins))
                best.append((cc, fi))
            best.sort(key=lambda t: -t[0])
            print(f"{name}: best table frames " + ", ".join(f"{fi} ({cc:.3f})" for cc, fi in best[:4]))
            if a.frames:
                byframe = {fi: cc for cc, fi in best}
                print(f"{name}: frames " + ", ".join(f"{int(f)} ({byframe.get(int(f), float('nan')):.3f})" for f in a.frames.split(",")))
    if len(cols) == 2:
        c0, c1 = cols[0][2] - cols[0][2].mean(), cols[1][2] - cols[1][2].mean()
        corr = [float(np.dot(c0, np.roll(c1, s)) / (np.linalg.norm(c0) * np.linalg.norm(c1) + 1e-30)) for s in range(a.bins)]
        s = int(np.argmax(corr))
        print(f"best circular correlation {corr[s]:.3f} at a shift of {s} of {a.bins} bins ({s / a.bins * 360.0:.1f} degrees), rms ratio {np.linalg.norm(c1) / (np.linalg.norm(c0) + 1e-30):.3f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
