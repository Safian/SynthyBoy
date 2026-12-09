#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Write (or verify) the deterministic survey manifest: an evenly spaced draw of factory presets per category.

Usage: scripts/serum-manifest-survey.py --serum-root DIR --exclude MANIFEST [--exclude MANIFEST ...] --count N --out FILE [--check]
  The draw has no random seed. Eligible presets are the `*.SerumPreset` files under Presets/Factory that no excluded manifest names, sorted by the
  byte order of their path. The count per category follows D'Hondt apportionment of N over the eligible sizes after every category with
  presets got one (so it is proportional to the category size, at least one per category). Inside a category with n picks out of m
  presets the picks are the indices floor((i + 0.5) * m / n), i = 0..n-1 (every m/n-th preset).
  Every case has cohort `survey`. The note script, duration, phase, lead-ins, thresholds and fidelity targets are those of the first
  --exclude manifest; the parity manifest uses one note script for every category, so no category needs a nearest-category substitute.
  --check   compare the file with the draw instead of writing it. Exit 0 when equal (writing twice gives the same file), 1 otherwise.
"""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path


def apportion(sizes, count):
    """One seat per non-empty category, the rest by D'Hondt (largest size / (seats + 1) first, name breaks ties)."""
    seats = {c: 1 for c, m in sorted(sizes.items()) if m}
    while sum(seats.values()) < count:
        best = max(seats, key=lambda c: sizes[c] / (seats[c] + 1) if seats[c] < sizes[c] else -1)
        if seats[best] >= sizes[best]:
            break
        seats[best] += 1
    return seats


def build(root, templates, count):
    factory = root / "Presets/Factory"
    taken = {c["preset"] for t in templates for c in t["cases"]}
    by_category = {}
    for p in sorted(factory.rglob("*.SerumPreset"), key=lambda p: str(p.relative_to(factory)).encode()):
        rel = str(p.relative_to(factory))
        if rel not in taken:
            by_category.setdefault(rel.split("/")[0], []).append(rel)
    seats = apportion({c: len(v) for c, v in by_category.items()}, count)
    first = templates[0]
    base = first["cases"][0]
    cases, used = [], set()
    for category in sorted(by_category):
        presets, n = by_category[category], seats[category]
        for i in range(n):
            rel = presets[int((i + 0.5) * len(presets) / n)]
            slug = re.sub(r"[^a-zA-Z0-9]+", "-", Path(rel).stem).strip("-").lower()[:40].strip("-")
            cid = f"s{len(cases) + 1:02d}-{slug}"
            assert cid not in used
            used.add(cid)
            cases.append({"id": cid, "cohort": "survey", "phase": base["phase"], "preset": rel, "notes": base["notes"],
                          "duration": base["duration"],
                          "preset_sha256": hashlib.sha256((factory / rel).read_bytes()).hexdigest()})
    out = {k: v for k, v in first.items() if k != "cases"}
    out["cases"] = cases
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--serum-root", type=Path, required=True)
    ap.add_argument("--exclude", type=Path, action="append", required=True)
    ap.add_argument("--count", type=int, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    templates = [json.loads(p.read_text()) for p in a.exclude]
    text = json.dumps(build(a.serum_root, templates, a.count), indent=2) + "\n"
    if a.check:
        same = a.out.exists() and a.out.read_text() == text
        print(f"{a.out.name}: {'matches the draw' if same else 'differs from the draw'}")
        return 0 if same else 1
    a.out.write_text(text)
    print(f"{a.out.name}: {text.count(chr(34) + 'cohort' + chr(34))} cases")
    return 0


if __name__ == "__main__":
    sys.exit(main())
