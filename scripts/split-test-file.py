#!/usr/bin/env python3
# SynthyBoy - splits one C++ test file into one file per area plus a shared header, without changing a test.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: split-test-file.py SOURCE.cpp --common HEADER.h --group NAME=REGEX [--group NAME=REGEX ...] --rest NAME
                          [--title NAME=TEXT ...] [--dry-run]

SOURCE.cpp is a test file of the core runner: a preamble (comment, includes, using), then `TEST (name)` cases with helper code between them.
Every TEST goes to SOURCE_<NAME>.cpp of the first group whose REGEX matches its name (re.search), the others to the --rest group. The comment
lines that stand directly above a TEST move with it. A helper block (the code between two cases) goes
  - to the file of the one group that uses it,
  - to HEADER.h (in the folder of SOURCE) when two or more groups use it,
  - to the file of the next TEST when none does.
"Uses" is decided by name: the names a block declares outside function bodies and parameter lists, looked up in the cases of a group and in the
blocks that group already needs. A name the script misses shows as a compile error, never as a changed test. The order inside every file is the order
of SOURCE. SOURCE.cpp is deleted; --title gives the first comment line of a group file (default: the first line of SOURCE with the group name).
Prints one line per written file (cases, helper blocks). --dry-run writes nothing. Exit 1 when SOURCE has no TEST or a block has unbalanced braces.
"""
import argparse
import re
import sys
from pathlib import Path

KEYWORDS = set("""alignas alignof auto bool break case catch char class const constexpr const_cast continue decltype default delete do double
dynamic_cast else enum explicit extern false float for friend goto if inline int long mutable namespace new noexcept nullptr operator private
protected public register reinterpret_cast return short signed sizeof static static_assert static_cast struct switch template this throw true try
typedef typeid typename union unsigned using virtual void volatile while override final""".split())
IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


def strip_comments_and_strings(text):
    """Comments, string and character literals become spaces (the line structure stays)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif text.startswith('R"', i):
            m = re.match(r'R"([^(]*)\(', text[i:])
            end = text.find(")" + m.group(1) + '"', i) if m else -1
            j = n if end < 0 else end + len(m.group(1)) + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(" ")
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def declared_names(code):
    """The identifiers a helper block declares: outside function bodies (brace depth 0, or 1 inside a namespace block) and outside parentheses,
    not next to `::`; plus the members of an enum."""
    names = set()
    depth = paren = 0
    base = []          # brace depths opened by `namespace ... {`
    enum_at = None     # brace depth of an open enum body
    pending_namespace = pending_enum = False
    i, n = 0, len(code)
    while i < n:
        c = code[i]
        if c == "{":
            depth += 1
            if pending_namespace:
                base.append(depth)
            elif pending_enum:
                enum_at = depth
            pending_namespace = pending_enum = False
        elif c == "}":
            if base and base[-1] == depth:
                base.pop()
            if enum_at == depth:
                enum_at = None
            depth -= 1
        elif c == "(":
            paren += 1
        elif c == ")":
            paren -= 1
        elif c == ";":
            pending_namespace = pending_enum = False
        else:
            m = IDENT.match(code, i)
            if m:
                word = m.group(0)
                i = m.end()
                if word == "namespace":
                    pending_namespace = True
                elif word == "enum":
                    pending_enum = True
                at_scope = depth == len(base)
                in_enum = enum_at is not None and depth == enum_at
                if word not in KEYWORDS and (in_enum or (at_scope and paren == 0)):
                    before = code[:m.start()].rstrip()
                    after = code[i:].lstrip()
                    if not before.endswith("::") and not after.startswith("::"):
                        names.add(word)
                continue
        i += 1
    return names


def balanced(code):
    return code.count("{") == code.count("}")


def parse(lines):
    """Returns (preamble lines, items); an item is ("test", name, lines) or ("block", None, lines)."""
    first = next((i for i, line in enumerate(lines) if line.startswith("TEST (") or line.startswith("namespace") or line.startswith("static ")), None)
    if first is None:
        sys.exit("split-test-file.py: no TEST and no helper in the file")
    while first > 0 and lines[first - 1].startswith("//"):   # the comment of the first block or case
        first -= 1
    preamble, items, i = lines[:first], [], first
    block = []
    while i < len(lines):
        m = re.match(r"TEST \((\w+)\)", lines[i])
        if not m:
            block.append(lines[i])
            i += 1
            continue
        lead = []
        while block and block[-1].startswith("//"):
            lead.insert(0, block.pop())
        if any(line.strip() for line in block):
            items.append(("block", None, block))
        block = []
        j = i
        while lines[j].rstrip("\n") != "}":
            j += 1
        items.append(("test", m.group(1), lead + lines[i:j + 1]))
        i = j + 1
    if any(line.strip() for line in block):
        items.append(("block", None, block))
    return preamble, items


