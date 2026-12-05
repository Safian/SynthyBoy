#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Levels the factory presets by the level rule of core/tests/test_output_stage_presets.cpp.

Usage: python3 scripts/level-presets.py (--check | --apply) [--presets DIR] [--tool BINARY] [--content-dir DIR]
                                         [--target DB] [--tolerance DB] [--jobs N] [--list]

The rule: the single-note peak (key 48, velocity 127, held 3 s, after 0.3 s of silence, the stage at unity gain plus the trim, the limiter off) sits at --target dBFS (default -10)
on the XL (profile "high,voices=16,control=economy") and on the Key 61 (profile "low"). The measuring code is the test's own (tools/preset-level/preset_level.h, built as
synthyboy_preset_level; scripts/core-test.sh synthyboy_preset_level builds it). The level fields:
  XL        "master.volume" of the preset state
  Key 61    the top-level "tierTrimDb" on top (clamped to -6 .. +9 dB, shell-mpc/output_stage.h)
--check   measures and lists every preset with a peak further than --tolerance (default 0.3 dB) from the target; exit 1 when there is one. Writes nothing.
--apply   sets master.volume and tierTrimDb of the presets outside the tolerance; presets inside it and every other field are not touched; a second --apply changes nothing.
          Lists the presets that cannot reach the target inside the range with their numbers (exit 1). Afterwards: python3 scripts/build-preset-index.py and
          python3 tools/contentpack/contentpack.py manifest --dir content/presets.
--list    prints the measured numbers of every preset (name, volume, trim, XL peak, Key 61 peak) before the summary.
Quiet on success: one summary line.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_TOOL = ROOT / "build-dev" / "tools" / "preset-level" / "synthyboy_preset_level"
DEFAULT_PRESETS = ROOT / "content" / "presets"
DEFAULT_CONTENT = ROOT / "build-dev" / "core" / "tests" / "output-stage-content-store"


def run_tool(tool: Path, presets: Path, content: Path, target: float, tolerance: float, apply: bool) -> list[dict]:
    cmd = [str(tool), "--presets", str(presets), "--content-dir", str(content), "--target", repr(target), "--tolerance", repr(tolerance)]
    if apply:
        cmd.append("--apply")
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        sys.exit(f"level-presets: {presets.name}: the tool failed ({proc.returncode}): {proc.stderr.strip()}")
    return [json.loads(line) for line in proc.stdout.splitlines() if line.strip()]


def main() -> int:
    ap = argparse.ArgumentParser(description="Levels the factory presets by the single-note peak rule of the level test.")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="measure only; exit 1 when a preset is outside the tolerance")
    mode.add_argument("--apply", action="store_true", help="set master.volume and tierTrimDb of the presets outside the tolerance")
    ap.add_argument("--presets", type=Path, default=DEFAULT_PRESETS, help="presets directory (default content/presets)")
    ap.add_argument("--tool", type=Path, default=DEFAULT_TOOL, help="the measuring binary synthyboy_preset_level (default build-dev/tools/preset-level/)")
    ap.add_argument("--content-dir", type=Path, default=DEFAULT_CONTENT, help="content store of the factory packs (default the one of the level test in build-dev)")
    ap.add_argument("--target", type=float, default=-10.0, help="single-note peak in dBFS (default -10)")
    ap.add_argument("--tolerance", type=float, default=0.3, help="allowed distance from the target in dB (default 0.3)")
    ap.add_argument("--jobs", type=int, default=4, help="parallel tool runs, one per category directory (default 4)")
    ap.add_argument("--list", action="store_true", help="print the numbers of every preset")
    args = ap.parse_args()

    if not args.tool.is_file():
        sys.exit(f"level-presets: {args.tool} is missing: build it with scripts/core-test.sh synthyboy_preset_level")
    dirs = sorted(d for d in args.presets.iterdir() if d.is_dir())
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        parts = list(pool.map(lambda d: run_tool(args.tool, d, args.content_dir, args.target, args.tolerance, args.apply), dirs))
    rows = [r for part in parts for r in part]
    rows.sort(key=lambda r: r["path"])
    if not rows:
        sys.exit(f"level-presets: no preset below {args.presets}")

    root = args.presets.resolve()
    def rel(r: dict) -> str:
        return str(Path(r["path"]).resolve().relative_to(root))

    key = "after" if args.apply else "before"
    xl = [r["xl_after"] if args.apply else r["xl"] for r in rows]
    k61 = [r["k61_after"] if args.apply else r["k61"] for r in rows]
    if args.list:
        for r in rows:
            print(f'{rel(r):42} volume {r["volume"]:8.3f} -> {r["volume_after"]:8.3f}  trim {r["trim"]:5.2f} -> {r["trim_after"]:5.2f}  '
                  f'XL {r["xl"]:7.2f} -> {r["xl_after"]:7.2f}  K61 {r["k61"]:7.2f} -> {r["k61_after"]:7.2f}  {r["status"]}')
    bad = [r for r in rows if abs((r["xl_after"] if args.apply else r["xl"]) - args.target) > args.tolerance
           or abs((r["k61_after"] if args.apply else r["k61"]) - args.target) > args.tolerance]
    diff = max(abs(a - b) for a, b in zip(xl, k61))
    summary = (f"{len(rows)} presets, {key}: XL {min(xl):.2f} .. {max(xl):.2f}, Key 61 {min(k61):.2f} .. {max(k61):.2f} dBFS, "
               f"largest Key 61 / XL difference {diff:.2f} dB (target {args.target:.1f} +- {args.tolerance:.1f})")
    if args.apply:
        summary += f", {sum(r['status'] == 'changed' for r in rows)} changed"
    if bad:
        for r in bad:
            print(f'  outside: {rel(r)} ({r["name"]}): volume {r["volume_after"] if args.apply else r["volume"]:.3f}, trim {r["trim_after"] if args.apply else r["trim"]:.2f}, '
                  f'XL {r["xl_after"] if args.apply else r["xl"]:.2f}, Key 61 {r["k61_after"] if args.apply else r["k61"]:.2f} dBFS', file=sys.stderr)
        print(f"level-presets: {len(bad)} of {summary}", file=sys.stderr)
        return 1
    print(f"level-presets: {summary}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
