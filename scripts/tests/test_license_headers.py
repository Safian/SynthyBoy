# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Every tracked source file carries the copyright and SPDX header lines (scripts/check-license-headers.py)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "check-license-headers.py"


def run_checker(root: Path, *extra: str):
    return subprocess.run([sys.executable, str(SCRIPT), "--root", str(root), *extra], capture_output=True, text=True)


class LicenseHeaders(unittest.TestCase):
    def test_repository_files_carry_the_header(self):
        result = run_checker(ROOT)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_a_file_without_the_header_fails_and_fix_adds_it_once(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            subprocess.run(["git", "init", "-q", str(root)], check=True)
            (root / "a.cpp").write_text("// A file.\nint x;\n", encoding="utf-8")
            (root / "b.sh").write_text("#!/bin/sh\n# A script.\necho hi\n", encoding="utf-8")
            (root / "ok.py").write_text("# Copyright (C) 2026 Safian Szabolcs\n# SPDX-License-Identifier: AGPL-3.0-or-later\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(root), "add", "."], check=True)
            before = run_checker(root)
            self.assertEqual(before.returncode, 1)
            self.assertIn("a.cpp", before.stdout)
            self.assertIn("b.sh", before.stdout)
            self.assertNotIn("ok.py", before.stdout)
            self.assertEqual(run_checker(root, "--fix").returncode, 0)
            self.assertEqual(run_checker(root).returncode, 0)
            self.assertTrue((root / "b.sh").read_text(encoding="utf-8").startswith("#!/bin/sh\n# A script.\n# Copyright (C) 2026 Safian Szabolcs\n# SPDX"))
            fixed = (root / "a.cpp").read_text(encoding="utf-8")
            self.assertEqual(run_checker(root, "--fix").returncode, 0)
            self.assertEqual((root / "a.cpp").read_text(encoding="utf-8"), fixed)


if __name__ == "__main__":
    unittest.main()
