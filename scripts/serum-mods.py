#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List the modulation slots of an imported preset: source -> destination key, amount, bipolar, from the importer's JSON report.

Usage: scripts/serum-mods.py REPORT.json [--grep REGEX]
  REPORT.json is the `<name>.report.json` the importer writes next to the .sbpreset. One line per slot: the source file value, the destination
  (source module and parameter -> our key), the amount (source -> ours) and the report detail. --grep keeps the lines that match REGEX.
"""
import argparse
import json
import re
import sys
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("report", type=Path)
    ap.add_argument("--grep", default="")
    a = ap.parse_args()
    entries = json.loads(a.report.read_text())["entries"]
    slots: dict[str, dict[str, str]] = {}
    for e in entries:
        m = re.match(r"(ModSlot\d+)/(.*)", e["path"])
        if not m:
            continue
        s = slots.setdefault(m.group(1), {})
        what = m.group(2)
        if what.startswith("destModule"):
            s["dest"] = f"{e['value']} -> {e['key'] or '(none)'} [{e['ours']}] {e['detail']}"
        elif what.endswith("kParamAmount"):
            s["amount"] = f"{e['value']} -> {e['ours']}" + (f" {e['detail']}" if e["detail"] else "")
        elif what.endswith("kParamBipolar"):
            s["bipolar"] = e["value"]
        elif what == "source":
            s["source"] = e["ours"]
    for name in sorted(slots, key=lambda n: int(n[7:])):
        s = slots[name]
        line = f"{name}: src={s.get('source', '?')} dest={s.get('dest', '?')} amount={s.get('amount', '?')} bipolar={s.get('bipolar', '0')}"
        if re.search(a.grep, line):
            print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
