#!/usr/bin/env python3
# SynthyBoy - measure integer echo timing and a loop filter from isolated pulse captures.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit the first echo against bypass and the second against the first echo on the same timeline."""
import argparse
import json

import numpy as np
from scipy.io import wavfile


def fit_echo(source, wet, frames, nominal, radius):
    best = None
    target = wet[frames]
    norm = np.linalg.norm(target)
    if norm == 0:
        raise ValueError("the echo window is silent")
    for lag in range(nominal - radius, nominal + radius + 1):
        inputs = [source[frames - lag - tap] for tap in range(3)]
        history = [wet[frames - tap] for tap in (1, 2)]
        design = np.column_stack(inputs + history)
        coeff, _, rank, _ = np.linalg.lstsq(design, target, rcond=None)
        if rank != design.shape[1]:
            continue
        error = float(np.linalg.norm(design @ coeff - target) / norm)
        if best is None or error < best["relative_rms"]:
            best = dict(delay_frames=lag, relative_rms=error,
                        numerator=coeff[:3].tolist(), denominator=[1.0, *(-coeff[3:]).tolist()])
    if best is None:
        raise ValueError("pulse window has insufficient independent samples")
    return best


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bypass", help="floating-point WAV with the delay bypassed")
    parser.add_argument("wet", help="fully wet WAV with feedback and isolated echoes")
    parser.add_argument("--window", nargs=2, type=int, required=True, metavar=("START", "END"),
                        help="frame window around the original pulse, including filter decay")
    parser.add_argument("--period", type=int, required=True, help="nominal echo interval in frames")
    parser.add_argument("--radius", type=int, default=8, help="search on each side of the nominal interval")
    parser.add_argument("--channel", type=int, default=0, help="zero-based channel index")
    args = parser.parse_args()
    rate, dry = wavfile.read(args.bypass)
    wet_rate, wet = wavfile.read(args.wet)
    if dry.shape != wet.shape or rate != wet_rate or dry.dtype.kind != 'f' or wet.dtype.kind != 'f':
        parser.error("use floating-point WAVs with matching rates, dimensions and duration")
    dry, wet = (a.reshape(len(a), -1) for a in (dry, wet))
    start, end = args.window
    if not (0 <= args.channel < dry.shape[1] and 0 <= args.radius < args.period
            and args.radius + 2 <= start < end and end + 2 * args.period <= len(dry)):
        parser.error("channel, interval or echo window out of range")
    dry, wet = (a[:, args.channel].astype(float) for a in (dry, wet))
    frames = np.arange(start, end)
    try:
        first = fit_echo(dry, wet, frames + args.period, args.period, args.radius)
        second = fit_echo(wet, wet, frames + 2 * args.period, args.period, args.radius)
    except ValueError as exc:
        parser.error(str(exc))
    print(json.dumps(dict(sample_rate=rate, first=first, repeat=second), indent=2))


if __name__ == "__main__":
    main()
