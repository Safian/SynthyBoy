#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Export a clean, single-commit virgin public repository snapshot.

Copies files from one committed Git tree (HEAD by default), excluding internal
and development files. The staged export is validated before it becomes visible
at the destination. --check validates without creating an output.
The public rules check for machine paths, private network addresses,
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

PUBLIC_REPO = "Safian/SynthyBoy"

EXCLUDE_PREFIXES = (
    ".claude/",  # except the symlinks to published skills, see is_excluded
    "tools/xl-commit-shim/",
)

EXCLUDE_EXACT = {
    "TODO.md",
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
# Every public file states current facts: no date and no folder of the private evidence store (measurement rows are evidence text and may carry a date).
DATE = re.compile(r"\b20[0-9]{2}-[0-9]{2}-[0-9]{2}\b")
PRIVATE_STORE = re.compile(r"\.hw-local/(?:mpc-perf|mpc-ui-plans|design-refs|wavetable-lab)|private-do-not-" + "publish")
EVIDENCE_PREFIXES = ("docs/measurements/",)
PROSE_AND_SOURCE = (".md", ".txt", ".cpp", ".h", ".c", ".inc", ".py", ".sh", ".cmake")
# Instruction files and skills state current facts: no attribution to a person, no decision history, no private folder or private tool location.
INSTRUCTION_RULES = (
    (re.compile(r"\bowner\b", re.IGNORECASE), "an attribution to an owner"),
    (re.compile(r"\bdecision\b", re.IGNORECASE), "decision wording"),
    (re.compile(r"\b20[0-9]{2}-[0-9]{2}-[0-9]{2}\b"), "a date"),
    (re.compile(r"private-do-not-" + r"publish|~/\.agents|~/\.claude"), "a private location"),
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
        if PRIVATE_STORE.search(line) and not rel.startswith(EVIDENCE_PREFIXES):
            problems.append(f"{rel}:{n}: a private evidence folder")
        if DATE.search(line) and rel.endswith(PROSE_AND_SOURCE) and not rel.startswith(EVIDENCE_PREFIXES) and not is_instruction_file(rel):
            problems.append(f"{rel}:{n}: a date")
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


def commit_files(commit: str) -> dict[str, tuple[bytes, bytes]]:
    listing = subprocess.check_output(["git", "ls-tree", "-r", "-z", commit], cwd=ROOT)
    files = {}
    for entry in listing.split(b"\0"):
        if entry:
            metadata, name = entry.split(b"\t", 1)
            mode, _, oid = metadata.split()
            files[name.decode("utf-8")] = (mode, oid)
    return files


def copy_tree(files: dict[str, tuple[bytes, bytes]], out_dir: Path) -> None:
    with subprocess.Popen(["git", "cat-file", "--batch"], cwd=ROOT,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as blobs:
        assert blobs.stdin is not None and blobs.stdout is not None
        for rel, (mode, oid) in files.items():
            if mode not in (b"100644", b"100755", b"120000"):
                raise ValueError(f"{rel}: unsupported Git tree mode {mode.decode()}")
            blobs.stdin.write(oid + b"\n")
            blobs.stdin.flush()
            header = blobs.stdout.readline().split()
            if len(header) != 3 or header[:2] != [oid, b"blob"]:
                raise ValueError(f"{rel}: could not read committed blob")
            size = int(header[2])
            data = blobs.stdout.read(size)
            if len(data) != size or blobs.stdout.read(1) != b"\n":
                raise ValueError(f"{rel}: incomplete committed blob")
            dst = out_dir / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            if mode == b"120000":
                dst.symlink_to(data.decode("utf-8"))
            else:
                dst.write_bytes(data)
                dst.chmod(int(mode[-3:], 8))
        blobs.stdin.close()
        if blobs.wait():
            raise ValueError("could not read the committed tree")


def private_repos() -> list[str]:
    """The repository this export is made from, when it is not the public one: no public file may link it."""
    origin = subprocess.run(["git", "remote", "get-url", "origin"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    match = re.search(r"github[^/:]*[/:]([^/]+/[^/]+?)(?:\.git)?$", origin)
    return [match.group(1)] if match and match.group(1) != PUBLIC_REPO else []


def check_export(out_dir: Path, files: dict[str, tuple[bytes, bytes]], offline: bool = False) -> int:
    """Validate the staged export and its index. The checked directory is the output."""
    problems: list[str] = []
    subprocess.run(["git", "init", "-q", "-b", "main"], cwd=out_dir, check=True)
    subprocess.run(["git", "add", "-f", "-A"], cwd=out_dir, check=True)
    indexed = subprocess.check_output(["git", "ls-files", "--stage", "-z"], cwd=out_dir)
    expected = {mode + b" " + oid + b" 0\t" + rel.encode("utf-8")
                for rel, (mode, oid) in files.items()}
    if set(indexed.split(b"\0")) - {b""} != expected:
        problems.append("the export index differs from the selected commit files")
    for rel, (mode, _) in files.items():
        if mode == b"120000":
            continue
        try:
            text = (out_dir / rel).read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue  # binary
        problems.extend(check_text(rel, text))
    problems.extend(check_instruction_links(out_dir, list(files)))
    links = ["check-public-links.py", "--self", PUBLIC_REPO] + [a for repo in private_repos() for a in ("--private", repo)]
    if offline:
        links.append("--offline")
    for script, *options in (["check-doc-links.py"], ["check-license-headers.py"], links):
        result = subprocess.run([sys.executable, str(out_dir / "scripts" / script),
                                 "--root", str(out_dir), *options], capture_output=True, text=True)
        if result.returncode != 0:
            problems.append(f"{script} failed in the export:\n{result.stdout}{result.stderr}")
    for p in problems:
        print(f"  {p}")
    print(f"export check: {len(problems)} finding(s)")
    return len(problems)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ref", default="HEAD", help="Commit or ref to export (default: HEAD)")
    ap.add_argument("--out", type=Path, help="Destination directory for virgin public snapshot")
    ap.add_argument("--dry-run", action="store_true", help="Print counts and excluded files without writing")
    ap.add_argument("--check", action="store_true", help="Export into a temporary folder and verify the public rules there (exit 1 on a finding)")
    ap.add_argument("--init-git", action="store_true", help="Initialize a fresh single-commit git repo in --out")
    ap.add_argument("--offline", action="store_true", help="Do not fetch external links (tests); a release runs without it")
    args = ap.parse_args()

    commit = subprocess.check_output(
        ["git", "rev-parse", "--verify", "--end-of-options", args.ref + "^{commit}"],
        cwd=ROOT, text=True,
    ).strip()
    files = commit_files(commit)
    tracked = set(files)
    kept = {rel: entry for rel, entry in files.items() if not is_excluded(rel, tracked)}
    excluded = [f for f in files if is_excluded(f, tracked)]

    print(f"public export audit: {len(kept)} kept, {len(excluded)} excluded (total tracked: {len(files)})")
    if not args.check and (args.dry_run or not args.out):
        for e in excluded:
            print(f"  EXCLUDE: {e}")
        return 0

    out_dir = None if args.check else args.out.absolute()
    if out_dir is not None:
        if out_dir.exists() or out_dir.is_symlink():
            print(f"ERROR: destination already exists: {out_dir}", file=sys.stderr)
            return 2
        out_dir.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="synthyboy-export-", dir=out_dir.parent if out_dir else None) as tmp:
        staged = Path(tmp) / "export"
        staged.mkdir()
        copy_tree(kept, staged)
        if check_export(staged, kept, args.offline):
            return 1
        if out_dir is None:
            return 0
        if args.init_git:
            # Local hooks must not alter the index after it has passed validation.
            subprocess.check_call(["git", "-c", f"core.hooksPath={Path(tmp) / 'no-hooks'}",
                                   "commit", "-q", "-m", "Initial public release"], cwd=staged)
        else:
            shutil.rmtree(staged / ".git")
        staged.rename(out_dir)

    print(f"Exported {len(kept)} files to {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
