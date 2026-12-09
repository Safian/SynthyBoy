#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Move a cohort of the factory parity manifest to another one and add the alphabetically last factory preset of categories as new cases.

Usage: scripts/serum-manifest-holdout.py MANIFEST --serum-root DIR --demote holdout:calibration
                                          [--demote-id ID ...] --add ID=CATEGORY [--add ...] [--unused] [--cohort holdout] [--check]
  --demote FROM:TO   every case of cohort FROM (but not the ids of --add) gets cohort TO (a diagnosed holdout is a regression case)
  --demote-id ID     the one case ID gets cohort calibration (repeatable; for when the other holdout cases stay holdout)
  --add ID=CATEGORY  a new case: the last `*.SerumPreset` (byte order of the path, subfolders included) under Presets/Factory/CATEGORY, pinned by SHA-256;
                     notes, duration and phase are copied from the first existing case
  --unused           with --add: the last preset of the category that no case of the manifest names yet (a category that already has cases)
  --check            only print what would change
  Exit 0 when the manifest is already in the requested state (safe to run twice), 1 on an unknown category.
"""
import argparse
import hashlib
import json
import sys
from pathlib import Path


def last_preset(root, category, skip=frozenset()):
    found = sorted((p for p in (root / "Presets/Factory" / category).rglob("*.SerumPreset")), key=lambda p: str(p.relative_to(root / "Presets/Factory")).encode())
    found = [p for p in found if str(p.relative_to(root / "Presets/Factory")) not in skip]
    return found[-1] if found else None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("manifest", type=Path)
    ap.add_argument("--serum-root", type=Path, required=True)
    ap.add_argument("--demote", default="")
    ap.add_argument("--demote-id", action="append", default=[])
    ap.add_argument("--add", action="append", default=[])
    ap.add_argument("--unused", action="store_true")
    ap.add_argument("--cohort", default="holdout")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    data = json.loads(a.manifest.read_text())
    cases = data["cases"]
    changed = 0
    added = {item.split("=", 1)[0] for item in a.add}
    if a.demote:
        src, dst = a.demote.split(":")
        for c in cases:
            if c["cohort"] == src and c["id"] not in added:
                c["cohort"] = dst
                changed += 1
    for c in cases:
        if c["id"] in a.demote_id and c["cohort"] != "calibration":
            c["cohort"] = "calibration"
            changed += 1
    template = cases[0]
    existing = {c["id"] for c in cases}
    for item in a.add:
        cid, category = item.split("=", 1)
        if cid in existing:
            continue
        path = last_preset(a.serum_root, category, {c["preset"] for c in cases} if a.unused else frozenset())
        if path is None:
            print(f"no preset under Presets/Factory/{category}", file=sys.stderr)
            return 1
        rel = path.relative_to(a.serum_root / "Presets/Factory")
        cases.append({"id": cid, "cohort": a.cohort, "phase": template["phase"], "preset": str(rel), "notes": template["notes"], "duration": template["duration"],
                      "preset_sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
        changed += 1
        print(f"{cid}: {rel}")
    if changed and not a.check:
        a.manifest.write_text(json.dumps(data, indent=2) + "\n")
    print(f"{a.manifest.name}: {changed} change(s)" + (" (not written)" if a.check and changed else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
