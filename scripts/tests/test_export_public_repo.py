# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""scripts/export-public-repo.py: which paths stay private, the line rules, the instruction-file and symlink rules, and the export of the repository itself."""
import importlib.util
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts" / "export-public-repo.py"

_spec = importlib.util.spec_from_file_location("export_public_repo", SCRIPT)
exporter = importlib.util.module_from_spec(_spec)
sys.modules["export_public_repo"] = exporter
_spec.loader.exec_module(exporter)

DATE = "2026" + "-12-01"
TRACKED = {".agents/skills/demo/SKILL.md", ".claude/skills/demo", ".claude/launch.json", "AGENTS.md", "CLAUDE.md", "TODO.md"}


class Exclusion(unittest.TestCase):
    def test_private_files_stay_private(self):
        for rel in (
            "TODO.md", ".claude/launch.json", "scripts/mpc_expert_knowledge.py",
        ):
            self.assertTrue(exporter.is_excluded(rel, TRACKED), rel)

    def test_instruction_files_and_skills_are_public(self):
        for rel in ("AGENTS.md", "CLAUDE.md", "components/AGENTS.md", ".agents/skills/demo/SKILL.md", ".claude/skills/demo"):
            self.assertFalse(exporter.is_excluded(rel, TRACKED), rel)

    def test_device_ui_runner_and_cases_are_public(self):
        for rel in (
            "scripts/xl-ui-test/README.md", "scripts/xl-ui-test/run.py",
            "scripts/xl-ui-test/cases.json", "scripts/xl-ui-test/test_runner.py",
        ):
            self.assertFalse(exporter.is_excluded(rel, TRACKED), rel)

    def test_a_claude_skill_link_without_a_published_skill_is_private(self):
        self.assertTrue(exporter.is_excluded(".claude/skills/other", TRACKED))
        self.assertTrue(exporter.is_excluded(".claude/skills/demo/extra.md", TRACKED))


class LineRules(unittest.TestCase):
    def test_every_file_rejects_machine_paths_addresses_hungarian_and_tickets(self):
        for text in ("/Users" + "/someone/x", "ssh 192." + "168.1.2", "\N{LATIN SMALL LETTER A WITH ACUTE}rv\N{LATIN SMALL LETTER I WITH ACUTE}zt\N{LATIN SMALL LETTER U WITH DOUBLE ACUTE}r\N{LATIN SMALL LETTER O WITH DOUBLE ACUTE}", "see T-" + "123"):
            self.assertTrue(exporter.check_text("docs/a.md", text), text)

    def test_a_clean_line_passes(self):
        self.assertEqual(exporter.check_text("docs/a.md", "The plugin reads the token at start.\n"), [])

    def test_instruction_files_reject_owner_decision_date_and_private_location(self):
        for text in ("(owner, " + DATE + ")", "an owner decision", "Decision: use X", "changed " + DATE, "see ~/.claude/x", "private-do-not-" + "publish/a"):
            self.assertTrue(exporter.check_text("AGENTS.md", text), text)
            self.assertTrue(exporter.check_text(".agents/skills/demo/SKILL.md", text), text)

    def test_other_files_may_use_those_words(self):
        self.assertEqual(exporter.check_text("docs/a.md", "The owner of the buffer decided.\n"), [])

    def test_every_file_rejects_dates_and_private_evidence_folders(self):
        for text in ("measured on " + DATE, "see .hw-local/mpc-" + "perf/run-1/", "private-do-not-" + "publish/a"):
            self.assertTrue(exporter.check_text("docs/a.md", text), text)
            self.assertTrue(exporter.check_text("core/src/a.cpp", text), text)

    def test_measurement_rows_may_carry_a_date(self):
        self.assertEqual(exporter.check_text("docs/measurements/measurements.csv", "m-001,x," + DATE + "\n"), [])


