# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The files and code names the documents mention in backticks exist."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "check-doc-refs.py"


def run_checker(root: Path):
    return subprocess.run([sys.executable, str(SCRIPT), "--root", str(root)], capture_output=True, text=True)


class DocRefs(unittest.TestCase):
    def test_repository_documents_name_only_what_exists(self):
        result = run_checker(ROOT)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_checker_reports_a_missing_file_and_a_missing_name(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            subprocess.run(["git", "init", "-q", str(root)], check=True)
            (root / "src").mkdir()
            (root / "src" / "a.cpp").write_text("int kLimit = 1;\nvoid Thing::run() {}\n", encoding="utf-8")
            (root / "a.md").write_text(
                "`src/a.cpp` `kLimit` `Thing::run()` `Content/x.json` `IndexedEnabling/1/2/` `some words` `juce::File`\n"
                "`src/gone.cpp` `kGone` `Thing::stop()`\n```\n`src/fenced.cpp`\n```\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(root), "add", "."], check=True)
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            for miss in ("a.md:2: path src/gone.cpp", "a.md:2: name kGone", "a.md:2: name Thing::stop()"):
                self.assertIn(miss, result.stdout)
            self.assertEqual(result.stdout.count("a.md:"), 3, result.stdout)


if __name__ == "__main__":
    unittest.main()
