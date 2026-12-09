#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Summarise the gain tables of a voice filter grid (scripts/serum-eq-grid.sh): native against reference per case and per type.

Usage: scripts/serum-filter-grid-summary.py DIR [--type TYPE[,TYPE]] [--floor -55] [--cases]
  Rows are reduced to the median gain per third-octave bin first. DIR holds g_TYPE_fNN_rRR_vVV_{reference,native}.txt (`f Hz  gain dB  phase deg`). Per case: the passband difference (median of native minus reference over the rows within 12 dB
  of the reference maximum), the peak difference (maximum of the native minus maximum of the reference), rms30 (rms difference over the bins within 30 dB of the reference maximum), the frequency ratio of the mid crossing (the frequency where the
  smoothed gain passes the middle between its lowest-frequency and highest-frequency value; native / reference - 1 in percent; `-` when the reference span is under 6 dB), and the
  rms difference over the rows above --floor. Per type one summary line: the worst passband, rms30 and frequency differences over the reliable cases (resonance up to 50, Freq 0.2 to 0.8; --all counts every case), and the number of cases over the limits
  (1 dB passband, 5 percent frequency). --cases also prints one line per case. Exit 0.
"""
import argparse
import re
import sys
from pathlib import Path

import numpy as np


def read(path):
    out = {}
    for line in Path(path).read_text().splitlines():
        p = line.split()
        if len(p) >= 3:
            try:
                out[round(float(p[0]), 1)] = float(p[1])
            except ValueError:
                pass
    return out


BIN_BASE, BINS_PER_OCTAVE = 20.0, 3.0


def binned(table):
    """Median gain per third-octave bin: spurious rows (aliases, inharmonic lines) do not move the median."""
    bins = {}
    for f, g in table.items():
        bins.setdefault(int(np.floor(np.log2(max(f, 1.0) / BIN_BASE) * BINS_PER_OCTAVE)), []).append(g)
    return {k: float(np.median(v)) for k, v in bins.items()}


def mid_crossing(freqs, gains):
    if len(freqs) < 6:
        return None
    g = np.convolve(gains, np.ones(3) / 3.0, mode="same")
    g[0], g[-1] = gains[0], gains[-1]
    lo, hi = np.mean(g[:2]), np.mean(g[-2:])
    if abs(lo - hi) < 6.0:
        return None
    mid = 0.5 * (lo + hi)
    for i in range(len(g) - 1):
        if (g[i] - mid) * (g[i + 1] - mid) <= 0 and g[i] != g[i + 1]:
            t = (mid - g[i]) / (g[i + 1] - g[i])
            return float(np.exp(np.log(freqs[i]) + t * (np.log(freqs[i + 1]) - np.log(freqs[i]))))
    return None


def case_metrics(ref_path, nat_path, floor):
    r, n = binned(read(ref_path)), binned(read(nat_path))
    keys = sorted(k for k in r if k in n and r[k] >= floor)
    if len(keys) < 1:
        return None
    rv = np.array([r[k] for k in keys])
    nv = np.array([n[k] for k in keys])
    d = nv - rv
    pas = rv >= rv.max() - 12.0
    m = {"rows": len(keys), "pass": float(np.median(d[pas])), "peak": float(nv.max() - rv.max()), "rms": float(np.sqrt(np.mean(d ** 2))), "rms30": float(np.sqrt(np.mean(d[rv >= rv.max() - 30.0] ** 2)))}
    keys = [BIN_BASE * 2.0 ** (k / BINS_PER_OCTAVE) for k in keys]
    fr, fn = mid_crossing(np.array(keys), rv), mid_crossing(np.array(keys), nv)
    m["freq"] = 100.0 * (fn / fr - 1.0) if fr and fn else None
    return m


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dir")
    ap.add_argument("--type", default="")
    ap.add_argument("--floor", type=float, default=-55.0)
    ap.add_argument("--cases", action="store_true")
    ap.add_argument("--all", action="store_true", help="the type line counts every case (default: resonance up to 50 and Freq 0.2 to 0.8, where the harmonic tables are reliable)")
    a = ap.parse_args()
    want = set(a.type.split(",")) if a.type else None
    by_type = {}
    for ref in sorted(Path(a.dir).glob("g_*_reference.txt")):
        name = ref.name[2:-len("_reference.txt")]
        t = re.match(r"(.+)_f\d+_r", name)
        t = t.group(1) if t else name
        if want and t not in want:
            continue
        m = case_metrics(ref, ref.with_name(f"g_{name}_native.txt"), a.floor)
        if not m:
            continue
        fr = re.search(r"_f(\d+)_r(\d+)", name)
        if a.all or (fr and int(fr.group(2)) <= 50 and 20 <= int(fr.group(1)) <= 80):
            by_type.setdefault(t, []).append((name, m))
        if a.cases:
            fq = "    -" if m["freq"] is None else f"{m['freq']:+5.1f}%"
            print(f"{name:34s} rows {m['rows']:4d} pass {m['pass']:+6.2f} peak {m['peak']:+6.2f} freq {fq} rms {m['rms']:5.2f} rms30 {m['rms30']:5.2f}")
    for t, items in by_type.items():
        pa = [abs(m["pass"]) for _, m in items]
        pk = [m["rms30"] for _, m in items]
        fq = [abs(m["freq"]) for _, m in items if m["freq"] is not None]
        bad = sum(1 for _, m in items if abs(m["pass"]) > 1.0 or (m["freq"] is not None and abs(m["freq"]) > 5.0))
        print(f"{t:12s} cases {len(items):3d} worst pass {max(pa):5.2f} dB rms30 {max(pk):5.2f} dB freq {max(fq) if fq else 0.0:5.1f}% over limits {bad}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
