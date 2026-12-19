#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/check-overlay-text-faces.py [--fix] [DIR...]
Checks that every overlay text call (textCentered / textLeft / textRight of shell-mpc/ui/core.h) passes the type face of its size token as the sixth
argument: a size built on fTitle / fValue / fLabel / fItem / fSmall takes faceTitle / faceValue / faceLabel / faceItem / faceSmall of the same theme
object (shell-mpc/ui/theme.h). A call whose size is no theme token keeps the default face when its line ends in a `// face: bold (reason)` comment.
DIR defaults to shell-mpc/ui and shell-mpc/overlay. --fix appends the missing face (and the default minimum size 8.0f where the call has none).
Prints one line per call without a face; exit 1 when there is one."""
import re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CALL = re.compile(r"\btext(?:Centered|Left|Right) \(")
TOKEN = re.compile(r"\b(\w+)\.f(Title|Value|Label|Item|Small)\b")
EXEMPT = re.compile(r"//\s*face: bold \(.+\)")
PAIRS = {"(": ")", "{": "}", "[": "]"}


def arguments(text, start):
    """The top-level arguments of the call whose opening parenthesis is at text[start], and the index of its closing parenthesis."""
    args, depth, begin, i = [], 0, start + 1, start
    while i < len(text):
        ch = text[i]
        if ch in "\"'":
            i += 1
            while text[i] != ch:
                i += 2 if text[i] == "\\" else 1
        elif ch in PAIRS:
            depth += 1
        elif ch in PAIRS.values():
            depth -= 1
            if depth == 0:
                args.append(text[begin:i].strip())
                return args, i
        elif ch == "," and depth == 1:
            args.append(text[begin:i].strip())
            begin = i + 1
        i += 1
    raise ValueError("unterminated call")


def scan(path, fix):
    text = path.read_text(encoding="utf-8")
    problems, edits = [], []
    for match in CALL.finditer(text):
        line_start = text.rfind("\n", 0, match.start()) + 1
        if re.search(r"\bfloat\s+$", text[line_start:match.start()]):
            continue  # the definition
        args, close = arguments(text, match.end() - 1)
        if len(args) >= 6:
            continue
        line_end = text.find("\n", close)
        if EXEMPT.search(text[close:line_end if line_end >= 0 else len(text)]):
            continue
        where = f"{path.relative_to(ROOT)}:{text.count(chr(10), 0, match.start()) + 1}"
        token = TOKEN.search(args[2]) if len(args) >= 4 else None
        if not token:
            problems.append(f"{where}: size is no theme token; pass a face or end the line with `// face: bold (reason)`")
        elif fix:
            edits.append((close, ("" if len(args) == 5 else ", 8.0f") + f", {token.group(1)}.face{token.group(2)}"))
        else:
            problems.append(f"{where}: missing {token.group(1)}.face{token.group(2)}")
    for close, addition in reversed(edits):
        text = text[:close] + addition + text[close:]
    if edits:
        path.write_text(text, encoding="utf-8")
    return problems, len(edits)


def main(argv):
    if "-h" in argv or "--help" in argv:
        print(__doc__)
        return 0
    fix = "--fix" in argv
    dirs = [Path(a).resolve() for a in argv if not a.startswith("-")] or [ROOT / "shell-mpc/ui", ROOT / "shell-mpc/overlay"]
    problems, fixed = [], 0
    for directory in dirs:
        for path in sorted(p for p in directory.rglob("*") if p.suffix in (".h", ".cpp")):
            found, count = scan(path, fix)
            problems += found
            fixed += count
    print("\n".join(problems) if problems else f"check-overlay-text-faces: ok{f', {fixed} call(s) fixed' if fix else ''}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
