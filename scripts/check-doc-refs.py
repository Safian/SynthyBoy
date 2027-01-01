#!/usr/bin/env python3
# SynthyBoy - checks that the files and code names the documents mention in backticks exist.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/check-doc-refs.py [--root DIR] [--paths-only] [FILE.md ...]

Reads the tracked Markdown files (or the named ones) and takes every `backticked` text outside fenced code blocks:
  path    it has a slash and a file suffix, or ends in a slash: the file or folder must exist (as written, relative to the repository root,
          to the document, or as the unique tail of a tracked path); glob characters and <placeholders> are matched as patterns
  name    a code name: Class::member, kConstant, a name followed by `()` or ` ()`, or a CMake / ctest target `synthyboy_...`:
          the name must occur in a tracked source file (not in a Markdown file)
Paths of an installed package (VST/, Content/, Presets/), of the workspace folder and action names of the host's skin format are not checked.
Files of the MPC plugin SDK and names of the host's own code (juce::) are not checked either; a page whose paths describe a tree outside the
repository says so with the comment line `<!-- check-doc-refs: the paths of this page are outside the repository -->` (its code names are still checked).
Everything else in backticks (values, shell commands, keys, words) is not checked. Generated pages and the manual are skipped.
Prints `FILE:LINE: path|name TEXT` for each miss and exits 1; one summary line and exit 0 when there is none.
"""
import argparse
import fnmatch
import os
import re
import subprocess
import sys
from pathlib import Path

SKIP = ("TODO.md", "SynthyBoy-review-2026-12.md", "SynthyBoyVST-review.md", "docs/usermanual/", "docs/measurements/README.md", "docs/dsp-knowledge/host-parameters.md", "docs/screens/", "presets/")
SUFFIX = re.compile(r"\.(cpp|h|c|inc|py|sh|json|md|txt|cmake|csv|png|jpg|yml|lock|xml|pl|scl|kbm|tun|wav|flac|so|sbwt|xpl)$")
PATH_CHARS = re.compile(r"^[\w./<>*\-+{},\[\]]+$")
NAME = re.compile(r"^(?:[A-Za-z_]\w*::)+~?[A-Za-z_]\w*(?: ?\(.*\))?$|^k[A-Z]\w+$|^[A-Za-z_]\w*(?:::\w+)* ?\(\)$|^synthyboy_[a-z0-9_]+$")
TICK = re.compile(r"`([^`\n]+)`")
PACKAGE = ("VST/", "Content/", "Presets/", "SynthyBoy/", ".hw-local/")   # the layout of an installed package and the workspace folder beside the repository
EXTERNAL = ("docs/NOTES.md", "docs/PORTING.md", "docs/SDK-PORTING.md", "docs/presets.md", "docs/ui-reference.md", "docs/host-contract.md", "framework/", "wrapper/", "tools/release.py", "tools/validate.py", "tools/host-sim/", "plugin-manager/", "skin-studio-2/", "docs/SKIN_VARIANTS.md", "src/common/dsp/")   # files of the MPC plugin SDK and the Open MPC tools
OUTSIDE = "<!-- check-doc-refs: the paths of this page are outside the repository -->"
HOST_ACTION = re.compile(r"^[A-Z][A-Za-z]*(\[\])?/([\w<>]+/)*$")   # an action name of the host's skin format, e.g. IndexedEnabling/1/2/


def tracked(root: Path):
    out = subprocess.run(["git", "-C", str(root), "ls-files"], capture_output=True, text=True, check=True).stdout.splitlines()
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--paths-only", action="store_true")
    parser.add_argument("files", nargs="*")
    args = parser.parse_args()
    root = Path(args.root)
    files = tracked(root)
    file_set = set(files)
    folders = {str(parent) for name in files for parent in Path(name).parents}
    tails = {}
    for name in files:
        parts = name.split("/")
        for start in range(len(parts)):
            tails.setdefault("/".join(parts[start:]), set()).add(name)
    for folder in folders:
        parts = folder.split("/")
        for start in range(len(parts)):
            tails.setdefault("/".join(parts[start:]), set()).add(folder)
    candidates_for_patterns = file_set | folders

    def path_exists(text: str, doc: str) -> bool:
        clean = text.rstrip("/")
        clean = clean[2:] if clean.startswith("./") else clean
        clean = re.sub(r"[:#]L?\d+.*$", "", clean)
        if not clean:
            return True
        pattern = re.sub(r"<[^>]*>|\{[^}]*\}|\[[^\]]*\]", "*", clean)
        candidates = [clean, os.path.normpath(str(Path(doc).parent / clean))]
        if any(c in file_set or c in folders for c in candidates) or clean in tails:
            return True
        if "*" in pattern or "?" in pattern:
            relative = os.path.normpath(str(Path(doc).parent / pattern))
            return any(fnmatch.fnmatch(name, pattern) or fnmatch.fnmatch(name, "*/" + pattern) or fnmatch.fnmatch(name, relative) for name in candidates_for_patterns)
        return (root / clean).exists()

    def unresolved_names(requested):
        # NAME yields single word tokens after removing qualifiers and signatures.
        # Scan each source once, keeping only the requested names still missing.
        word = re.compile(r"\w+")
        for name in files:
            if not requested:
                break
            if not SUFFIX.search(name) or name.endswith((".md", ".png", ".jpg", ".wav", ".flac", ".so")):
                continue
            try:
                with (root / name).open(encoding="utf-8", errors="replace") as source:
                    for line in source:
                        requested.difference_update(word.findall(line))
            except OSError:
                continue
        return requested

    docs = args.files or [name for name in files if name.endswith(".md") and not name.startswith(SKIP)]
    references = []
    for doc in docs:
        fenced = False
        body = (root / doc).read_text(encoding="utf-8")
        outside = OUTSIDE in body
        for number, line in enumerate(body.splitlines(), 1):
            if line.lstrip().startswith("```"):
                fenced = not fenced
                continue
            if fenced:
                continue
            for text in TICK.findall(line):
                text = text.strip()
                if " " not in text and PATH_CHARS.match(text) and "/" in text and (SUFFIX.search(re.sub(r"[:#]L?\d+.*$", "", text)) or text.endswith("/")) \
                        and not text.startswith(("/", "http", "~", "$", "<")):
                    if outside or text.startswith(PACKAGE) or text.startswith(EXTERNAL) or HOST_ACTION.match(text):
                        continue
                    if not path_exists(text, doc):
                        references.append((None, f"{doc}:{number}: path {text}"))
                elif not args.paths_only and NAME.match(text) and "juce::" not in text:
                    if text.startswith("synthyboy_py_") and f"scripts/tests/test_{text[len('synthyboy_py_'):]}.py" in file_set:
                        continue
                    last = re.sub(r" ?\(.*\)$", "", text).split("::")[-1].lstrip("~")
                    references.append((last, f"{doc}:{number}: name {text}"))
    missing = unresolved_names({key for key, _ in references if key})
    misses = [message for key, message in references if key is None or key in missing]
    for message in misses:
        print(message)
    if misses:
        return 1
    print(f"check-doc-refs: {len(docs)} document(s), every backticked file and code name exists")
    return 0


if __name__ == "__main__":
    sys.exit(main())
