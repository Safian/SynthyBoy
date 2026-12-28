# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""scripts/check-public-links.py: a private-repository link, a dead external URL and a missing path in the published repository fail."""
import contextlib
import importlib.util
import io
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

_spec = importlib.util.spec_from_file_location("check_public_links", Path(__file__).resolve().parents[1] / "check-public-links.py")
checker = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(checker)

HUB = "https://github.com/"


class PublicLinks(unittest.TestCase):
    def test_each_class_of_dead_link_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "README.md").write_text(
                f"[a]({HUB}o/private) [b]({HUB}o/tool/blob/main/gone.md) [c]({HUB}o/public/blob/main/gone.md) [d]({HUB}o/public/blob/main/README.md)\n",
                encoding="utf-8")
            subprocess.run(["git", "init", "-q", tmp], check=True)
            subprocess.run(["git", "-C", tmp, "add", "."], check=True)
            out = io.StringIO()
            with mock.patch.object(checker, "fetch", return_value=(404, "")), contextlib.redirect_stdout(out):
                code = checker.main(["--root", tmp, "--self", "o/public", "--private", "o/private"])
            self.assertEqual(code, 1)
            self.assertIn("(private repository)", out.getvalue())
            self.assertIn("o/tool/blob/main/gone.md (HTTP 404)", out.getvalue())
            self.assertIn("o/public/blob/main/gone.md (missing in this tree)", out.getvalue())
            self.assertIn("3 failure(s)", out.getvalue())


if __name__ == "__main__":
    unittest.main()
