#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit the phase-distortion depth of a sine carrier modulated by a sine of the same frequency: y = sin (2 pi (p + K sin (2 pi p + phi))).

Usage: scripts/serum-pd-fit.py WAV [WAV ...] --f0 HZ [--harmonics 12] [--start 0.3] [--length 0.6] [--kmax 8] [--channel mid|left|right] [--model pd|fm]
  The capture is a held note (one voice, FX off): a sine table with kPD_* from a sine of the same pitch. The amplitudes of the first --harmonics harmonics (dB re the
  strongest) are compared with the model over a grid of the depth K (cycles of carrier phase) and the modulator phase phi; the best pair is refined once and printed per file:
  `K phi rms_db`. --model fm: y = sin (2 pi p + beta sin (2 pi p + phi)) (K is then the index beta in radians divided by 2 pi). Exit 0; 1 on a missing file.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

_spec = importlib.util.spec_from_file_location("serum_wave_phase_map", Path(__file__).resolve().parent / "serum-wave-phase-map.py")
_pm = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_pm)

N = 2048


def model_amps(K, phi, nh, kind):
    p = np.arange(N) / N
    m = np.sin(2 * np.pi * p + phi)
    y = np.sin(2 * np.pi * (p + K * m)) if kind == "pd" else np.sin(2 * np.pi * p + 2 * np.pi * K * m)
    return np.abs(np.fft.rfft(y))[1:nh + 1] / (N / 2)


def error(meas, K, phi, nh, kind):
    mod = model_amps(K, phi, nh, kind)
    top = max(meas.max(), 1e-9)
    a = 20 * np.log10(np.maximum(meas, 1e-5 * top) / top)
    b = 20 * np.log10(np.maximum(mod, 1e-5 * top) / top)
    return float(np.sqrt(np.mean((a - b) ** 2)))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wavs", nargs="+", type=Path)
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--harmonics", type=int, default=12)
    ap.add_argument("--start", type=float, default=0.3)
    ap.add_argument("--length", type=float, default=0.6)
    ap.add_argument("--kmax", type=float, default=8.0)
    ap.add_argument("--channel", default="mid", choices=["mid", "left", "right"])
    ap.add_argument("--model", default="pd", choices=["pd", "fm"])
    a = ap.parse_args()
    for w in a.wavs:
        if not w.exists():
            print(f"missing {w}", file=sys.stderr)
            return 1
        cyc, _ = _pm.cycle(w, a.f0, a.start, a.length, N, a.channel)
        meas = np.abs(np.fft.rfft(cyc))[1:a.harmonics + 1] / (N / 2)
        best = (1e9, 0.0, 0.0)
        for K in np.arange(0.0, a.kmax, 0.01):
            for phi in np.arange(0.0, 2 * np.pi, 0.1):
                e = error(meas, K, phi, a.harmonics, a.model)
                if e < best[0]:
                    best = (e, K, phi)
        e0, K0, p0 = best
        for K in np.arange(K0 - 0.012, K0 + 0.012, 0.001):
            for phi in np.arange(p0 - 0.1, p0 + 0.1, 0.01):
                e = error(meas, K, phi, a.harmonics, a.model)
                if e < best[0]:
                    best = (e, K, phi)
        print(f"{w.parent.name} {w.name}: K {best[1]:.3f} phi {best[2] / (2 * np.pi):.3f} cycles rms {best[0]:.2f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
