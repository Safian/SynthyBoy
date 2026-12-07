# SynthyBoy - tests: the number of factory presets, counted from the content (the one source: no test carries a literal count)
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
from pathlib import Path

PRESETS_DIR = Path(__file__).resolve().parents[2] / "content" / "presets"

# the .sbpreset files below content/presets
FACTORY_PRESET_COUNT = len(list(PRESETS_DIR.rglob("*.sbpreset")))
