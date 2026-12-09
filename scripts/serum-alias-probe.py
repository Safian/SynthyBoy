#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Partial power of a steady plain-wavetable note near and above Nyquist, reference and native against the unfiltered table read, by harmonic band.

Usage: scripts/serum-alias-probe.py CASE_DIR --oracle KEY --note KEY:START:LEN [--note ...] [--start-ms 100] [--skip 0.3] [--len 0.5] [--list FROM:TO]
  CASE_DIR holds reference.wav and native.wav: one oscillator, unison 1, octave 0, no filter, no modulation, no FX, an envelope that sustains and releases fast, the
  notes far enough apart not to overlap. The steady part of every --note (MIDI key, start and length in seconds as in the case notes; --skip after the start, --len long)
  is windowed (Hann) and transformed; f0 is refined on the strongest of the first harmonics.
  --response FOMAX: instead of the bands, print the transfer of the plain table path: the level of every partial (k * f0 below Nyquist) of the other notes divided by the level of the same
  partial k of the oracle note (the partial must be below FOMAX Hz in the oracle and above -60 dB of its strongest), averaged in 1 kHz bins, reference and native.
  --oracle KEY names the note of the lowest pitch (its harmonics up to Nyquist are the table's own partial amplitudes T_k measured in the reference render). For every
  other note with K harmonics below Nyquist, the partial k of the table lands at k * f0 (k <= K) or, folded, at its mirror frequency |rate * round (k f0 / rate) - k f0| (k > K,
  the place an unfiltered table read puts it). The gain is fitted on the harmonics 1 .. K / 2 of the note against T. A mirror within 0.3 f0 of a real harmonic is skipped.
  Per band of k / K (0.25 .. 0.5 .. 0.8 .. 1.0 .. 1.25 .. 1.5 .. 2 .. 3 .. 4 .. 6, k at most the oracle's K) the power sums are printed in dB: predicted (table, no band
  limit), reference, native, and (native minus reference). --list FROM:TO prints the partials k = FROM .. TO one by one. Exit 0 / 1.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
EDGES = [0.25, 0.5, 0.8, 1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]


def load_wav(path: Path):
    spec = importlib.util.spec_from_file_location("serum_f0_track", HERE / "serum-f0-track.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.load(path)


def db(x: float) -> float:
    return 10.0 * np.log10(max(x, 1e-30))


def spectrum(y: np.ndarray, sr: int, i0: int, i1: int):
    seg = y[i0:i1] * np.hanning(i1 - i0)
    n = 4 * (i1 - i0)
    return np.abs(np.fft.rfft(seg, n)) * 2.0 / np.sum(np.hanning(i1 - i0)), np.fft.rfftfreq(n, 1.0 / sr)


class Note:
    def __init__(self, item, ref, nat, sr, a):
        self.key, start, _ = item.split(":")
        f0 = 440.0 * 2 ** ((int(self.key) - 69) / 12.0)
        i0 = int((a.start_ms * 0.001 + float(start) + a.skip) * sr)
        i1 = i0 + int(a.length * sr)
        self.sr = sr
        self.spr, self.fr = spectrum(ref, sr, i0, i1)
        self.spn, _ = spectrum(nat, sr, i0, i1)
        self.half = 0.1 * f0
        scan = [(self.spr[(self.fr > k * f0 * 0.99) & (self.fr < k * f0 * 1.01)].max(), k) for k in range(1, max(2, min(40, int(sr / 2.1 / f0))))]
        kb = max(scan)[1]
        sel = (self.fr > kb * f0 * 0.99) & (self.fr < kb * f0 * 1.01)
        self.f0 = float(self.fr[sel][np.argmax(self.spr[sel])] / kb)
        self.half = 0.1 * self.f0
        self.K = int(sr / 2 / self.f0)

    def at(self, sp, f):
        sel = (self.fr > f - self.half) & (self.fr < f + self.half)
        return float(sp[sel].max()) if sel.any() else 0.0

    def pos(self, k):
        f = k * self.f0
        return f if f < self.sr / 2 else abs(self.sr * round(f / self.sr) - f)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--oracle", required=True)
    ap.add_argument("--note", action="append", required=True)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--skip", type=float, default=0.3)
    ap.add_argument("--len", dest="length", type=float, default=0.5)
    ap.add_argument("--list", default="")
    ap.add_argument("--response", type=float, default=0.0, help="print the level of every partial of the other notes against the same partial of the oracle note (oracle frequency up to this many Hz), by 1 kHz bin")
    a = ap.parse_args()
    ref, sr = load_wav(a.case_dir / "reference.wav")
    nat, _ = load_wav(a.case_dir / "native.wav")
    notes = [Note(i, ref, nat, sr, a) for i in a.note]
    orc = next(n for n in notes if n.key == a.oracle)
    kt = orc.K
    tab = np.array([0.0] + [orc.at(orc.spr, k * orc.f0) for k in range(1, kt + 1)])
    if a.response > 0:
        floor = tab.max() * 10 ** (-60 / 20)
        rows = []
        for n in notes:
            if n is orc:
                continue
            for k in range(1, n.K + 1):
                fo = k * orc.f0
                if fo > a.response:
                    break
                t_r, t_n = orc.at(orc.spr, fo), orc.at(orc.spn, fo)
                if t_r < floor:
                    continue
                f = k * n.f0
                rows.append((f, n.key, 20 * np.log10(max(n.at(n.spr, f), 1e-12) / t_r), 20 * np.log10(max(n.at(n.spn, f), 1e-12) / t_n)))
        for lo in range(0, int(sr / 2), 1000):
            sel = [r for r in rows if lo <= r[0] < lo + 1000]
            if sel:
                print(f"  {lo / 1000:4.0f} .. {lo / 1000 + 1:4.0f} kHz  ({len(sel):3d} partials)  ref {np.mean([r[2] for r in sel]):7.2f}  nat {np.mean([r[3] for r in sel]):7.2f}  nat - ref {np.mean([r[3] - r[2] for r in sel]):+6.2f} dB")
        return 0
    for n in notes:
        if n is orc:
            continue
        lo = range(1, max(2, n.K // 2) + 1)
        den = sum(tab[k] ** 2 for k in lo)
        gr = np.sqrt(sum(n.at(n.spr, n.pos(k)) ** 2 for k in lo) / den)
        gn = np.sqrt(sum(n.at(n.spn, n.pos(k)) ** 2 for k in lo) / den)
        print(f"key {n.key} f0 {n.f0:.2f} Hz  K = {n.K}  (oracle K = {kt})  gain ref {db(gr * gr):.2f} nat {db(gn * gn):.2f} dB")
        for lo_e, hi_e in zip(EDGES[:-1], EDGES[1:]):
            ks = [k for k in range(int(lo_e * n.K) + 1, min(int(hi_e * n.K), kt) + 1)]
            ks = [k for k in ks if k <= n.K or abs(n.pos(k) / n.f0 - round(n.pos(k) / n.f0)) >= 0.3]
            if not ks:
                continue
            pt = sum((gr * tab[k]) ** 2 for k in ks)
            pr = sum(n.at(n.spr, n.pos(k)) ** 2 for k in ks)
            pn = sum(n.at(n.spn, n.pos(k)) ** 2 for k in ks)
            print(f"  k/K {lo_e:4.2f} .. {hi_e:4.2f} ({len(ks):4d} partials)  table {db(pt):7.2f}  ref {db(pr):7.2f}  nat {db(pn):7.2f}  nat - ref {db(pn) - db(pr):+7.2f} dB")
        if a.list:
            lo_l, hi_l = (int(v) for v in a.list.split(":"))
            for k in range(lo_l, min(hi_l, kt) + 1):
                print(f"    h{k:<4d} -> {n.pos(k):8.1f} Hz  table {db((gr * tab[k]) ** 2):7.2f}  ref {db(n.at(n.spr, n.pos(k)) ** 2):7.2f}  nat {db(n.at(n.spn, n.pos(k)) ** 2):7.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
