#!/usr/bin/env python3
# SynthyBoy - checks that the core's OS headers, threads and process-wide state are only where docs/ARCHITECTURE.md lists them.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/check-core-seams.py [--list] [--root DIR]

Scans the sources of core/ (not its tests and benchmarks) for three things:
  os      an operating system header (<unistd.h>, <fcntl.h>, <sys/...>, <linux/...>, <mach/...>, <dispatch/...>, <pthread.h>, <windows.h>, ...)
  thread  a thread the core starts (std::thread, std::async, pthread_create)
  state   process-wide mutable state: a namespace-scope variable named g_x / gX, or a function-local static that is not const
Every file with a finding must be named (as `core/...` in backticks) in the section "Process-wide state and OS seams" of docs/ARCHITECTURE.md,
and every file named there must still have a finding. Prints the files that break either rule and exits 1; one summary line and exit 0 otherwise.
--list prints every finding (kind, file, line) and exits 0.
"""
import argparse
import re
import sys
from pathlib import Path

SECTION = "Process-wide state and OS seams"
OS_HEADER = re.compile(r'^\s*#\s*include\s*<(unistd|fcntl|pthread|dirent|dlfcn|windows|io|sched|semaphore|signal|poll)\.h>'
                       r'|^\s*#\s*include\s*<(sys|linux|mach|dispatch|os)/')
THREAD = re.compile(r'\bstd::thread\b(?!::hardware_concurrency)|\bstd::async\b|\bpthread_create\b')
GLOBAL = re.compile(r'^(?:static\s+)?(?!return\b|using\b|typedef\b|extern\b)[A-Za-z_][\w:<>,\s\*&]*?\s(g_\w+|g[A-Z]\w*)\s*(\{[^()]*\}|=[^=][^()]*)?;')
LOCAL_STATIC = re.compile(r'^\s+static\s+(?!const\b|constexpr\b|inline\b|thread_local\s+const\b)[A-Za-z_][\w:<>,\s\*&]*?\s\w+\s*(\{[^;]*\}|=[^;]*)?;')
SKIP_PARTS = {"tests", "bench"}


def findings(root: Path):
    out = []
    for path in sorted((root / "core").rglob("*")):
        if path.suffix not in (".cpp", ".h", ".c", ".inc") or SKIP_PARTS & set(path.relative_to(root).parts):
            continue
        in_class_depth = 0
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            code = line.split("//", 1)[0]
            if OS_HEADER.search(code):
                out.append(("os", path, number))
            if THREAD.search(code):
                out.append(("thread", path, number))
            if GLOBAL.search(code) or (LOCAL_STATIC.search(code) and "(" not in code.split("=")[0].split("{")[0]):
                out.append(("state", path, number))
    return out


def listed(root: Path):
    text = (root / "docs" / "ARCHITECTURE.md").read_text(encoding="utf-8")
    start = text.find(SECTION)
    if start < 0:
        sys.exit(f"check-core-seams: docs/ARCHITECTURE.md has no section \"{SECTION}\"")
    end = text.find("\n#", start)
    return set(re.findall(r"`(core/[^`\s]+)`", text[start:end if end > 0 else len(text)]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--root", default=str(Path(__file__).resolve().parent.parent))
    args = parser.parse_args()
    root = Path(args.root)
    found = findings(root)
    if args.list:
        for kind, path, number in found:
            print(f"{kind:<6} {path.relative_to(root)}:{number}")
        return 0
    files = {str(path.relative_to(root)) for _, path, _ in found}
    names = listed(root)
    bad = False
    for name in sorted(files - names):
        kinds = sorted({kind for kind, path, _ in found if str(path.relative_to(root)) == name})
        print(f"check-core-seams: {name} has {', '.join(kinds)} and is not listed in docs/ARCHITECTURE.md \"{SECTION}\"")
        bad = True
    for name in sorted(names - files):
        print(f"check-core-seams: {name} is listed in docs/ARCHITECTURE.md \"{SECTION}\" and has no finding: remove it from the list")
        bad = True
    if bad:
        return 1
    print(f"check-core-seams: {len(files)} file(s) with OS headers, threads or process-wide state, all listed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
