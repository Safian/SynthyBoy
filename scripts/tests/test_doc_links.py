# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Check documentation links and the user manual’s Markdown markup."""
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
            self.assertIn("a.md:1: #x (no such heading)", result.stdout)
            self.assertEqual(result.stdout.count("a.md:"), 3, result.stdout)


    def test_manual_rejects_raw_html_but_allows_code_and_autolinks(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            subprocess.run(["git", "init", "-q", str(root)], check=True)
            manual = root / "docs/usermanual"
            manual.mkdir(parents=True)
            (manual / "page.md").write_text(
                "<!-- numbered-control-links -->\n"
                "<a id='control-1'></a>1\n"
                "</Content>\n"
                "`<name>` and ``Use `<tag>` here``\n"
                "<https://example.org> and <user@example.org>\n"
                "~~~html\n<br>\n```\n<!-- still fenced -->\n~~~\n",
                encoding="utf-8",
            )
            (root / "outside.md").write_text("<!-- outside the user manual -->\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(root), "add", "."], check=True)

            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            findings = [line for line in result.stdout.splitlines() if line.startswith("docs/usermanual/")]
            self.assertEqual(findings, [
                f"docs/usermanual/page.md:{number}: raw HTML in the user manual"
                for number in (1, 2, 3)
            ])
            self.assertNotIn("outside.md", result.stdout)


if __name__ == "__main__":
    unittest.main()
