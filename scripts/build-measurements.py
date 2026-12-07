#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Render docs/measurements/measurements.csv (the source) as docs/measurements/README.md.

Every row gets a stable anchor (<a id="m-001">) so it can be linked from anywhere:
  docs/measurements/README.md#m-001
Only rows that carry evidence (a measured file, a test or an opened source) belong in the CSV.

Usage: python3 scripts/build-measurements.py
"""
import csv
import os
import re

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC = os.path.join(ROOT, "docs", "measurements", "measurements.csv")
OUT = os.path.join(ROOT, "docs", "measurements", "README.md")

COLS = ["id", "area", "metric", "value", "unit", "device", "condition", "method", "evidence"]


def evidence_cell(text):
    """'docs/x/y.md (facts)' -> a relative link from docs/measurements/."""
    m = re.match(r"^(\S+\.md)(.*)$", text.strip())
    if not m:
        return text
    path, rest = m.group(1), m.group(2)
    rel = os.path.relpath(os.path.join(ROOT, path), os.path.join(ROOT, "docs", "measurements"))
    return "[%s](%s)%s" % (path, rel, rest)


def main():
    with open(SRC, newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    head = [
        "# Measurements",
        "",
        "Every measured number SynthyBoy relies on, one row each, with its device, condition, method and evidence.",
        "Each row has an anchor: link to a single number with `docs/measurements/README.md#m-001`.",
        "",
        "Source: `measurements.csv` (edit that file, then run `python3 scripts/build-measurements.py`).",
        "Rows marked *host* are measured on a desktop VM, not on the device, and say so.",
        "",
        "| # | Area | Metric | Value | Unit | Device | Condition | Method | Evidence |",
        "| :-- | :-- | :-- | --: | :-- | :-- | :-- | :-- | :-- |",
    ]
    body = []
    for r in rows:
        rid = r["id"]
        device = r["device"]
        if "host" in device:
            device = device + " *(host)*"
        body.append("| <a id=\"%s\"></a>%s | %s | %s | **%s** | %s | %s | %s | %s | %s |" % (
            rid, rid, r["area"], r["metric"], r["value"], r["unit"],
            device, r["condition"], r["method"], evidence_cell(r["evidence"])))
    text = "\n".join(head + body) + "\n"
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("wrote %d rows to %s" % (len(rows), os.path.relpath(OUT, ROOT)))


if __name__ == "__main__":
    main()
