#!/usr/bin/env python3
# SynthyBoy - single source of the product version for Python scripts.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import re
import subprocess
import sys
from pathlib import Path
from typing import Optional, Tuple

ROOT = Path(__file__).resolve().parent.parent


def parse_version(version_text: str) -> int:
    """The VST2 integer of a major.minor.patch version: major * 1000 + minor * 100 + patch * 10."""
    parts = [int(p) for p in version_text.split(".")]
    while len(parts) < 3:
        parts.append(0)
    major, minor, patch = parts[0], parts[1], parts[2]
    return major * 1000 + minor * 100 + patch * 10


def load(repo_root: Optional[Path] = None) -> Tuple[str, int]:
    """Load the product version from mpc-package/version.xml (the single source).

    Its <version> is major.minor.patch.0, the four-part form of the MPC community; the product version is the first three parts.

    Returns:
        tuple: (version_text, vst2_int)
            version_text (str): e.g. "0.1.0"
            vst2_int (int): major*1000 + minor*100 + patch*10 (e.g. 100)
    """
    root = Path(repo_root) if repo_root is not None else ROOT
    text = (root / "mpc-package" / "version.xml").read_text(encoding="utf-8")
    m = re.search(r"<version>\s*(\d+\.\d+\.\d+)\.0\s*</version>", text)
    if not m:
        raise ValueError("mpc-package/version.xml has no <version>major.minor.patch.0</version>")
    version_text = m.group(1)
    return version_text, parse_version(version_text)


def at_revision(revision: str) -> str:
    """The version text of mpc-package/version.xml at a source revision of this repository; the checkout's own when git does not know the revision."""
    shown = subprocess.run(["git", "-C", str(ROOT), "show", f"{revision}:mpc-package/version.xml"], capture_output=True, text=True)
    m = re.search(r"<version>\s*(\d+\.\d+\.\d+)(?:\.\d+)?\s*</version>", shown.stdout) if shown.returncode == 0 else None
    return m.group(1) if m else load()[0]


if __name__ == "__main__":
    print(load()[0])
