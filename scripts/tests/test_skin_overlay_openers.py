# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""No definition that shows a host overlay is instanced inside a focus stop instance: the host does not run its `Show Overlay` there
(docs/dsp-knowledge/skin-host-behaviour.md, "Host list"; scripts/skin-overlay-depth.py)."""
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class OverlayOpeners(unittest.TestCase):
    def test_no_opener_inside_a_focus_stop(self):
        run = subprocess.run([sys.executable, str(ROOT / "scripts" / "skin-overlay-depth.py"), "--under-focus-stop"], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
