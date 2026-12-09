#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Re-import and re-render the native side of an earlier probe run against the SAVED reference WAVs.

Usage: scripts/serum-rerun-native.py MANIFEST RUN_DIR OUT_DIR [--ids a,b,...] [--tier high|low]
                                       [--importer EXE] [--native EXE] [--serum-root DIR] [--preset-root DIR] [--native-overrides "key=v;key2=v2"]
  MANIFEST is the probe manifest of the earlier run (preset paths relative to its directory), RUN_DIR its `run/<tier>/take-1`
  directory (or the `run` directory of a probe without tiers) that holds `<case>/reference.wav`; a case that names its own `reference` uses that file. The reference runner is not started.
  OUT_DIR gets a manifest copy with `reference` per case and the serum-parity.py output; one line per case is printed
  (level, spectrum, envelope, side/mid). Exit 1 when a reference WAV is missing.
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
DEFAULT_SERUM_ROOT = "/Library/Audio/Presets/Xfer Records/Serum 2 Presets"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("manifest", type=Path)
    ap.add_argument("run_dir", type=Path)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--ids", default="")
    ap.add_argument("--tier", default="high", choices=["high", "medium", "low"])
    ap.add_argument("--importer", default=str(REPO / "build-dev/tools/serum-import/synthyboy_serum_import"))
    ap.add_argument("--native", default=str(REPO / "build-dev/tools/preset-render/synthyboy_ref_render"))
    ap.add_argument("--serum-root", default=DEFAULT_SERUM_ROOT)
    ap.add_argument("--preset-root", default="", help="folder the manifest preset paths are relative to (default: the manifest folder)")
    ap.add_argument("--native-overrides", default="", help="key=value;key2=value2 parameter overrides of the native render (diagnostics)")
    args = ap.parse_args()

    manifest = json.loads(args.manifest.read_text())
    wanted = set(filter(None, args.ids.split(",")))
    cases = []
    for case in manifest["cases"]:
        if wanted and case["id"] not in wanted:
            continue
        ref = args.run_dir / case["id"] / "reference.wav"
        if not ref.is_file() and "reference" in case:  # a manifest that names its own reference (relative to the manifest)
            ref = (args.manifest.resolve().parent / case["reference"])
        if not ref.is_file():
            print(f"missing reference WAV: {ref}", file=sys.stderr)
            return 1
        cases.append({**case, "reference": str(ref.resolve()), **({"native_overrides": args.native_overrides} if args.native_overrides else {})})
    args.out_dir.mkdir(parents=True, exist_ok=True)
    out_manifest = args.out_dir / "manifest.json"
    out_manifest.write_text(json.dumps({**manifest, "cases": cases}, indent=2) + "\n")
    cmd = ["python3", str(REPO / "scripts/serum-parity.py"), str(out_manifest), "--tier", args.tier,
           "--out", str(args.out_dir / "run"), "--importer", args.importer, "--native", args.native,
           "--preset-root", args.preset_root or str(args.manifest.resolve().parent), "--serum-root", args.serum_root]
    done = subprocess.run(cmd, capture_output=True, text=True)
    if done.returncode != 0:
        print(done.stdout[-2000:], done.stderr[-2000:], sep="\n", file=sys.stderr)
        return 1
    for result in json.loads((args.out_dir / "run" / "results.json").read_text()):
        s = result["scores"]
        print(f"{result['id']:20s} lvl={s['level_delta_db']:+6.2f} spec={s['spectrum_db']:6.2f} "
              f"env={s['envelope_db']:5.2f} sm={s['stereo']['side_mid_delta_db']:+5.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
