#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Level of the harmonics (and the bands between them) of one steady note, reference against native.

Usage: scripts/serum-harmonic-diff.py CASE_DIR --f0 HZ --from SEC --to SEC [--start-ms 100] [--harmonics 40] [--bands 4,12,24,40] [--search F0FRAC] [--alias]
  CASE_DIR holds reference.wav and native.wav. The mono mix between --from and --to (seconds after the start, the render carries --start-ms of preroll) is
  windowed (Hann) and transformed; per harmonic k of --f0 the peak level (dB) within 3 % of k * f0 is printed for both, and the difference (native minus reference).
  --search F0FRAC: the peak of harmonic k is searched within +-F0FRAC * f0 of k * f0 (default: +-3 % of k * f0, which is blurred above harmonic 20).
  --alias: harmonics above Nyquist are listed too, at their mirror frequency (rate - k * f0).
  The last lines give the mean difference over the harmonic bands (upper edges --bands) and the mean level of the bins between the harmonics (the sideband floor), in dB. Exit 0 / 1.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def load_wav(path: Path):
    spec = importlib.util.spec_from_file_location("serum_f0_track", HERE / "serum-f0-track.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.load(path)


def spectrum(y: np.ndarray, sr: int, i0: int, i1: int):
    seg = y[i0:i1] * np.hanning(i1 - i0)
    sp = np.abs(np.fft.rfft(seg, 4 * (i1 - i0)))
    return sp, np.fft.rfftfreq(4 * (i1 - i0), 1.0 / sr)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--f0", type=float, required=True)
    ap.add_argument("--from", dest="t0", type=float, required=True)
    ap.add_argument("--to", dest="t1", type=float, required=True)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--harmonics", type=int, default=40)
    ap.add_argument("--bands", default="4,12,24,40")
    ap.add_argument("--search", type=float, default=0.0)
    ap.add_argument("--alias", action="store_true")
    a = ap.parse_args()
    ref, sr = load_wav(a.case_dir / "reference.wav")
    nat, _ = load_wav(a.case_dir / "native.wav")
    i0 = int((a.start_ms * 0.001 + a.t0) * sr)
    i1 = int((a.start_ms * 0.001 + a.t1) * sr)
    spr, fr = spectrum(ref, sr, i0, i1)
    spn, _ = spectrum(nat, sr, i0, i1)
    peak = max(spr.max(), spn.max()) + 1e-12
    rows = []
    for k in range(1, a.harmonics + 1):
        f = k * a.f0
        if f > sr / 2 * 0.95 and not a.alias:
            break
        fm = f if f < sr / 2 else sr * round(f / sr) - f
        fm = abs(fm)
        half = a.search * a.f0 if a.search > 0 else 0.03 * fm
        m = (fr > fm - half) & (fr < fm + half)
        lr = 20 * np.log10(spr[m].max() / peak + 1e-12)
        ln = 20 * np.log10(spn[m].max() / peak + 1e-12)
        rows.append((k, f, lr, ln))
        print(f"h{k:<3d} {f:8.1f} Hz  ref {lr:7.2f}  nat {ln:7.2f}  diff {ln - lr:+6.2f}")
    edges = [int(v) for v in a.bands.split(",")]
    lo = 1
    for hi in edges:
        d = [ln - lr for k, f, lr, ln in rows if lo <= k <= hi]
        if d:
            print(f"harmonics {lo:2d} .. {hi:2d}: mean diff {np.mean(d):+6.2f} dB")
        lo = hi + 1
    between = np.ones_like(fr, dtype=bool)
    for k in range(1, a.harmonics + 1):
        between &= ~((fr > k * a.f0 * 0.94) & (fr < k * a.f0 * 1.06))
    between &= (fr > a.f0 * 0.5) & (fr < a.harmonics * a.f0)
    fl = 20 * np.log10(np.sqrt(np.mean(spr[between] ** 2)) / peak + 1e-12)
    nl = 20 * np.log10(np.sqrt(np.mean(spn[between] ** 2)) / peak + 1e-12)
    print(f"floor between the harmonics: ref {fl:.2f} dB  nat {nl:.2f} dB  diff {nl - fl:+.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
