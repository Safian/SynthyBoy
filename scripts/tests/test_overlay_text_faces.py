# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Every overlay text call passes the type face of its size token (`scripts/check-overlay-text-faces.py`)."""
import subprocess
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


class OverlayTextFacesTest(unittest.TestCase):
    def test_every_text_call_names_its_face(self):
        result = subprocess.run([sys.executable, "scripts/check-overlay-text-faces.py"], cwd=REPO_ROOT, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
