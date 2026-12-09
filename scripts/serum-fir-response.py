#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Magnitude (dB), phase delay (samples) and step response of a FIR tap array of a C++ header.

Usage: scripts/serum-fir-response.py HEADER ARRAY [--rate 48000] [--step N]
  ARRAY is the name of a `constexpr float NAME[] = { ... };` of HEADER. Prints the magnitude and the phase delay at 1 kHz steps up to the Nyquist frequency and, with --step N,
  the first N samples of the step response. Exit 0 / 1.
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np


def taps(path: Path, name: str) -> np.ndarray:
    text = path.read_text()
    m = re.search(r"\b" + re.escape(name) + r"\[\]\s*=\s*\{([^}]*)\}", text)
    if not m:
        raise SystemExit(f"array {name} not found in {path}")
    return np.array([float(v) for v in re.findall(r"[-+]?\d*\.\d+(?:[eE][-+]?\d+)?f?", m.group(1).replace("f", ""))])


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("header", type=Path)
    ap.add_argument("array")
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--step", type=int, default=0)
    a = ap.parse_args()
    h = taps(a.header, a.array)
    print(f"{len(h)} taps, dc gain {h.sum():.6f}")
    for f in np.arange(0, a.rate / 2 + 1, 1000.0):
        w = 2 * np.pi * f / a.rate
        z = np.sum(h * np.exp(-1j * w * np.arange(len(h))))
        delay = -np.angle(z) / w if w > 0 else float("nan")
        print(f"  {f / 1000:5.1f} kHz  {20 * np.log10(max(abs(z), 1e-12)):7.2f} dB  delay {delay:7.3f} samples")
    if a.step:
        print("step: " + " ".join(f"{v:.4f}" for v in np.cumsum(h)[:a.step]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
