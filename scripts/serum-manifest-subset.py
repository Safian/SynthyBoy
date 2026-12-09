#!/usr/bin/env python3
# SynthyBoy - write a parity manifest that keeps only some cases of another manifest.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-manifest-subset.py SRC.json OUT.json ID[,ID...] [--repeats N] [--references-from RUNDIR] [--keep-other-cohort] [--placeholder-holdout PRESET]

Copies the manifest SRC.json with only the listed case ids (and, with --repeats, a different take count) to OUT.json.
Relative paths inside the manifest stay valid because the file is written next to SRC.json when OUT is not absolute.
With --references-from RUNDIR (a finished experiment run directory, for example the cohort directory of an earlier parity run),
every case gets "references": the reference.wav of each take of the high tier of that run, so the reference instrument is not run again
(an absolute OUT is allowed; the references are written as absolute paths).
With --placeholder-holdout PRESET (path relative to the preset root), a holdout case "placeholder" with that preset is appended instead of the real holdout cases, so a calibration-only subset passes the cohort check without any real holdout preset being read; it is never rendered with --cohort calibration.
Quiet on success (one summary line). Exit 0 / 1.
"""
import argparse
import json
import sys
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("src")
    ap.add_argument("out")
    ap.add_argument("ids", help="comma separated case ids")
    ap.add_argument("--repeats", type=int)
    ap.add_argument("--references-from", help="finished run directory whose <tier>/take-N/<id>/reference.wav become the references")
    ap.add_argument("--references-tier", default="high")
    ap.add_argument("--keep-other-cohort", action="store_true", help="also keep the holdout cases, only listed so that the experiment manifest stays valid; run with --cohort calibration, they are never rendered")
    ap.add_argument("--placeholder-holdout", help="preset path (relative to the preset root) of a stand-in holdout case")
    args = ap.parse_args()
    src = Path(args.src)
    data = json.loads(src.read_text())
    want = args.ids.split(",")
    others = [c for c in data["cases"] if c["id"] not in want and c.get("cohort") != "calibration"] if args.keep_other_cohort else []
    data["cases"] = [c for c in data["cases"] if c["id"] in want]
    missing = sorted(set(want) - {c["id"] for c in data["cases"]})
    if missing:
        print("unknown case ids: " + ",".join(missing), file=sys.stderr)
        return 1
    if args.repeats:
        data["repeats"] = args.repeats
    if args.references_from:
        run = Path(args.references_from).resolve()
        for case in data["cases"]:
            refs = [run / args.references_tier / f"take-{n}" / case["id"] / "reference.wav" for n in range(1, data["repeats"] + 1)]
            absent = [str(r) for r in refs if not r.is_file()]
            if absent:
                print("missing references: " + ",".join(absent), file=sys.stderr)
                return 1
            case["references"] = [str(r) for r in refs]
    data["cases"] += others
    if args.placeholder_holdout:
        stand_in = {**data["cases"][0], "id": "placeholder", "cohort": "holdout", "preset": args.placeholder_holdout}
        for key in ("preset_sha256", "references"):
            stand_in.pop(key, None)
        data["cases"].append(stand_in)
    out = Path(args.out)
    out.write_text(json.dumps(data, indent=1) + "\n")
    print(f"{out}: {len(data['cases'])} cases")
    return 0


if __name__ == "__main__":
    sys.exit(main())
