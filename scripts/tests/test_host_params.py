# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""components/native/host_params/host_params.py: the native UI parameter numbers come from the C++ headers and equal what the skin carries (after the 2026-11 host index compaction)."""
from pathlib import Path
import re
import sys
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(REPO_ROOT))

from components.native.host_params import host_params  # noqa: E402


def skin_text():
    return "\n".join(path.read_text(encoding="utf-8") for path in sorted((REPO_ROOT / "skin").glob("*.json")))


class TestHostParams(unittest.TestCase):
    def test_base_is_the_asserted_native_ui_base(self):
        static_assert = re.search(r"static_assert \((?:PluginInstance::)?nativeUiBase\(\) == (\d+)", (REPO_ROOT / "shell-mpc/synthyboy_mpc.cpp").read_text(encoding="utf-8"))
        self.assertEqual(host_params.native_ui_base(), int(static_assert.group(1)))

    def test_text_edit_handles_equal_the_skin(self):
        numbers = host_params.parameter_numbers("kTextEditContext", "kTextEditKey", "kTextEditText")
        self.assertEqual(list(numbers.values()), [3865, 3866, 3867])
        self.assertEqual(numbers["kTextEditKey"], host_params.native_ui_base() + host_params.offset("kTextEditKey"))
        text = skin_text()
        for name, number in numbers.items():
            self.assertIn(f"Parameter {number}", text, name)

    def test_further_native_ui_handles_equal_the_skin(self):
        text = skin_text()
        for name in ("kTextGate", "kPlayList", "kListCurrent"):
            self.assertIn(host_params.parameter(name), text, name)

    def test_modifier(self):
        self.assertEqual(host_params.parameter("kTextEditKey", "ResetOnGestureEnd/"), "ResetOnGestureEnd/Parameter 3866")


if __name__ == "__main__":
    unittest.main()
