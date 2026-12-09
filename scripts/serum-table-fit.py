#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Express the steady cycle of a captured single-oscillator note as a weighted sum of the frames of a wavetable.

Usage: scripts/serum-table-fit.py CAPTURE.wav TABLE.wav --f0 HZ --start SEC [--length SEC] [--harmonics N] [--frame-size 2048]
                                  [--channel 0|1|m] [--frames J,K,...] [--pairs]
  The capture is an unfiltered, unmodulated, unison-1 oscillator note of constant pitch F0 (the note holds the table position constant).
  The complex harmonic k of the capture (projection on exp(-2 pi i k F0 t) over a whole number of periods) is fitted as
  sum_j w_j F_j[k] exp(i k phi): w_j real weights of the table frames, phi a common start phase (scanned). Prints phi, the weights
  (relative to their absolute sum) and the residual in dB against the capture energy.
  --frames J,K,...  fit only these table frames (with two frames the position t = w_K / (w_J + w_K) and the gain are printed too)
  --pairs           fit every adjacent frame pair and print the best one as `index = J + t` (the table position in frames), its residual and gain
  --mag             phase free: fit the harmonic magnitudes with the crossfade and with the spectral-morph model of every frame pair, print both best
  Exit 0.
"""
import argparse
import struct
import sys

import numpy as np
import soundfile as sf


def read_table(path, frame):
    raw = open(path, "rb").read()
    pos, fmt, data = 12, None, None
    while pos + 8 <= len(raw):
        cid, size = raw[pos:pos + 4], struct.unpack_from("<I", raw, pos + 4)[0]
        body = raw[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", body)
        elif cid == b"data":
            data = body
        pos += 8 + size + (size & 1)
    tag, _, _, _, _, bits = fmt
    samples = np.frombuffer(data, dtype="<f4" if tag == 3 else "<i2" if bits == 16 else "<i4").astype(np.float64)
    n = len(samples) // frame
    return samples[:n * frame].reshape(n, frame)


def harmonics(x, sr, f0, start, length, count):
    periods = max(1, int(length * f0))
    n = int(round(periods * sr / f0))
    i0 = int(start * sr)
    seg = x[i0:i0 + n]
    t = (np.arange(len(seg)) + i0) / sr
    return np.array([2 * np.mean(seg * np.exp(-2j * np.pi * k * f0 * t)) for k in range(1, count + 1)])


def fit(ref, spec):
    """Best (residual, phi, weights) of ref ~ sum_j w_j spec[j] exp(i k phi) over a scan of phi."""
    ks = np.arange(1, spec.shape[1] + 1)
    A = np.concatenate([spec.real.T, spec.imag.T])
    best = None
    for phi in np.linspace(0, 2 * np.pi, 720, endpoint=False):
        rot = ref * np.exp(-1j * ks * phi)
        b = np.concatenate([rot.real, rot.imag])
        w, *_ = np.linalg.lstsq(A, b, rcond=None)
        res = np.linalg.norm(A @ w - b) / max(np.linalg.norm(b), 1e-12)
        if best is None or res < best[0]:
            best = (res, phi, w)
    return best


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("capture")
    ap.add_argument("table")
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--start", type=float, required=True)
    ap.add_argument("--length", type=float, default=0.3)
    ap.add_argument("--harmonics", type=int, default=24)
    ap.add_argument("--frame-size", type=int, default=2048)
    ap.add_argument("--channel", default="m")
    ap.add_argument("--frames")
    ap.add_argument("--pairs", action="store_true")
    ap.add_argument("--mag", action="store_true")
    a = ap.parse_args()
    x, sr = sf.read(a.capture)
    x = x.mean(axis=1) if x.ndim == 2 and a.channel == "m" else x[:, int(a.channel)] if x.ndim == 2 else x
    ref = harmonics(x, sr, a.f0, a.start, a.length, a.harmonics)
    table = read_table(a.table, a.frame_size)
    spec_all = np.fft.rfft(table, axis=1)[:, 1:a.harmonics + 1] / (a.frame_size / 2)
    db = lambda r: 20 * np.log10(max(r, 1e-9))
    if a.mag:
        # phase free: compare harmonic magnitudes of the capture with two models of the position between frames j and j+1:
        # the crossfade |(1-t) A + t B| (the complex sum, phases as stored) and the spectral morph (1-t)|A| + t|B|; scale free
        mref = np.abs(ref)
        out = []
        for j in range(len(table) - 1):
            A, B = spec_all[j], spec_all[j + 1]
            for t in np.linspace(0, 1, 201):
                for name, m in (("crossfade", np.abs((1 - t) * A + t * B)), ("spectral", (1 - t) * np.abs(A) + t * np.abs(B))):
                    g = np.dot(m, mref) / max(np.dot(m, m), 1e-30)
                    out.append((np.linalg.norm(g * m - mref) / max(np.linalg.norm(mref), 1e-12), name, j, t, g))
        for name in ("crossfade", "spectral"):
            res, _, j, t, g = min((o for o in out if o[1] == name), key=lambda o: o[0])
            print(f"{name:<10s} index={j + t:.3f}  residual={db(res):.1f} dB  gain={g:.5f}")
        return 0
    if a.pairs:
        found = []
        for j in range(len(table) - 1):
            res, phi, w = fit(ref, spec_all[j:j + 2])
            found.append((res, j, phi, w))
        res, j, phi, w = min(found, key=lambda f: f[0])
        print(f"index={j + w[1] / (w[0] + w[1]):.4f}  pair={j},{j + 1}  residual={db(res):.1f} dB  gain={np.sum(w):.5f}  phi={phi / (2 * np.pi):.4f}")
        return 0
    keep = [int(j) for j in a.frames.split(",")] if a.frames else list(range(len(table)))
    res, phi, w = fit(ref, spec_all[keep])
    print(f"phi={phi / (2 * np.pi):.4f} turn  residual={db(res):.1f} dB  frames={len(table)}")
    print("weights: " + "  ".join(f"{j}:{wj / np.sum(np.abs(w)):+.3f}" for j, wj in zip(keep, w) if abs(wj) > 0.05 * np.max(np.abs(w))))
    if len(keep) == 2:
        print(f"t={w[1] / (w[0] + w[1]):.4f}  gain={np.sum(w):.5f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
