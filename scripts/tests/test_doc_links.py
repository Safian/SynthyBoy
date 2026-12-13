# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Every relative link and image reference of the tracked markdown files points at a file that exists (scripts/check-doc-links.py)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "check-doc-links.py"


def run_checker(root: Path):
    return subprocess.run([sys.executable, str(SCRIPT), "--root", str(root)], capture_output=True, text=True)


class DocLinks(unittest.TestCase):
    def test_repository_has_no_broken_links(self):
        result = run_checker(ROOT)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_checker_reports_a_missing_target_and_accepts_the_rest(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            subprocess.run(["git", "init", "-q", str(root)], check=True)
            (root / "there.md").write_text("target\n", encoding="utf-8")
            (root / "a.md").write_text(
                "[ok](there.md) [anchor](#x) [web](https://example.org/x.md) ![img](missing.png)\n"
                "`[code](nothing.md)`\n```\n[fenced](nothing.md)\n```\n[gone](nothing.md#frag)\n",
                encoding="utf-8",
            )
            subprocess.run(["git", "-C", str(root), "add", "."], check=True)
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            self.assertIn("a.md:1: missing.png", result.stdout)
            self.assertIn("a.md:6: nothing.md#frag", result.stdout)
            self.assertEqual(result.stdout.count("a.md:"), 2, result.stdout)


if __name__ == "__main__":
    unittest.main()