def trimmed(lines):
    while lines and not lines[0].strip():
        lines = lines[1:]
    while lines and not lines[-1].strip():
        lines = lines[:-1]
    return lines


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source")
    parser.add_argument("--common", required=True)
    parser.add_argument("--group", action="append", default=[], metavar="NAME=REGEX")
    parser.add_argument("--rest", required=True)
    parser.add_argument("--title", action="append", default=[], metavar="NAME=TEXT")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    source = Path(args.source)
    lines = source.read_text(encoding="utf-8").splitlines(keepends=True)
    preamble, items = parse(lines)
    groups = [(g.split("=", 1)[0], re.compile(g.split("=", 1)[1])) for g in args.group]
    order = [name for name, _ in groups] + ([args.rest] if args.rest not in [name for name, _ in groups] else [])
    titles = dict(t.split("=", 1) for t in args.title)

    def group_of(test):
        return next((name for name, pattern in groups if pattern.search(test)), args.rest)

    owner = [None] * len(items)          # group name, or "" for the shared header
    tokens = {name: set() for name in order}
    blocks = []
    forced = set()
    for index, (kind, name, body) in enumerate(items):
        code = strip_comments_and_strings("".join(body))
        if kind == "test":
            owner[index] = group_of(name)
            tokens[owner[index]] |= set(IDENT.findall(code))
        else:
            if not balanced(code):
                sys.exit("split-test-file.py: unbalanced braces in the helper block that starts with: " + next(l for l in body if l.strip()).rstrip())
            blocks.append((index, declared_names(code), set(IDENT.findall(code))))
            if any(line.startswith("using namespace") for line in body):   # every file needs it
                forced.add(index)

    users = {index: set() for index, _, _ in blocks}
    changed = True
    while changed:                        # a block a group needs brings the blocks it uses itself
        changed = False
        for index, names, used in blocks:
            for group in order:
                if group not in users[index] and names & tokens[group]:
                    users[index].add(group)
                    tokens[group] |= used
                    changed = True
    for index, _, _ in blocks:
        if len(users[index]) >= 2 or index in forced:
            owner[index] = ""
        elif len(users[index]) == 1:
            owner[index] = next(iter(users[index]))
        else:
            owner[index] = next((owner[k] for k in range(index + 1, len(items)) if items[k][0] == "test"), args.rest)

    head = [line for line in preamble if line.startswith("//")]
    licence = [line for line in head if "Copyright" in line or "SPDX" in line]
    first_line = head[0].rstrip("\n") if head else "// " + source.stem
    rest_of_preamble = trimmed([line for line in preamble if line not in head])
    written = []

    shared = [items[i][2] for i in range(len(items)) if owner[i] == ""]
    common = source.parent / args.common
    text = [f"{first_line.split(':')[0].rstrip(',')}: the includes and the helpers that more than one file of {source.stem}_*.cpp uses.\n"] + licence + ["#pragma once\n", "\n"]
    text += rest_of_preamble
    for body in shared:
        text += ["\n"] + trimmed(body)
    written.append((common, "".join(text), 0, len(shared)))

    for group in order:
        mine = [i for i in range(len(items)) if owner[i] == group]
        cases = sum(1 for i in mine if items[i][0] == "test")
        if not cases:
            continue
        text = [titles.get(group, f"{first_line.split(':')[0].rstrip(',')}, {group}.") + "\n"] + licence + ["\n", f'#include "{args.common}"\n']
        for i in mine:
            text += ["\n"] + trimmed(items[i][2])
        written.append((source.with_name(f"{source.stem}_{group}.cpp"), "".join(text), cases, len(mine) - cases))

    total = sum(1 for kind, _, _ in items if kind == "test")
    if sum(cases for _, _, cases, _ in written) != total:
        sys.exit("split-test-file.py: internal error, a case was lost")
    for path, text, cases, helpers in written:
        print(f"{path.name}: {cases} case(s), {helpers} helper block(s), {text.count(chr(10))} lines")
        if not args.dry_run:
            path.write_text(text, encoding="utf-8")
    if not args.dry_run:
        source.unlink()


if __name__ == "__main__":
    main()
