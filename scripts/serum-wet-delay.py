#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Delay of the wet branch of a voice filter against its dry branch, reference and native, per filter type.

Usage: scripts/serum-wet-delay.py CASE OUT_DIR --types MgL12,MgL18,... --knob 0.9 [--reso 0] [--source osc1] [--notes NOTES] [--duration 2] [--from 0.3] [--to 1.0] [--cache DIR]
  For every type the case is rendered with one oscillator through VoiceFilter0 at Wet 0 and Wet 100 (scripts/serum-variants.py, other filter and modulation off). The sub-sample delay of the
  Wet 100 capture against the Wet 0 capture (FFT cross-correlation of the mean channel, parabola through the peak; positive: wet later) is printed for the reference and for the native engine
  and their difference (native - reference, in samples). Use a knob where the filter is transparent for the source (low-pass: high knob; high-pass: low knob). Exit 0 / 1.
"""
import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def mono(path, t0, t1):
    rate, data = wavfile.read(path)
    x = data.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    return x[int(t0 * rate):int(t1 * rate)]


def lag(a, b):
    """Samples by which b is later than a."""
    n = 1 << int(np.ceil(np.log2(len(a) + len(b))))
    c = np.fft.irfft(np.conj(np.fft.rfft(a, n)) * np.fft.rfft(b, n), n)
    c = np.concatenate((c[-8:], c[:9]))
    i = int(np.argmax(c))
    d = 0.0
    if 0 < i < len(c) - 1:
        y0, y1, y2 = c[i - 1], c[i], c[i + 1]
        den = y0 - 2.0 * y1 + y2
        d = 0.5 * (y0 - y2) / den if den != 0.0 else 0.0
    return i - 8 + d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("case")
    ap.add_argument("out", type=Path)
    ap.add_argument("--types", required=True)
    ap.add_argument("--knob", type=float, required=True)
    ap.add_argument("--reso", type=float, default=0.0)
    ap.add_argument("--source", default="osc1")
    ap.add_argument("--notes", default="60:100:0.1:1.5")
    ap.add_argument("--duration", type=float, default=2.0)
    ap.add_argument("--from", dest="t0", type=float, default=0.3)
    ap.add_argument("--to", dest="t1", type=float, default=1.0)
    ap.add_argument("--cache", type=Path)
    a = ap.parse_args()
    types = [t for t in a.types.split(",") if t]
    base = (f"only:{a.source};nofilter1;nomod;set:Env0.kParamDecay=0;set:Env0.kParamSustain=1.0;"
            f"set:VoiceFilter0.kParamEnable=1;set:VoiceFilter0.kParamReso={a.reso};set:VoiceFilter0.kParamFreq={a.knob}")
    variants = [f'{t}_w{w}={base};set:VoiceFilter0.kParamType="{t}";set:VoiceFilter0.kParamWet={w}' for t in types for w in (0, 100)]
    cmd = [sys.executable, str(Path(__file__).with_name("serum-variants.py")), a.case, str(a.out), "--notes", a.notes, "--duration", str(a.duration)]
    if a.cache:
        cmd += ["--cache", str(a.cache)]
    r = subprocess.run(cmd + variants, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-2000:], r.stderr[-2000:])
        return 1
    print(f"{'type':14s} {'ref':>8s} {'native':>8s} {'native-ref':>10s}")
    for t in types:
        out = []
        for name in ("reference", "native"):
            d = a.out / "run"
            out.append(lag(mono(d / f"{t}_w0" / f"{name}.wav", a.t0, a.t1), mono(d / f"{t}_w100" / f"{name}.wav", a.t0, a.t1)))
        print(f"{t:14s} {out[0]:8.2f} {out[1]:8.2f} {out[1] - out[0]:10.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
