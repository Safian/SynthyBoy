# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""scripts/host-list-lock.py: the committed lock matches the host list, a changed list is reported, and `renumber` moves the bindings of the skin with the entries."""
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

    def test_renumber_moves_the_bindings_with_the_entries(self):
        with tempfile.TemporaryDirectory() as tmp:
            host_list, lock, skin = Path(tmp) / "list.inc", Path(tmp) / "list.lock", Path(tmp) / "skin.json"
            args = ["--skin", str(skin), "--list", str(host_list), "--lock", str(lock)]
            host_list.write_text(LIST)
            skin.write_text("{}")
            self.assertEqual(run("renumber", *args).returncode, 0)
            skin.write_text('{"Tab":2,"Q-Link 1" : 2,"value":"FromGesture/Parameter 0","value":"Parameter 2"}')
            host_list.write_text('HOST_NATIVE (kC)\n// gap\nHOST_ENGINE ("d")\nHOST_ENGINE ("a")\n')   # b removed, c moved, d added
            self.assertIn("host index 0 changed", run("check", *args).stderr)
            self.assertEqual(run("renumber", *args).returncode, 0)
            self.assertEqual(skin.read_text(), '{"Tab":2,"Q-Link 1" : 0,"value":"FromGesture/Parameter 2","value":"Parameter 0"}')
            self.assertEqual(run("check", *args).returncode, 0)
            before = skin.read_text(), lock.read_text()
            host_list.write_text('HOST_ENGINE ("d")\nHOST_ENGINE ("a")\n')   # an entry the skin still binds
            result = run("renumber", *args)
            self.assertEqual(result.returncode, 1)
            self.assertIn("Parameter 0", result.stderr)
            self.assertEqual(before, (skin.read_text(), lock.read_text()))

    def test_released_entries_never_change(self):
        with tempfile.TemporaryDirectory() as tmp:
            host_list, lock = Path(tmp) / "list.inc", Path(tmp) / "list.lock"
            skin = Path(tmp) / "skin.json"
            skin.write_text("{}")
            args = ["--skin", str(skin), "--list", str(host_list), "--lock", str(lock)]
            host_list.write_text(LIST)
            self.assertEqual(run("renumber", *args).returncode, 0)
            self.assertEqual(run("check", "--require-frozen", *args).returncode, 1)
            self.assertEqual(run("release", *args).returncode, 0)
            self.assertEqual(run("check", "--require-frozen", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)
            host_list.write_text(LIST + 'HOST_ENGINE ("d")\n')   # an append after the release stays allowed
            self.assertEqual(run("renumber", *args).returncode, 0)
            self.assertEqual(run("check", *args).returncode, 0)
            self.assertEqual(run("check", "--require-frozen", *args).returncode, 1)
            host_list.write_text('HOST_ENGINE ("a")\nHOST_NATIVE (kC)\nHOST_ENGINE ("d")\n')   # a released entry removed (renumbered)
            result = run("check", *args)
            self.assertEqual(result.returncode, 1)
            self.assertIn("released", result.stderr)
            self.assertEqual(run("renumber", *args).returncode, 1)
            host_list.write_text('HOST_ENGINE ("a")\nHOST_ENGINE ("x")\nHOST_NATIVE (kC)\nHOST_ENGINE ("d")\n')   # a released index points at another key
            self.assertEqual(run("check", *args).returncode, 1)


if __name__ == "__main__":
    unittest.main()
