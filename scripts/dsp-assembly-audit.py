#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Rank static ARM disassembly candidates, not measured cycle costs.

Pass --disassembly for saved GNU/LLVM objdump output, or --binary and
--objdump for a target-compatible disassembler. No code is modified.
"""
import argparse
import collections
import json
import re
import subprocess
from pathlib import Path

FUNCTION = re.compile(r"^\s*[0-9a-fA-F]+\s+<(.+)>:\s*$")
# GNU dumps use one word per instruction; LLVM dumps may use individual bytes.
INSTRUCTION = re.compile(r"^\s*[0-9a-fA-F]+:\s+(?:(?:[0-9a-fA-F]{2}|[0-9a-fA-F]{4}|[0-9a-fA-F]{8})\s+)+([a-zA-Z][\w.]*)\s*(.*)$")
LIBM = re.compile(r"\b(?:sinf?|cosf?|tanf?|tanhf?|expf?|exp2f?|expm1f?|logf?|log2f?|powf?|floorf?|ceilf?|sqrtf?|fmodf?)\b")


def audit(text):
    rows = collections.defaultdict(collections.Counter)
    function = ""
    for line in text.splitlines():
        match = FUNCTION.match(line)
        if match:
            function = match.group(1)
            continue
        match = INSTRUCTION.match(line)
        if not match or not function:
            continue
        op, args = match.groups()
        op = op.lower()
        row = rows[function]
        row["instructions"] += 1
        if op.startswith(("vdiv", "fdiv", "sdiv", "udiv")):
            row["divide"] += 1
        if op.startswith(("vsqrt", "fsqrt")):
            row["sqrt"] += 1
        if op.startswith(("bl", "call")) and LIBM.search(args):
            row["libm_call"] += 1
        if op.startswith(("vldr", "vstr", "ldr", "str", "ldp", "stp")) and re.search(r"\[sp(?:,|\])", args):
            row["stack_access"] += 1
    return sorted((dict(function=name, **counter) for name, counter in rows.items()),
                  key=lambda r: (-sum(r.get(key, 0) for key in ("divide", "sqrt", "libm_call", "stack_access")), r["function"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--disassembly", type=Path)
    source.add_argument("--binary", type=Path)
    parser.add_argument("--objdump", default="llvm-objdump")
    parser.add_argument("--filter", default="", help="substring of demangled function name")
    args = parser.parse_args()
    if args.disassembly:
        data = args.disassembly.read_text()
    else:
        data = subprocess.run([args.objdump, "-d", "-C", str(args.binary)], check=True, capture_output=True, text=True).stdout
    rows = audit(data)
    if not rows:
        parser.error("no instructions parsed; check the disassembler and input")
    print(json.dumps([r for r in rows if args.filter in r["function"]], indent=2))


if __name__ == "__main__":
    main()
