#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/workspace_path.py NAME
Prints the nearest existing `.hw-local/NAME` above the main checkout, including when run from a worktree.
For a new entry, uses the nearest store containing the first part of NAME, or the store next to the main checkout.
Other scripts import `find`. Always exit 0."""
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def main_checkout():
    try:
        common = subprocess.check_output(["git", "-C", str(REPO), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                         text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        return REPO
    return Path(common).resolve().parent


def find(name):
    start = main_checkout()
    first = Path(name).parts[0]
    fallback = None
    for folder in start.parents:
        store = folder / ".hw-local"
        candidate = store / name
        if candidate.exists():
            return candidate
        if fallback is None and (store / first).exists():
            fallback = candidate
    return fallback or start.parent / ".hw-local" / name


if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        sys.exit(0)
    print(find(sys.argv[1]))
