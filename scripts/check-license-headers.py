#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: check-license-headers.py [--root DIR] [--fix]

Every tracked source file (*.h *.c *.cpp *.inc *.py *.sh *.cmake CMakeLists.txt) carries the two header lines
`Copyright (C) 2026 Safian Szabolcs` and `SPDX-License-Identifier: AGPL-3.0-or-later` in its comment syntax.
Lists the files that lack one of them (exit 1). With --fix the missing line(s) are inserted after the shebang and the
first description comment line, or at the top; a second run changes nothing. The areas other people's code lives in
(skin/, generated or imported material) are skipped: see SKIP below.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

COPYRIGHT = "Copyright (C) 2026 Safian Szabolcs"
SPDX = "SPDX-License-Identifier: AGPL-3.0-or-later"
SUFFIXES = (".h", ".c", ".cpp", ".inc", ".py", ".sh", ".cmake")
SKIP = ("skin/", "content/", "tools/xl-commit-shim/")


def tracked_sources(root: Path):
    out = subprocess.run(["git", "-C", str(root), "ls-files"], capture_output=True, text=True, check=True).stdout.splitlines()
    for name in out:
        if name.startswith(SKIP):
            continue
        if name.endswith(SUFFIXES) or Path(name).name == "CMakeLists.txt":
            yield name


def comment_prefix(name: str) -> str:
    return "//" if name.endswith((".h", ".c", ".cpp", ".inc")) else "#"


def fixed_text(name: str, text: str) -> str:
    prefix = comment_prefix(name)
    lines = text.split("\n")
    missing = [f"{prefix} {line}" for line in (COPYRIGHT, SPDX) if line not in text]
    at = 1 if lines and lines[0].startswith("#!") else 0
    already_copyright = any(COPYRIGHT in line for line in lines[:12])
    if already_copyright:
        at = next(i for i, line in enumerate(lines[:12]) if COPYRIGHT in line) + (1 if SPDX not in text else 0)
        missing = [m for m in missing if SPDX in m]
    elif at < len(lines) and lines[at].startswith(prefix) and not re.match(rf"^{re.escape(prefix)}\s*(SPDX|Copyright)", lines[at]):
        at += 1
    return "\n".join(lines[:at] + missing + lines[at:])


def main() -> int:
    parser = argparse.ArgumentParser(description="Check (and with --fix add) the licence header lines of the tracked source files.")
    parser.add_argument("--root", default=str(Path(__file__).resolve().parent.parent), help="repository root (default: the parent of scripts/)")
    parser.add_argument("--fix", action="store_true", help="insert the missing header lines")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    bad = []
    for name in tracked_sources(root):
        path = root / name
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        head = "\n".join(text.splitlines()[:40])  # the header comment (a long file description may stand above the two lines), not a mention further down
        if COPYRIGHT in head and SPDX in head:
            continue
        bad.append(name)
        if args.fix:
            path.write_text(fixed_text(name, text), encoding="utf-8")
    for name in bad:
        print(name)
    print(f"check-license-headers: {len(bad)} file(s) {'fixed' if args.fix else 'without both header lines'}")
    return 0 if args.fix or not bad else 1


if __name__ == "__main__":
    sys.exit(main())
