#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Export a clean, single-commit virgin public repository snapshot.

Copies tracked files from HEAD into a target directory (or lists them with --dry-run),
excluding internal / dev-only files. --check exports into a temporary folder and verifies
the public rules there: no excluded path, no machine path, no private address, no
Hungarian text, no ticket id, working document links, licence headers on every source file.
"""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

EXCLUDE_PREFIXES = (
    ".agents/",
    ".claude/",
    "scripts/xl-ui-test/",
    "tools/xl-commit-shim/",
)

EXCLUDE_EXACT = {
    "TODO.md",
    "docs/ui-components/kepes-katalogus.html",
    "scripts/mpc_expert_knowledge.py",
    "scripts/mpc-expert-sources.json",
    "scripts/tests/test_mpc_expert_knowledge.py",
    "docs/dsp-knowledge/mpc-expert-runtime.md",
}

EXCLUDE_NAMES = {"AGENTS.md", "CLAUDE.md"}  # at every level

# The measurement tables are evidence text and may name tickets.
TICKET_EXEMPT = {"docs/measurements/measurements.csv", "docs/measurements/README.md"}

HUNGARIAN = re.compile("[\u00e1\u00e9\u00ed\u00f3\u00f6\u0151\u00fa\u00fc\u0171\u00c1\u00c9\u00cd\u00d3\u00d6\u0150\u00da\u00dc\u0170]")
TICKET = re.compile(r"T-[0-9]{3}")


def is_excluded(rel: str) -> bool:
    if rel in EXCLUDE_EXACT or Path(rel).name in EXCLUDE_NAMES:
        return True
    return any(rel.startswith(p) for p in EXCLUDE_PREFIXES)


def tracked_files() -> list[str]:
    out = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT)
    return [p for p in out.decode("utf-8").split("\0") if p]


def copy_tree(kept: list[str], out_dir: Path) -> None:
    for rel in kept:
        src = ROOT / rel
        dst = out_dir / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        if src.is_symlink():
            dst.symlink_to(src.readlink())
        else:
            shutil.copy2(src, dst)


def check_export(kept: list[str]) -> int:
    """Export into a temporary folder and verify the public rules there. Prints each finding, returns their number."""
    problems: list[str] = []
    with tempfile.TemporaryDirectory(prefix="synthyboy-export-") as tmp:
        out_dir = Path(tmp) / "export"
        out_dir.mkdir()
        copy_tree(kept, out_dir)
        # the two checkers list the files through git
        subprocess.run(["git", "init", "-q"], cwd=out_dir, check=True)
        subprocess.run(["git", "add", "-A"], cwd=out_dir, check=True)
        for path in sorted(p for p in out_dir.rglob("*") if p.is_file() and not p.is_symlink()):
            rel = path.relative_to(out_dir).as_posix()
            if is_excluded(rel):
                problems.append(f"{rel}: an excluded path is in the export")
                continue
            try:
                text = path.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue  # binary
            for n, line in enumerate(text.splitlines(), 1):
                plain = line.replace("R\u00f6ssler", "Rossler")
                if "/Users" + "/" in line:
                    problems.append(f"{rel}:{n}: a machine path")
                if "192." + "168." in line:
                    problems.append(f"{rel}:{n}: a private network address")
                if HUNGARIAN.search(plain):
                    problems.append(f"{rel}:{n}: Hungarian text")
                if rel not in TICKET_EXEMPT and TICKET.search(line):
                    problems.append(f"{rel}:{n}: a ticket id")
        for script in ("check-doc-links.py", "check-license-headers.py"):
            result = subprocess.run([sys.executable, str(ROOT / "scripts" / script), "--root", str(out_dir)], capture_output=True, text=True)
            if result.returncode != 0:
                problems.append(f"{script} failed in the export:\n{result.stdout}{result.stderr}")
    for p in problems:
        print(f"  {p}")
    print(f"export check: {len(problems)} finding(s)")
    return len(problems)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, help="Destination directory for virgin public snapshot")
    ap.add_argument("--dry-run", action="store_true", help="Print counts and excluded files without writing")
    ap.add_argument("--check", action="store_true", help="Export into a temporary folder and verify the public rules there (exit 1 on a finding)")
    ap.add_argument("--init-git", action="store_true", help="Initialize a fresh single-commit git repo in --out")
    args = ap.parse_args()

    files = tracked_files()
    kept = [f for f in files if not is_excluded(f)]
    excluded = [f for f in files if is_excluded(f)]

    print(f"public export audit: {len(kept)} kept, {len(excluded)} excluded (total tracked: {len(files)})")
    if args.check:
        return 1 if check_export(kept) else 0
    if args.dry_run or not args.out:
        for e in excluded:
            print(f"  EXCLUDE: {e}")
        return 0

    out_dir = args.out.resolve()
    if out_dir.exists():
        print(f"ERROR: destination already exists: {out_dir}", file=sys.stderr)
        return 2
    out_dir.mkdir(parents=True)
    copy_tree(kept, out_dir)

    if args.init_git:
        subprocess.check_call(["git", "init", "-b", "main"], cwd=out_dir)
        subprocess.check_call(["git", "add", "."], cwd=out_dir)
        subprocess.check_call(["git", "commit", "-q", "-m", "Initial public release"], cwd=out_dir)

    print(f"Exported {len(kept)} files to {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
