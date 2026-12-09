#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Replace one `## ` section of a markdown file by the content of another file.

Usage: scripts/report-replace-section.py FILE.md --heading "## Current calibration cohort" --with NEW.md
  The section runs from the line that starts with --heading up to (not including) the next line that starts with `## `. NEW.md is the full replacement (including its heading). Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", type=Path)
    ap.add_argument("--heading", required=True)
    ap.add_argument("--with", dest="new", type=Path, required=True)
    a = ap.parse_args()
    lines = a.file.read_text().split("\n")
    i = next((k for k, l in enumerate(lines) if l.startswith(a.heading)), None)
    if i is None:
        print(f"{a.heading} not found", file=sys.stderr)
        return 1
    j = next((k for k in range(i + 1, len(lines)) if lines[k].startswith("## ")), len(lines))
    lines[i:j] = a.new.read_text().rstrip("\n").split("\n") + [""]
    a.file.write_text("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
