#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the strongest spectral peaks of WAV files at given times.

Usage: scripts/serum-f0-track.py WAV... [--times 5,25,60,150,350] [--start-ms 100] [--window 4096] [--peaks 3]
  Times are milliseconds after --start-ms (the preroll of the parity renders is 100 ms). Mono mix of the channels, Hann window. One line per file and time.
"""
import argparse
import sys
import struct
from pathlib import Path

import numpy as np


def load(path: Path) -> tuple[np.ndarray, int]:
    """Mono mix of a RIFF WAV (PCM16, PCM32 or float32)."""
    data = path.read_bytes()
    pos, tag, ch, sr, bits, raw = 12, 1, 2, 48000, 16, b""
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            tag, ch, sr, _, _, bits = struct.unpack("<HHIIHH", body[:16])
        elif cid == b"data":
            raw = body
            break
        pos += 8 + size + (size & 1)
    if tag == 3 and bits == 32:
        x = np.frombuffer(raw, dtype=np.float32)
    elif bits == 16:
        x = np.frombuffer(raw, dtype=np.int16) / 32768.0
    elif bits == 32:
        x = np.frombuffer(raw, dtype=np.int32) / 2147483648.0
    else:
        raise SystemExit(f"unsupported WAV format {tag}/{bits} in {path}")
    return x.reshape(-1, ch).mean(axis=1), sr


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wav", nargs="+", type=Path)
    ap.add_argument("--times", default="5,25,60,150,350")
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--window", type=int, default=4096)
    ap.add_argument("--peaks", type=int, default=3)
    a = ap.parse_args()
    for p in a.wav:
        try:
            y, sr = load(p)
        except Exception as e:  # float WAV is not readable by the wave module
            print(f"{p}: {e}", file=sys.stderr)
            return 1
        for t in (float(v) for v in a.times.split(",")):
            i0 = int((a.start_ms + t) * sr / 1000.0)
            seg = y[i0:i0 + a.window] * np.hanning(a.window)
            mag = np.abs(np.fft.rfft(seg, n=a.window))
            top = np.argsort(mag[1:])[::-1][:a.peaks] + 1
            print(f"{p.parent.name}/{p.name} t={t:6.1f}ms " + ", ".join(f"{k * sr / a.window:.1f}Hz({20 * np.log10(mag[k] / (a.window / 2) + 1e-12):+.1f})" for k in top))
    return 0


if __name__ == "__main__":
    sys.exit(main())
