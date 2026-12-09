#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The pitch track of a case directory, reference against native, one line per --every seconds (octaves above --base-hz).

Usage: scripts/serum-sh-track.py CASE_DIR --from SEC --to SEC [--every 0.1] [--hop-ms 10] [--start-ms 100] [--base-hz 130.8128] [--fmin 60] [--fmax 1500]
  CASE_DIR holds reference.wav and native.wav. Prints time, reference octaves, native octaves (the spectral peak pitch of 4096 sample frames, as scripts/serum-sh-steps.py).
  Use it to see where the steps of a sample and hold LFO happen in time in both renders. Exit 0 / 1.
"""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def _mod(name, file):
    spec = importlib.util.spec_from_file_location(name, HERE / file)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def track(path, a, ps):
    y, sr = _mod("f0track", "serum-f0-track.py").load(path)
    s0 = int(a.start_ms * sr / 1000)
    out = []
    t = a.t0
    while t < a.t1:
        i = s0 + int(t * sr)
        out.append((t, float(np.log2(ps.peak_hz(y, sr, i, a.fmin, a.fmax) / a.base_hz))))
        t += a.every
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case_dir", type=Path)
    ap.add_argument("--from", dest="t0", type=float, required=True)
    ap.add_argument("--to", dest="t1", type=float, required=True)
    ap.add_argument("--every", type=float, default=0.1)
    ap.add_argument("--hop-ms", type=float, default=10.0)
    ap.add_argument("--start-ms", type=float, default=100.0)
    ap.add_argument("--base-hz", type=float, default=130.8128)
    ap.add_argument("--fmin", type=float, default=60.0)
    ap.add_argument("--fmax", type=float, default=1500.0)
    a = ap.parse_args()
    ps = _mod("pitchseries", "serum-pitch-series.py")
    ref = track(a.case_dir / "reference.wav", a, ps)
    nat = track(a.case_dir / "native.wav", a, ps)
    for (t, r), (_, n) in zip(ref, nat):
        print(f"{t:7.3f} ref {r:+.3f} nat {n:+.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
