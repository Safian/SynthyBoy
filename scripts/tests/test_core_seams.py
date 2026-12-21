# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The core's OS headers, threads and process-wide state are only in the files docs/ARCHITECTURE.md lists."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "check-core-seams.py"


def run_checker(root: Path):
    return subprocess.run([sys.executable, str(SCRIPT), "--root", str(root)], capture_output=True, text=True)


class CoreSeams(unittest.TestCase):
    def test_repository_lists_every_seam(self):
        result = run_checker(ROOT)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_checker_reports_an_unlisted_file_and_a_stale_entry(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "core" / "a").mkdir(parents=True)
            (root / "core" / "tests").mkdir()
            (root / "docs").mkdir()
            (root / "core" / "a" / "listed.cpp").write_text("#include <unistd.h>\n", encoding="utf-8")
            (root / "core" / "a" / "new.cpp").write_text("#include <vector>\nstd::atomic<int> gCount { 0 };\nvoid f() { std::thread t; }\n", encoding="utf-8")
            (root / "core" / "a" / "clean.cpp").write_text("static const int kTable[2] = { 1, 2 };\nint f() { static const int k = 1; return k; }\n", encoding="utf-8")
            (root / "core" / "tests" / "t.cpp").write_text("#include <unistd.h>\n", encoding="utf-8")
            (root / "docs" / "ARCHITECTURE.md").write_text(
                "#### Process-wide state and OS seams\n\n`core/a/listed.cpp` `core/a/gone.cpp`\n\n### Next\n`core/a/new.cpp`\n", encoding="utf-8")
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            self.assertIn("core/a/new.cpp has state, thread and is not listed", result.stdout)
            self.assertIn("core/a/gone.cpp is listed", result.stdout)
            self.assertEqual(result.stdout.count("check-core-seams:"), 2, result.stdout)


if __name__ == "__main__":
    unittest.main()
