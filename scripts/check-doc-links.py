#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: check-doc-links.py [--root DIR]

Lists the relative links and image references of the tracked *.md files (inline `[text](target)` and `![alt](target)`) whose target does not exist.
Absolute URLs, `mailto:` and pure `#anchor` links are skipped; a `#fragment` or `?query` after a path is ignored; links inside code fences and
inline code are skipped. DIR is the repository root (default: the parent of scripts/); only files `git ls-files` tracks are read.
Prints one `file:line: target` per broken link and exits 1 when there is any, 0 otherwise (one summary line).
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote

LINK = re.compile(r"!?\[[^\]]*\]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")
INLINE_CODE = re.compile(r"`[^`]*`")
SKIP_PREFIXES = ("http://", "https://", "mailto:", "ftp://", "tel:", "data:")


def tracked_markdown(root: Path):
    out = subprocess.run(["git", "-C", str(root), "ls-files", "*.md"], capture_output=True, text=True, check=True).stdout
    return [root / line for line in out.splitlines() if line]


def broken_links(root: Path):
    broken = []
    for md in tracked_markdown(root):
        if not md.is_file():
            continue
        in_fence = False
        for number, line in enumerate(md.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            if line.lstrip().startswith(("```", "~~~")):
                in_fence = not in_fence
                continue
            if in_fence:
                continue
            for match in LINK.finditer(INLINE_CODE.sub("", line)):
                target = match.group(1)
                if target.startswith(SKIP_PREFIXES) or target.startswith("#"):
                    continue
                path = unquote(re.split(r"[#?]", target, maxsplit=1)[0])
                if not path:
                    continue
                resolved = (root / path.lstrip("/")) if path.startswith("/") else (md.parent / path)
                if not resolved.exists():
                    broken.append(f"{md.relative_to(root)}:{number}: {target}")
    return broken


def main() -> int:
    parser = argparse.ArgumentParser(description="List broken relative links of the tracked markdown files.")
    parser.add_argument("--root", default=str(Path(__file__).resolve().parent.parent), help="repository root (default: the parent of scripts/)")
    args = parser.parse_args()
    broken = broken_links(Path(args.root).resolve())
    for entry in broken:
        print(entry)
    print(f"check-doc-links: {len(broken)} broken link(s)")
    return 1 if broken else 0


if __name__ == "__main__":
    sys.exit(main())
