#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Harmonics of a unit's output against the level of a rising sine: DRY (unit at Wet 0) and WET (same render at the settings) captures of a sine whose level ramps up.

Usage: scripts/serum-sine-harmonics.py DRY.wav WET.wav --f0 110.001 [--cycles 4] [--harmonics 10] [--start 0.1] [--end 0] [--min-amp 0.002] [--csv FILE] [--channel M|L|R]
  Windows of --cycles whole cycles of f0 walk through the capture. In each window the dry capture gives the input amplitude A and phase phi (x = A cos(w t + phi)),
  the wet capture the complex harmonic coefficients c_k (y = sum Re[c_k e^{i k w t}]). c'_k = c_k e^{-i k phi} is real for a memoryless unit: Re c'_k is the k-th cosine coefficient
  of f(A cos theta). A latency or a filter in the unit turns c'_1 by the angle rho of the small signal windows (0.02 < A < 0.1, median): c'_k is rotated back by k rho and the
  residual quadrature part Im c'_k is reported (`quad`). CSV rows: `t,A,k,re,im` (re, im in units of the output; k = 1 .. N). Prints one summary line per file pair:
  --amp A: the wet capture is a constant level sine of amplitude A (the dry capture, any level, only gives the input phase); the small-signal gain, the rotation rho in samples and the largest |Im c'_k| over |c'_1|. Exit 0; 1 on a bad file."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def load(path, channel):
    rate, a = wavfile.read(path)
    a = a.astype(np.float64) / (float(np.iinfo(a.dtype).max + 1) if a.dtype.kind == "i" else 1.0)
    a = a.reshape(-1, 1) if a.ndim == 1 else a
    return rate, (a[:, 0] if channel == "L" else a[:, -1] if channel == "R" else a.mean(axis=1))


def coeffs(seg, w, nh):
    """Least squares complex coefficients c_k = a_k - i b_k of sum_k a_k cos(k w t) + b_k sin(k w t) (and a DC term)."""
    t = np.arange(len(seg))
    cols = [np.ones(len(seg))]
    for k in range(1, nh + 1):
        cols += [np.cos(k * w * t), np.sin(k * w * t)]
    sol, *_ = np.linalg.lstsq(np.stack(cols, axis=1), seg, rcond=None)
    return sol[1::2] - 1j * sol[2::2]


def analyse(dry_path, wet_path, f0, cycles, nh, start, end, min_amp, channel, amp=0.0):
    rate, dry = load(dry_path, channel)
    rate2, wet = load(wet_path, channel)
    if rate != rate2:
        raise SystemExit("sample rates differ")
    n = min(len(dry), len(wet))
    w = 2 * np.pi * f0 / rate
    win = int(round(cycles * rate / f0))
    stop = n if end <= 0 else min(n, int(end * rate))
    rows = []
    pos = int(start * rate)
    while pos + win <= stop:
        d = coeffs(dry[pos:pos + win], w, 1)[0]
        A, phi = (amp if amp > 0 else abs(d)), np.angle(d)
        if A >= min_amp:
            c = coeffs(wet[pos:pos + win], w, nh)
            c = c * np.exp(-1j * np.arange(1, nh + 1) * phi)
            rows.append((pos / rate, A, c))
        pos += win
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--cycles", type=int, default=4)
    ap.add_argument("--harmonics", type=int, default=10)
    ap.add_argument("--start", type=float, default=0.1)
    ap.add_argument("--end", type=float, default=0.0)
    ap.add_argument("--min-amp", type=float, default=0.002)
    ap.add_argument("--csv", default="")
    ap.add_argument("--channel", default="M")
    ap.add_argument("--rho-deg", type=float, default=None, help="rotation (degrees of the fundamental) to remove instead of the small signal estimate: needed when the capture has no small signal windows (a constant level)")
    ap.add_argument("--amp", type=float, default=0.0, help="input amplitude of every window (a constant level capture: the dry capture then only gives the phase of the input; it must start the same note)")
    ap.add_argument("--every", type=int, default=0, help="with --angles: print every N-th window (default: about 24 windows)")
    ap.add_argument("--angles", action="store_true", help="print A, the gain and the angle (degrees) of c1 per window instead of the summary")
    a = ap.parse_args()
    try:
        rows = analyse(a.dry, a.wet, a.f0, a.cycles, a.harmonics, a.start, a.end, a.min_amp, a.channel, a.amp)
    except Exception as e:  # noqa: BLE001
        print(f"cannot analyse {a.dry} / {a.wet}: {e}", file=sys.stderr)
        return 1
    if a.angles:
        for t, A, c in rows[:: a.every if a.every > 0 else max(1, len(rows) // 24)]:
            print(f"t={t:.3f} A={A:.4f} gain={abs(c[0]) / A:.4f} ang={np.degrees(np.angle(c[0])):+.2f}")
        return 0
    small = [r for r in rows if 0.02 < r[1] < 0.1]
    rho = float(np.deg2rad(a.rho_deg)) if a.rho_deg is not None else float(np.median([np.angle(r[2][0]) for r in small])) if small else 0.0
    gain = float(np.median([abs(r[2][0]) / r[1] for r in small])) if small else float("nan")
    out = []
    worst = 0.0
    for t, A, c in rows:
        c = c * np.exp(-1j * np.arange(1, a.harmonics + 1) * rho)
        worst = max(worst, float(np.max(np.abs(c.imag)) / max(abs(c[0]), 1e-9)) if A > 0.05 else 0.0)
        for k in range(a.harmonics):
            out.append(f"{t:.4f},{A:.6f},{k + 1},{c[k].real:.6f},{c[k].imag:.6f}")
    if a.csv:
        with open(a.csv, "w") as fh:
            fh.write("t,A,k,re,im\n" + "\n".join(out) + "\n")
    print(f"{a.wet.split('/')[-1]}: windows={len(rows)} small-signal gain={gain:.4f} ({20 * np.log10(gain):+.2f} dB) rho={rho / (2 * np.pi * a.f0) * 48000:.2f} samples worst quad/fund (A>0.05)={worst:.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
