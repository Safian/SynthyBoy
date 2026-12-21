# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""scripts/host-list-lock.py: the committed lock matches the host list, and a changed, removed or unlocked entry is reported."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "scripts/host-list-lock.py"
LIST = 'HOST_ENGINE ("a")\nHOST_ENGINE ("b")\nHOST_NATIVE (kC)\n'


def run(*args):
    return subprocess.run([sys.executable, str(TOOL), *args], capture_output=True, text=True)


class HostListLock(unittest.TestCase):
    def test_committed_lock_is_current(self):
        result = run("check")
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_change_append_and_removal(self):
        with tempfile.TemporaryDirectory() as tmp:
            host_list, lock = Path(tmp) / "list.inc", Path(tmp) / "list.lock"
            args = ["--list", str(host_list), "--lock", str(lock)]
            host_list.write_text(LIST)
            self.assertEqual(run("update", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)
            host_list.write_text(LIST + 'HOST_ENGINE ("d")\n')   # appended, not yet locked
            self.assertEqual(run("check", *args).returncode, 1)
            self.assertEqual(run("update", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)
            host_list.write_text('HOST_ENGINE ("b")\nHOST_ENGINE ("a")\nHOST_NATIVE (kC)\nHOST_ENGINE ("d")\n')   # reordered
            result = run("check", *args)
            self.assertEqual(result.returncode, 1)
            self.assertIn("host index 0 changed", result.stderr)
            self.assertEqual(run("update", *args).returncode, 1)
            host_list.write_text('HOST_ENGINE ("a")\nHOST_NATIVE (kC)\nHOST_ENGINE ("d")\n')   # entry 1 removed
            self.assertEqual(run("check", *args).returncode, 1)
            self.assertEqual(run("update", "--accept-removal", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)

    def test_released_entries_never_change(self):
        with tempfile.TemporaryDirectory() as tmp:
            host_list, lock = Path(tmp) / "list.inc", Path(tmp) / "list.lock"
            args = ["--list", str(host_list), "--lock", str(lock)]
            host_list.write_text(LIST)
            self.assertEqual(run("update", *args).returncode, 0)
            self.assertEqual(run("check", "--require-frozen", *args).returncode, 1)
            self.assertEqual(run("release", *args).returncode, 0)
            self.assertEqual(run("check", "--require-frozen", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)
            host_list.write_text(LIST + 'HOST_ENGINE ("d")\n')   # an append after the release stays allowed
            self.assertEqual(run("update", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)
            self.assertEqual(run("check", "--require-frozen", *args).returncode, 1)
            host_list.write_text('HOST_ENGINE ("a")\nHOST_NATIVE (kC)\nHOST_ENGINE ("d")\n')   # a released entry removed (renumbered)
            result = run("check", *args)
            self.assertEqual(result.returncode, 1)
            self.assertIn("released", result.stderr)
            self.assertEqual(run("update", "--accept-removal", *args).returncode, 1)
            host_list.write_text('HOST_ENGINE ("a")\nHOST_ENGINE ("x")\nHOST_NATIVE (kC)\nHOST_ENGINE ("d")\n')   # a released index points at another key
            self.assertEqual(run("check", *args).returncode, 1)


if __name__ == "__main__":
    unittest.main()
