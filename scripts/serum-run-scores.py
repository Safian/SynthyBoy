#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the signed scores of a finished serum-parity.py run, one line per case and tier.

Usage: scripts/serum-run-scores.py RUN_DIR [--abs-levels]
  RUN_DIR  the --out directory of the run (holds results.json)
  Line: id tier  level / spectrum / envelope / side-mid (native minus reference, dB) and the native / reference RMS of the mid and side channel.
  --abs-levels  also print the native and reference RMS (dBFS) of the left channel.
  Exit 1 when results.json is missing.
"""
import argparse
import json
import sys
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("--abs-levels", action="store_true")
    args = ap.parse_args()
    path = args.run_dir / "results.json"
    if not path.exists():
        print(f"missing {path}", file=sys.stderr)
        return 1
    for r in json.loads(path.read_text()):
        s = r["scores"]
        st = s.get("stereo", {})
        extra = ""
        if args.abs_levels:
            extra = f"  L native {st['left']['native_rms_dbfs']:.2f} ref {st['left']['reference_rms_dbfs']:.2f}"
        print(f"{r['id']:<14} {r.get('tier', '?'):<5} lvl={s['level_delta_db']:+6.2f}  spec={s['spectrum_db']:6.2f}  env={s['envelope_db']:5.2f}  sm={st.get('side_mid_delta_db', 0.0):+6.2f}{extra}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
