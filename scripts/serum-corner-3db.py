#!/usr/bin/env python3
# SynthyBoy - the -3 dB corner of a filter probe (dry and wet noise capture), for the source capture and the imported replay side by side.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-corner-3db.py PROBE_DIR OUT_DIR NAME... [--dry ref/off.wav] [--start S] [--fmin HZ] [--fmax HZ]

For every NAME prints `NAME ref HZ ours HZ ratio`: the frequency where the transfer function of PROBE_DIR/ref/NAME.wav (source) and of OUT_DIR/NAME.wav (imported replay,
scripts/serum-iso-replay.sh) is 3 dB below its passband maximum (log-linear interpolation on the table of scripts/serum-tf-table.py). `none` when the response never crosses.
The dry capture is PROBE_DIR/--dry (default ref/off.wav). Exit 0 / 1."""
import argparse
import math
import os
import subprocess
import sys


def corner(tf_script, dry, wet, start, fmin, fmax):
    out = subprocess.run([sys.executable, tf_script, dry, wet, "--start", str(start), "--fmin", str(fmin), "--fmax", str(fmax), "--points", "160"],
                         capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError(out.stderr.strip() or "serum-tf-table failed")
    rows = []
    for line in out.stdout.splitlines():
        p = line.split()
        if len(p) >= 4 and p[1] == "Hz":
            rows.append((float(p[0]), float(p[2])))
    if not rows:
        raise RuntimeError("no table rows")
    target = max(g for _, g in rows) - 3.0
    for (f0, g0), (f1, g1) in zip(rows, rows[1:]):
        if (g0 - target) * (g1 - target) <= 0 and g0 != g1:
            return f0 * (f1 / f0) ** ((target - g0) / (g1 - g0))
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("probe_dir")
    ap.add_argument("out_dir")
    ap.add_argument("names", nargs="+")
    ap.add_argument("--dry", default="ref/off.wav")
    ap.add_argument("--start", type=float, default=0.5)
    ap.add_argument("--fmin", type=float, default=20.0)
    ap.add_argument("--fmax", type=float, default=15000.0)
    a = ap.parse_args()
    tf = os.path.join(os.path.dirname(os.path.abspath(__file__)), "serum-tf-table.py")
    dry = os.path.join(a.probe_dir, a.dry)
    try:
        for n in a.names:
            r = corner(tf, dry, os.path.join(a.probe_dir, "ref", n + ".wav"), a.start, a.fmin, a.fmax)
            o = corner(tf, dry, os.path.join(a.out_dir, n + ".wav"), a.start, a.fmin, a.fmax)
            ratio = f"{o / r:.3f}" if r and o else "-"
            print(f"{n:14s} ref {r and round(r, 1)} ours {o and round(o, 1)} ratio {ratio}")
    except (RuntimeError, OSError) as e:
        print(f"serum-corner-3db: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
