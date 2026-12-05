#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Export a clean, single-commit virgin public repository snapshot.

Copies tracked files from HEAD into a target directory (or checks with --dry-run),
excluding internal/dev-only clutter and verifying public hygiene rules.
"""

from __future__ import annotations

import argparse
import fnmatch
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

EXCLUDE_PREFIXES = (
    ".agents/",
    ".claude/",
    ".continue/",
    ".archive/",
    "docs/release/",
    "docs/perf/",
    "docs/community/",
)

EXCLUDE_EXACT = {
    "TODO.md",
}

EXCLUDE_GLOBS = (
    "docs/screens/*_old.jpg",
    "docs/screens/old/*",
)


def is_excluded(rel: str) -> bool:
    if rel in EXCLUDE_EXACT:
        return True
    if any(rel.startswith(p) for p in EXCLUDE_PREFIXES):
        return True
    if any(fnmatch.fnmatch(rel, g) for g in EXCLUDE_GLOBS):
        return True
    return False


def tracked_files() -> list[str]:
    out = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT)
    return [p for p in out.decode("utf-8").split("\0") if p]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, help="Destination directory for virgin public snapshot")
    ap.add_argument("--dry-run", action="store_true", help="Print counts and excluded files without writing")
    ap.add_argument("--init-git", action="store_true", help="Initialize a fresh single-commit git repo in --out")
    args = ap.parse_args()

    files = tracked_files()
    kept: list[str] = []
    excluded: list[str] = []
    for f in files:
        if is_excluded(f):
            excluded.append(f)
        else:
            kept.append(f)

    print(f"public export audit: {len(kept)} kept, {len(excluded)} excluded (total tracked: {len(files)})")
    if args.dry_run or not args.out:
        for e in excluded:
            print(f"  EXCLUDE: {e}")
        return 0

    out_dir = args.out.resolve()
    if out_dir.exists():
        print(f"ERROR: destination already exists: {out_dir}", file=sys.stderr)
        return 2
    out_dir.mkdir(parents=True)

    for rel in kept:
        src = ROOT / rel
        dst = out_dir / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        if src.is_symlink():
            dst.symlink_to(src.readlink())
        else:
            shutil.copy2(src, dst)

    if args.init_git:
        subprocess.check_call(["git", "init", "-b", "main"], cwd=out_dir)
        subprocess.check_call(["git", "add", "."], cwd=out_dir)
        subprocess.check_call(["git", "commit", "-q", "-m", "Initial public release"], cwd=out_dir)

    print(f"Exported {len(kept)} files to {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
