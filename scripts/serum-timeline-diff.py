#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Level and spectral peak over time of a reference and a native render, with the windows that differ (silent, extra or off by more than a threshold).

Usage: scripts/serum-timeline-diff.py CASE_DIR [--hop 0.05] [--from 0] [--to END] [--start-ms 100] [--thresh-db 6] [--silent-db -70] [--table] [--notes NOTES]
  CASE_DIR holds reference.wav and native.wav (one case directory of a serum-parity.py or serum-variants.py run). Both are cut at --start-ms (the parity
  renders carry a 100 ms preroll) and measured per --hop seconds as the RMS of the mono mix (dBFS) and the strongest spectral line between 40 and 8000 Hz.
  Prints the count of windows where only the reference sounds (`missing`), only the native sounds (`extra`, level above --silent-db) and where both sound but
  differ by more than --thresh-db (`off`), then each such window; --table prints every window; --notes `key:vel:start:length,...` instead prints one line per note (level and strongest line of reference and native from its start to its end plus 0.3 s). Exit 0 / 1 (bad file).
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile


def load(path: Path, start: int):
    sr, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4:
        d /= 32768.0
    return (d.mean(axis=1) if d.ndim > 1 else d)[start:], sr


def window(seg: np.ndarray, sr: int):
    rms = float(np.sqrt((seg ** 2).mean())) if len(seg) else 0.0
    db = 20 * np.log10(max(rms, 1e-9))
    if db < -90:
        return db, float("nan")
    sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 4 * len(seg)))
    f = np.fft.rfftfreq(4 * len(seg), 1.0 / sr)
    return db, float(f[int(np.argmax(np.where((f >= 40) & (f <= 8000), sp, 0.0)))])


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--hop", type=float, default=0.05)
    ap.add_argument("--from", dest="t0", type=float, default=0.0)
    ap.add_argument("--to", dest="t1", type=float)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--thresh-db", type=float, default=6.0)
    ap.add_argument("--silent-db", type=float, default=-70.0)
    ap.add_argument("--table", action="store_true")
    ap.add_argument("--notes")
    a = ap.parse_args()
    try:
        sr0 = wavfile.read(a.case_dir / "reference.wav")[0]
        ref, sr = load(a.case_dir / "reference.wav", int(sr0 * a.start_ms / 1000))
        nat, _ = load(a.case_dir / "native.wav", int(sr * a.start_ms / 1000))
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    end = min(len(ref), len(nat)) / sr
    t1 = min(a.t1 if a.t1 is not None else end, end)
    win = int(a.hop * sr)
    rows, counts = [], {"missing": 0, "extra": 0, "off": 0}
    t = a.t0
    while t + a.hop <= t1 + 1e-9:
        i = int(t * sr)
        (rd, rf), (nd, nf) = window(ref[i:i + win], sr), window(nat[i:i + win], sr)
        kind = ""
        if rd > a.silent_db and nd <= a.silent_db:
            kind = "missing"
        elif nd > a.silent_db and rd <= a.silent_db:
            kind = "extra"
        elif rd > a.silent_db and abs(nd - rd) > a.thresh_db:
            kind = "off"
        if kind:
            counts[kind] += 1
        rows.append((t, rd, nd, rf, nf, kind))
        t += a.hop
    if a.notes:
        for item in a.notes.split(","):
            k, _, s, ln = item.split(":")
            i, j = int(float(s) * sr), int((float(s) + float(ln) + 0.3) * sr)
            (rd, rf), (nd, nf) = window(ref[i:j], sr), window(nat[i:j], sr)
            print(f"key {k:>3s} t {float(s):6.2f} ref {rd:7.1f} dB {rf:7.1f} Hz | nat {nd:7.1f} dB {nf:7.1f} Hz")
        return 0
    print(f"windows {len(rows)}: missing {counts['missing']} extra {counts['extra']} off {counts['off']}")
    for t, rd, nd, rf, nf, kind in rows:
        if kind or a.table:
            print(f"{t:6.2f} ref {rd:7.1f} dB {rf:7.1f} Hz | nat {nd:7.1f} dB {nf:7.1f} Hz {kind}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
