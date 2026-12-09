#!/usr/bin/env python3
# SynthyBoy - level of the imported distortion table modes on noise at every node of the table, and the wet gain row that removes the difference.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-dist-noise-trim.py MODE OUTDIR [--rows core/engine/fx/fx_distortion_rows.inc] [--apply] [--keep-captures]

For every node d of the row of MODE in the rows file (the source Drive in percent) the isolated Distortion unit (template of scripts/serum-route-sweep.py, Wet 100, noise input) is captured on the
reference runner and rendered by ours; the level difference ours - source (dB) is printed per node together with the wet gain g of the node and g - difference, the value that removes it
(one correction step: the drive column is not touched). --apply writes the corrected g column into the rows file (only the nodes of this mode). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER,
the built importer and renderer of build-dev. Exit 0 / 1."""
import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NODE = re.compile(r"\{\s*(-?[0-9.]+),\s*(-?[0-9.]+),\s*(-?[0-9.]+)\s*\}")


def main():
    ap = argparse.ArgumentParser(description="noise level trim of one distortion table mode")
    ap.add_argument("mode")
    ap.add_argument("outdir")
    ap.add_argument("--rows", default=str(ROOT / "core/engine/fx/fx_distortion_rows.inc"))
    ap.add_argument("--apply", action="store_true")
    ap.add_argument("--keep-captures", action="store_true")
    args = ap.parse_args()
    rows_path = Path(args.rows)
    lines = rows_path.read_text().splitlines()
    idx = next((i for i, l in enumerate(lines) if f'"{args.mode}"' in l), None)
    if idx is None:
        print(f"no row for {args.mode}")
        return 1
    nodes = [(float(a), float(b), float(c)) for a, b, c in NODE.findall(lines[idx])]
    amounts = ",".join(f"{d:g}" for d, _, _ in nodes)
    out = Path(args.outdir)
    res = subprocess.run([sys.executable, str(ROOT / "scripts/serum-route-sweep.py"), str(out), "FXDistortion", "kParamDrive", "0", "100", "--amounts", amounts, "--static-only",
                          "--set", f"kParamMode={args.mode}"], capture_output=True, text=True)
    deltas = {}
    for line in res.stdout.splitlines():
        m = re.match(r"\s*static kParamDrive ([0-9.]+): ([+-][0-9.]+), ([+-][0-9.]+), ([+-][0-9.]+), ([+-][0-9.]+)", line)
        if m:
            deltas[float(m.group(1))] = float(m.group(4))
    if len(deltas) != len(nodes):
        print(f"{args.mode}: {len(deltas)} of {len(nodes)} nodes measured")
        print(res.stdout[-400:], res.stderr[-400:])
        return 1
    new = []
    for d, k, g in nodes:
        delta = deltas[d]
        new.append((d, k, round(g - delta, 1)))
        print(f"{args.mode} node {d:5g}: level ours-source {delta:+6.2f}  g {g:+6.1f} -> {g - delta:+6.1f}")
    if args.apply:
        pos = 0
        out_text = ""
        for m, (d, k, g2) in zip(NODE.finditer(lines[idx]), new):
            out_text += lines[idx][pos:m.start()] + f"{{ {m.group(1)}, {m.group(2)}, {g2:g} }}"
            pos = m.end()
        out_text += lines[idx][pos:]
        lines[idx] = out_text
        rows_path.write_text("\n".join(lines) + "\n")
        print(f"{args.mode}: rows written")
    if not args.keep_captures:
        for p in out.rglob("*.wav"):
            p.unlink()
        for p in out.rglob("imp"):
            shutil.rmtree(p, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
