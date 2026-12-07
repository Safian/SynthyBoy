#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/host-param-name.py N...
Prints, for each host parameter number N (the N of a skin `Parameter N`), its line of shell-mpc/host_list.inc: the entry kind and its C++ expression or engine key
(the reverse of scripts/host-param.py). Exit 1 when a number is not on the list."""
import re
import sys
from pathlib import Path

LIST = Path(__file__).resolve().parents[1] / "shell-mpc" / "host_list.inc"


def entries():
    return [line for line in LIST.read_text(encoding="utf-8").splitlines() if re.match(r"^HOST_[A-Z]+ ", line)]


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    lines, status = entries(), 0
    for text in argv:
        number = int(text)
        if 0 <= number < len(lines):
            print(f"Parameter {number}: {lines[number]}")
        else:
            print(f"Parameter {number}: not on the host list ({len(lines)} entries)")
            status = 1
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
