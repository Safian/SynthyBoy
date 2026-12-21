# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Acceptance must never load staged copies from a previous run."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HELPER = Path(__file__).resolve().parents[1] / "stage-theme-content.sh"


@unittest.skipIf(sys.platform == "win32", "requires a POSIX shell")
class TestMpcAcceptModule(unittest.TestCase):
    def test_selects_only_cmake_output_and_rejects_missing_or_ambiguous(self):
        for suffix in ("so", "dylib"):
            with self.subTest(suffix=suffix), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp) / "build with spaces"
                staged = root / "pkg2" / "SynthyBoy" / "VST" / f"synthyboy_mpc.{suffix}"
                staged.parent.mkdir(parents=True)
                staged.write_bytes(b"old")

                def locate():
                    return subprocess.run(
                        ["sh", "-uc", '. "$1"; find_mpc_build_module "$2"',
                         "sh", str(HELPER), str(root)], capture_output=True, text=True,
                    )

                self.assertNotEqual(locate().returncode, 0)
                built = root / "shell-mpc" / f"synthyboy_mpc.{suffix}"
                built.parent.mkdir()
                built.write_bytes(b"current")
                result = locate()
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.strip(), str(built))
                stale_other = built.with_suffix(".dylib" if suffix == "so" else ".so")
                stale_other.write_bytes(b"ambiguous")
                self.assertNotEqual(locate().returncode, 0)
