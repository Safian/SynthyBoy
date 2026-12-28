# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Read and update host references without serialising the skin's duplicate JSON keys."""
import re
from pathlib import Path


HOST_ARGS = {
    "HOST_RESERVED": "", "HOST_OVERLAY": "",
    "HOST_ENGINE": r'"[a-zA-Z0-9_.]+"',
    "HOST_NATIVE": r"[a-zA-Z_]\w*(?:\s*\+\s*[0-9]+)?",
    "HOST_PAD": r"[01]", "HOST_PLAY": r"[0-9]+", "HOST_Q": r"[0-9]+",
}

def host_entries(path):
    """Yield the C++ kind, argument and canonical identity in host order."""
    for number, line in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
        line = line.partition("//")[0].strip()
        if not line or re.fullmatch(r"# released [0-9]+", line):
            continue
        match = re.fullmatch(r"(HOST_[A-Z_]+) \((.*)\)", line)
        if not match or match[1] not in HOST_ARGS or not re.fullmatch(HOST_ARGS[match[1]], match[2]):
            raise ValueError(f"{path}:{number}: invalid host entry: {line}")
        yield match[1], match[2].strip('"'), line


# Preserve surrounding whitespace, action prefixes and unrelated numeric fields.
REFERENCE = re.compile(r'(?:\bParameter |"Q-Link [0-9]+"\s*:\s*)([0-9]+)\b')

