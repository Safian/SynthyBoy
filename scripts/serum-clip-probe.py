#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Key sweep of the clip player of one preset with replaced clip contents: which clip notes sound at which key on the reference and on the native engine.

Usage: scripts/serum-clip-probe.py CASE OUT_DIR --manifest FILE [--keys 36:84:4] [--ops OPS] NAME=NOTES[|OPS] ...
  CASE is a manifest id (the clip player must be enabled in its preset). NOTES is a comma list `note[@beat[+length]]` (default beat 0, length 0.75) that replaces the
  notes of every MidiClip slot (0 .. 11) of the preset; `|OPS` adds serum-variants.py ops for that variant (e.g. `set:MidiClip0.kParamPlaybackMode="Static"`), --ops for
  all. --keys FIRST:LAST:STEP plays one 0.4 s note per key, 1.2 s apart (velocity 100). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Prints, per variant and key, the
  level and strongest line of the reference and of the native render (scripts/serum-timeline-diff.py --notes). Exit 0 / 1.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def clip_json(spec: str) -> str:
    notes = []
    for item in spec.split(","):
        note, _, rest = item.partition("@")
        beat, _, length = rest.partition("+")
        notes.append({"attributes": [0.787401556968689, 1.0, 0.0, 0.5, 0.0, 0.5, 0.0, 0.5039370078740157], "channel": 0, "expressionEvents": [None] * 5,
                      "length": float(length or 0.75), "noteNum": int(note), "timeStamp": float(beat or 0.0)})
    return json.dumps({"notes": notes}, separators=(",", ":"))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case")
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("variants", nargs="+")
    ap.add_argument("--manifest", type=Path, required=True)
    ap.add_argument("--keys", default="36:84:4")
    ap.add_argument("--ops", default="")
    a = ap.parse_args()
    first, last, step = (int(x) for x in a.keys.split(":"))
    keys = list(range(first, last + 1, step))
    notes = ",".join(f"{k}:100:{0.1 + i * 1.2:.1f}:0.4" for i, k in enumerate(keys))
    variants = []
    for v in a.variants:
        name, _, rest = v.partition("=")
        spec, _, ops = rest.partition("|")
        cj = clip_json(spec)
        o = ";".join([f"key:MidiClip{s}.clip={cj}" for s in range(12)] + ([a.ops] if a.ops else []) + ([ops] if ops else []))
        variants.append(f"{name}={o}")
    cmd = [sys.executable, str(HERE / "serum-variants.py"), a.case, str(a.out_dir), "--manifest", str(a.manifest), "--notes", notes,
           "--duration", str(0.1 + len(keys) * 1.2 + 0.5)] + variants
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr, file=sys.stderr)
        return 1
    for v in a.variants:
        name = v.partition("=")[0]
        print(f"== {name}")
        out = subprocess.run([sys.executable, str(HERE / "serum-timeline-diff.py"), str(a.out_dir / "run" / name), "--notes", notes], capture_output=True, text=True)
        print(out.stdout.rstrip())
    return 0


if __name__ == "__main__":
    sys.exit(main())
