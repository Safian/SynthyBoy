#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Offline factory preset velocity-spread and level probe.

Runs synthyboy_level_probe across host profiles and hold durations and reports
any preset whose v127 - v64 post-stage peak spread exceeds the owner target
(default 14.0 dB: the 7 retuned presets measure 11.87 .. 12.63 dB, row m-090 of docs/measurements/measurements.csv), as well as chord peaks exceeding -0.55 dBFS.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_PROBE = ROOT / "build" / "tools" / "preset-render" / "synthyboy_level_probe"
DEFAULT_PRESETS = ROOT / "script" / "src" / "presets"
DEFAULT_CONTENT = ROOT / "build" / "tools" / "preset-render" / "content-store"
CHORD_KEYS = ("chord_v127", "chord6_v127", "chord8_v127", "chordS_v127", "chordG_v127")


def run_probe(probe_bin: Path, presets: Path, content: Path, profile: str, hold: float, sr: float,
              flt: str | None = None) -> dict[str, dict]:
    cmd = [
        str(probe_bin),
        "--presets", str(presets),
        "--content-dir", str(content),
        "--profile", profile,
        "--note", "48",
        "--hold", str(hold),
        "--sr", str(int(sr)),
    ]
    if flt:
        cmd += ["--filter", flt]
    res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    out: dict[str, dict] = {}
    for line in res.stdout.splitlines():
        line = line.strip()
        if not line:
            continue
        row = json.loads(line)
        out[row["name"]] = row
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="Check factory preset v127-v64 velocity spread.")
    ap.add_argument("--probe", type=Path, default=DEFAULT_PROBE)
    ap.add_argument("--presets", type=Path, default=DEFAULT_PRESETS)
    ap.add_argument("--content-dir", type=Path, default=DEFAULT_CONTENT)
    ap.add_argument("--max-spread-db", type=float, default=14.0)
    ap.add_argument("--max-chord-db", type=float, default=-0.55)
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--filter", default=None)
    ap.add_argument("--holds", default="3.0,0.8", help="Comma-separated hold durations in seconds")
    ap.add_argument("--top", type=int, default=20)
    ap.add_argument("--json-out", type=Path, default=None)
    args = ap.parse_args()

    if not args.probe.is_file():
        sys.stderr.write(f"error: level probe binary not found: {args.probe}\n")
        return 2
    if not args.content_dir.is_dir():
        sys.stderr.write(f"error: content dir not found: {args.content_dir}\n")
        return 2

    holds = [float(x) for x in args.holds.split(",") if x.strip()]
    profiles = [("low", "low"), ("xl", "high,voices=16,control=economy")]

    runs: dict[str, dict[str, dict]] = {}
    tasks = [(f"{pname}_h{h:g}", pspec, h) for pname, pspec in profiles for h in holds]
    with ThreadPoolExecutor(max_workers=len(tasks)) as pool:
        futs = {key: pool.submit(run_probe, args.probe, args.presets, args.content_dir, pspec, h, args.sr, args.filter)
                for key, pspec, h in tasks}
        for key, fut in futs.items():
            runs[key] = fut.result()

    names = sorted(next(iter(runs.values())).keys())
    summary = []
    over_spread = []
    over_chord = []
    for name in names:
        spreads = {k: runs[k][name]["note_v127"]["post"] - runs[k][name]["note_v64"]["post"] for k in runs}
        max_sp = max(spreads.values())
        ch_max = max(runs[k][name][ck]["post"] for k in runs for ck in CHORD_KEYS)
        low0 = runs[f"low_h{holds[0]:g}"][name]
        xl0 = runs[f"xl_h{holds[0]:g}"][name]
        entry = {
            "name": name,
            "category": low0["category"],
            "max_spread_db": round(max_sp, 3),
            "spreads": {k: round(v, 3) for k, v in spreads.items()},
            "v127_low": round(low0["note_v127"]["post"], 3),
            "v64_low": round(low0["note_v64"]["post"], 3),
            "v127_xl": round(xl0["note_v127"]["post"], 3),
            "v64_xl": round(xl0["note_v64"]["post"], 3),
            "chord_max": round(ch_max, 3),
        }
        summary.append(entry)
        if max_sp > args.max_spread_db:
            over_spread.append(entry)
        if ch_max > args.max_chord_db:
            over_chord.append(entry)

    summary.sort(key=lambda e: -e["max_spread_db"])
    if args.json_out:
        args.json_out.write_text(json.dumps({"presets": summary}, indent=2) + "\n")

    print(f"Checked {len(names)} presets at sr={int(args.sr)} Hz across {list(runs.keys())}")
    print(f"Above {args.max_spread_db:.2f} dB spread: {len(over_spread)}")
    print(f"Above {args.max_chord_db:.2f} dBFS chord peak: {len(over_chord)}")
    print()
    cols = list(runs.keys())
    print(f"{'Name':28s} | {'MaxSp':>5s} | " + " | ".join(f"{c:>7s}" for c in cols) + " |  v127_l |  v127_x | ChMax")
    for e in summary[:args.top]:
        sp_str = " | ".join(f"{e['spreads'][c]:7.2f}" for c in cols)
        flag = " *" if e["max_spread_db"] > args.max_spread_db else ""
        print(f"{e['name']:28s} | {e['max_spread_db']:5.2f} | {sp_str} | {e['v127_low']:7.2f} | {e['v127_xl']:7.2f} | {e['chord_max']:6.2f}{flag}")

    return 1 if over_spread or over_chord else 0


if __name__ == "__main__":
    raise SystemExit(main())
