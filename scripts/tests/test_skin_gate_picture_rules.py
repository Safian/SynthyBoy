# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The skin has no `NonZero/` gate (hides nothing on a device) and no picture over the documented size limits; the validator rejects both."""
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SKIN = ROOT / "skin"
VALIDATOR = ROOT / "scripts" / "validate_synthyboy_skin.py"


def validate(skin_dir):
    return subprocess.run([sys.executable, str(VALIDATOR), "--schema-only", str(skin_dir)], capture_output=True, text=True)


class GateAndPictureRules(unittest.TestCase):
    def copy_skin(self, tmp):
        target = Path(tmp) / "skin"
        target.mkdir()
        for path in SKIN.iterdir():
            if path.suffix in (".json", ".png"):
                shutil.copy(path, target / path.name)
        return target

    def test_skin_has_no_nonzero_gate(self):
        for path in SKIN.glob("*.json"):
            self.assertNotIn("NonZero/", path.read_text(), path.name)

    def test_shipped_skin_validates(self):
        self.assertEqual(validate(SKIN).returncode, 0)

    def test_nonzero_gate_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            target = self.copy_skin(tmp)
            definitions = target / "defs_common.json"
            text, replacements = re.subn(
                r'("additionalInvalidatingHandles"\s*:\s*\[\s*")'
                r'(?:IndexedEnabling/\d+/\d+|RangedEnabling/\d+/\d+/\d+)/(Parameter \d+)"',
                r'\1NonZero/\2"',
                definitions.read_text(),
                count=1,
            )
            self.assertEqual(replacements, 1, "Expected a parameter gate in the common skin definitions")
            definitions.write_text(text)
            result = validate(target)
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("NonZero hides nothing", result.stdout + result.stderr)

    def test_filmstrip_over_the_limit_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            target = self.copy_skin(tmp)
            strip = re.search(r'"imageType"\s*:\s*"FilmStrip"[^{}]*?"image"\s*:\s*"([^"]+\.png)"', (target / "defs_common.json").read_text())
            self.assertIsNotNone(strip, "Expected a film strip picture in the common skin definitions")
            Image.new("RGBA", (4, 12400), (0, 0, 0, 0)).save(target / strip.group(1))
            result = validate(target)
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("strips over 12288 px", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
