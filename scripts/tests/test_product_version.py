#!/usr/bin/env python3
# SynthyBoy - tests for product_version.py.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPTS_DIR = ROOT / "scripts"

import importlib.util

spec = importlib.util.spec_from_file_location("product_version", SCRIPTS_DIR / "product_version.py")
product_version = importlib.util.module_from_spec(spec)
spec.loader.exec_module(product_version)


class TestProductVersion(unittest.TestCase):
    def test_vst2_integer(self):
        self.assertEqual(product_version.parse_version("0.1.0"), 100)
        self.assertEqual(product_version.parse_version("1.2.3"), 1230)

    def test_load_repo_root(self):
        version_text, vst2_int = product_version.load(ROOT)
        self.assertIn(f"<version>{version_text}.0</version>", (ROOT / "mpc-package" / "version.xml").read_text(encoding="utf-8"))
        self.assertEqual(vst2_int, product_version.parse_version(version_text))

    def test_load_custom_version_xml(self):
        with tempfile.TemporaryDirectory() as tmp_dir:
            tmp_root = Path(tmp_dir)
            (tmp_root / "mpc-package").mkdir()
            (tmp_root / "mpc-package" / "version.xml").write_text(
                "<plugincontent><version>1.2.3.0</version></plugincontent>",
                encoding="utf-8",
            )
            version_text, vst2_int = product_version.load(tmp_root)
            self.assertEqual(version_text, "1.2.3")
            self.assertEqual(vst2_int, 1230)


if __name__ == "__main__":
    unittest.main()
