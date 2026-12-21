# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Exercise the actual removal command against a miniature host table."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


class HostReferences(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        for folder in ("scripts", "shell-mpc", "skin", "docs/dsp-knowledge"):
            (self.root / folder).mkdir(parents=True)
        for name in ("host-list-remove.sh", "host-list-lock.py", "host-renumber-after-delete.py",
                     "host-renumber-verify.py", "host_references.py"):
            shutil.copyfile(Path(__file__).resolve().parents[1] / name, self.root / "scripts" / name)
        self.table = self.root / "shell-mpc/host_list.inc"
        self.lock = self.table.with_suffix(".lock")
        self.table.write_text("HOST_RESERVED ()\n// gap\nHOST_NATIVE (a)\nHOST_NATIVE (b)\nHOST_NATIVE (c)\n")
        self.lock.write_text(self.table.read_text().replace("// gap\n", ""))
        self.links = self.root / "skin/Q-Links.json"
        self.links.write_text('{"Tab":3,"Q-Link 1" : 2,"Q-Link 2":3}')
        self.skin = self.root / "skin/TUI.json"
        self.skin.write_text('{"value":"Caption/Parameter 3","value":"Parameter 0"}')
        self.doc = self.root / "docs/dsp-knowledge/host-parameters.md"
        self.doc.write_text("The MPC host sees 4 parameters\nPer block: reserved 1, native 3.\n"
                            "| 0 | Guard |\n| 1 | Obsolete |\n| 2–3 | Controls |\n"
                            "| 1 | A | native |\n| 2 | B | native |\n| 3 | C | native |\n")

    def remove(self, *args):
        return subprocess.run(["bash", "scripts/host-list-remove.sh", *args], cwd=self.root, text=True, capture_output=True)

    def test_numeric_only_target_protects_the_entire_batch(self):
        for entries in (("a", "b"), ("a", "a"), ("a", "c")):
            before = self.table.read_text(), self.lock.read_text(), self.links.read_text(), self.skin.read_text()
            result = self.remove(*entries)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(before, (self.table.read_text(), self.lock.read_text(), self.links.read_text(), self.skin.read_text()))

    def test_shift_both_representations_and_preserve_layout(self):
        result = self.remove("a")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.links.read_text(), '{"Tab":3,"Q-Link 1" : 1,"Q-Link 2":2}')
        self.assertEqual(self.skin.read_text(), '{"value":"Caption/Parameter 2","value":"Parameter 0"}')
        self.assertNotIn("(a)", self.lock.read_text())
        self.assertIn("| 2 | C | native |", self.doc.read_text())
        self.assertNotIn("Obsolete", self.doc.read_text())
        self.assertIn("| 1–2 | Controls |", self.doc.read_text())

    def test_released_index_is_immutable(self):
        self.lock.write_text("# released 2\n" + self.lock.read_text())
        self.assertNotEqual(self.remove("a").returncode, 0)
        self.assertIn("(a)", self.table.read_text())