class InstructionLinks(unittest.TestCase):
    def build(self, root: Path, claude_target: str = "AGENTS.md", skill_head: str = "---\nname: demo\ndescription: x\n---\n", skill_link: bool = True):
        (root / "AGENTS.md").write_text("# A\n", encoding="utf-8")
        (root / "CLAUDE.md").symlink_to(claude_target)
        skill = root / ".agents" / "skills" / "demo"
        skill.mkdir(parents=True)
        (skill / "SKILL.md").write_text(skill_head + "body\n", encoding="utf-8")
        (root / ".claude" / "skills").mkdir(parents=True)
        if skill_link:
            (root / ".claude" / "skills" / "demo").symlink_to("../../.agents/skills/demo")
        return ["AGENTS.md", "CLAUDE.md", ".agents/skills/demo/SKILL.md", ".claude/skills/demo"]

    def test_a_correct_tree_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            kept = self.build(Path(tmp))
            self.assertEqual(exporter.check_instruction_links(Path(tmp), kept), [])

    def test_claude_md_must_link_to_agents_md(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "OTHER.md").write_text("x\n", encoding="utf-8")
            kept = self.build(Path(tmp), claude_target="OTHER.md")
            problems = exporter.check_instruction_links(Path(tmp), kept)
            self.assertTrue(any("CLAUDE.md must be a symlink to AGENTS.md" in p for p in problems), problems)

    def test_a_dangling_symlink_is_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            kept = self.build(Path(tmp), claude_target="MISSING.md")
            problems = exporter.check_instruction_links(Path(tmp), kept)
            self.assertTrue(any("does not resolve" in p for p in problems), problems)

    def test_a_skill_needs_frontmatter_and_its_link(self):
        with tempfile.TemporaryDirectory() as tmp:
            kept = self.build(Path(tmp), skill_head="no frontmatter\n", skill_link=False)
            problems = exporter.check_instruction_links(Path(tmp), kept)
            self.assertTrue(any("frontmatter" in p for p in problems), problems)
            self.assertTrue(any("symlink in the export" in p for p in problems), problems)


class Repository(unittest.TestCase):
    def test_the_repository_exports_clean(self):
        result = subprocess.run([sys.executable, str(SCRIPT), "--check", "--offline"], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_explicit_export_uses_only_the_selected_commit_and_validates_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "source"
            scripts = root / "scripts"
            scripts.mkdir(parents=True)
            for name in (SCRIPT.name, "check-doc-links.py", "check-license-headers.py", "check-public-links.py"):
                shutil.copy2(ROOT / "scripts" / name, scripts / name)

            def git(*args):
                return subprocess.check_output(["git", "-C", str(root), *args], text=True).strip()

            git("init", "-q")
            git("config", "user.name", "Export Test")
            git("config", "user.email", "export@example.test")
            readme = root / "README.md"
            readme.write_text("# Committed content\n")
            git("add", ".")
            git("commit", "-qm", "Clean snapshot")
            clean = git("rev-parse", "HEAD")

            readme.write_text("# Broken [link](missing.md)\n")
            git("commit", "-qam", "Broken link")
            readme.write_text("# Uncommitted content\n")
            (root / "staged.md").write_text("# Staged content\n")
            git("add", "staged.md")
            (scripts / "check-doc-links.py").unlink()

            out = Path(tmp) / "published"
            command = [sys.executable, str(scripts / SCRIPT.name), "--out", str(out), "--offline"]
            invalid = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(invalid.returncode, 1, invalid.stdout + invalid.stderr)
            self.assertIn("check-doc-links.py failed", invalid.stdout)
            self.assertFalse(out.exists())

            valid = subprocess.run([*command, "--ref", clean], capture_output=True, text=True)
            self.assertEqual(valid.returncode, 0, valid.stdout + valid.stderr)
            self.assertEqual((out / "README.md").read_text(), "# Committed content\n")
            self.assertFalse((out / "staged.md").exists())

    def test_every_published_skill_has_its_claude_link(self):
        for skill in sorted((ROOT / ".agents" / "skills").iterdir()):
            if (skill / "SKILL.md").is_file():
                link = ROOT / ".claude" / "skills" / skill.name
                self.assertTrue(link.is_symlink(), f"{link} is not a symlink")


if __name__ == "__main__":
    unittest.main()
