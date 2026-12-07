#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Export a clean, single-commit virgin public repository snapshot.

Copies tracked files from HEAD into a target directory (or lists them with --dry-run),
excluding internal / dev-only files. --check exports into a temporary folder and verifies
the public rules there: no excluded path, no machine path, no private address, no
Hungarian text, no ticket id, working document links, licence headers on every source file; on the
instruction files and skills also no owner attribution, decision wording, date or private location, symlinks that resolve
(CLAUDE.md -> AGENTS.md, .claude/skills/<name> -> .agents/skills/<name>) and a valid SKILL.md frontmatter.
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
    ".claude/",  # except the symlinks to published skills, see is_excluded
    "scripts/xl-ui-test/",
    "tools/xl-commit-shim/",
)

EXCLUDE_EXACT = {
    ".agents/REVIEW.md",
    "TODO.md",
    "docs/ui-components/kepes-katalogus.html",
    "scripts/mpc_expert_knowledge.py",
    "scripts/mpc-expert-sources.json",
    "scripts/mpc-kb-repo-sync.sh",
    "scripts/tests/test_mpc_expert_knowledge.py",
    "docs/dsp-knowledge/mpc-expert-runtime.md",
}

# The instruction files (AGENTS.md at every level, CLAUDE.md as a symlink to it) and the skills are public: one source, the file in the repository.
SKILLS_DIR = ".agents/skills/"
CLAUDE_SKILLS_DIR = ".claude/skills/"

# The measurement tables are evidence text and may name tickets.
TICKET_EXEMPT = {"docs/measurements/measurements.csv", "docs/measurements/README.md"}

HUNGARIAN = re.compile("[\u00e1\u00e9\u00ed\u00f3\u00f6\u0151\u00fa\u00fc\u0171\u00c1\u00c9\u00cd\u00d3\u00d6\u0150\u00da\u00dc\u0170]")
TICKET = re.compile(r"T-[0-9]{3}")
# Instruction files and skills state current facts: no attribution to a person, no decision history, no private folder or private tool location.
INSTRUCTION_RULES = (
    (re.compile(r"\bowner\b", re.IGNORECASE), "an attribution to an owner"),
    (re.compile(r"\bdecision\b", re.IGNORECASE), "decision wording"),
    (re.compile(r"\b20[0-9]{2}-[0-9]{2}-[0-9]{2}\b"), "a date"),
    (re.compile(r"private-do-not-publish|~/\.agents|~/\.claude"), "a private location"),
)


def is_instruction_file(rel: str) -> bool:
    return Path(rel).name in ("AGENTS.md", "CLAUDE.md") or rel.startswith(SKILLS_DIR)


def is_excluded(rel: str, tracked: set[str] | None = None) -> bool:
    """A path stays private when it is listed above. `.claude/skills/<name>` is public when `.agents/skills/<name>/SKILL.md` is tracked
    (`tracked`: the set of tracked paths; None: the check is skipped and every `.claude/` path is private)."""
    if rel in EXCLUDE_EXACT:
        return True
    if rel.startswith(CLAUDE_SKILLS_DIR) and tracked is not None:
        parts = rel[len(CLAUDE_SKILLS_DIR):].split("/")
        return not (len(parts) == 1 and f"{SKILLS_DIR}{parts[0]}/SKILL.md" in tracked)
    return any(rel.startswith(p) for p in EXCLUDE_PREFIXES)


def check_text(rel: str, text: str) -> list[str]:
    """The line rules of the public export for one text file."""
    problems: list[str] = []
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
        if is_instruction_file(rel):
            for pattern, what in INSTRUCTION_RULES:
                if pattern.search(line):
                    problems.append(f"{rel}:{n}: {what}")
    return problems


def check_instruction_links(out_dir: Path, kept: list[str]) -> list[str]:
    """Symlinks resolve inside the export; CLAUDE.md is a symlink to the AGENTS.md beside it; every skill has a valid frontmatter."""
    problems: list[str] = []
    root = out_dir.resolve()
    for rel in kept:
        path = out_dir / rel
        if path.is_symlink():
            target = path.resolve()
            if not target.exists() or root not in target.parents and target != root:
                problems.append(f"{rel}: a symlink that does not resolve inside the export")
            if Path(rel).name == "CLAUDE.md" and path.readlink() != Path("AGENTS.md"):
                problems.append(f"{rel}: CLAUDE.md must be a symlink to AGENTS.md")
        elif Path(rel).name == "CLAUDE.md":
            problems.append(f"{rel}: CLAUDE.md must be a symlink to AGENTS.md")
        if rel.startswith(SKILLS_DIR) and Path(rel).name == "SKILL.md":
            name = Path(rel).parent.name
            head = path.read_text(encoding="utf-8").split("---")
            front = head[1] if len(head) > 2 and head[0].strip() == "" else ""
            if f"name: {name}\n" not in front or "description: " not in front:
                problems.append(f"{rel}: the frontmatter needs `name: {name}` and a description")
            if not (out_dir / ".claude" / "skills" / name).is_symlink():
                problems.append(f"{rel}: no .claude/skills/{name} symlink in the export")
    return problems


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
        tracked = set(kept)
        for path in sorted(p for p in out_dir.rglob("*") if p.is_file() and not p.is_symlink()):
            rel = path.relative_to(out_dir).as_posix()
            if is_excluded(rel, tracked):
                problems.append(f"{rel}: an excluded path is in the export")
                continue
            try:
                text = path.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue  # binary
            problems.extend(check_text(rel, text))
        problems.extend(check_instruction_links(out_dir, kept))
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
    tracked = set(files)
    kept = [f for f in files if not is_excluded(f, tracked)]
    excluded = [f for f in files if is_excluded(f, tracked)]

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
