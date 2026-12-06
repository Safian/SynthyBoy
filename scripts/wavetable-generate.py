#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Render a single factory wavetable from its per-wave scripts/generate.py entry point."""

import argparse
import json
from pathlib import Path
import runpy
import sys

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))
import wavetable_lib as wl  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description="Render one factory wavetable to 16-bit mono FLAC.")
    parser.add_argument("--out", required=True, type=Path, help="Output FLAC path")
    args = parser.parse_args()
    folder = Path(sys.argv[0]).absolute().parent.parent
    recipe_path = folder / "recipe.json"
    try:
        recipe, errors, _warnings = wl.clean_recipe(json.loads(recipe_path.read_text(encoding="utf-8")))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    if recipe is None or errors:
        parser.exit(1, "recipe errors:\n  " + "\n  ".join(errors) + "\n")
    if recipe["category"] != folder.parent.name:
        parser.exit(1, f"{recipe_path}: category must match folder {folder.parent.name}\n")

    pack_generator = SCRIPT_DIR / "gen-content-pack.py"
    render = runpy.run_path(str(pack_generator))["render_entry"]
    try:
        audio = render({"recipe": recipe, "slug": folder.name, "category": folder.parent.name}, factory=True)
    except ValueError as error:
        parser.exit(1, f"{error}\n")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(audio)


if __name__ == "__main__":
    main()
