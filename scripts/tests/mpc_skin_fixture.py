# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The native skin for build and archive tests that use synthetic binaries: a copy of the committed skin/ (the package validator accepts nothing less)."""
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def write_native_skin(skins):
    """Copy the committed skin/ (TUI.json, defs_*.json, Q-Links.json, every picture) into `skins`.

    A hand-made minimal skin cannot stay valid: the schemas and the semantic checks of scripts/validate_synthyboy_skin.py grow with the skin
    (required fields, one definition per repeating screen, the tab instances), and a stub that follows them is a second copy of the skin.
    """
    shutil.copytree(ROOT / "skin", skins, dirs_exist_ok=True)
