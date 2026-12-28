#!/usr/bin/env python3
# SynthyBoy - test of shell-mpc/host-sim-run.sh: a failed state round trip of display parameters is accepted, everything else that host_sim fails is not.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import stat
import sys
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
RUN = ROOT / "shell-mpc" / "host-sim-run.sh"

TABLE = ROOT / "shell-mpc" / "tests" / "check_param_table.py"
# Synthetic map for the SDK log fixtures below.
MASK = "S" * 2637 + "D" * 427

FLAKE = '''PASS  something
FAIL  param 2638 "LFO 2 Cursor": saved 0.03125 but after effSetChunk it is 0.84375 ("27/32")
FAIL  param 2640 "LFO 4 Cursor": saved 0.50000 but after effSetChunk it is 0.25000 ("16/32")
FAIL  state round-trip: 2 parameter(s) did not come back from the saved chunk
Result: FAIL  (18 passed, 1 warnings, 3 failures)
'''


class HostSimRunTest(unittest.TestCase):
    def run_with(self, output, code=1, mask=MASK):
        with tempfile.TemporaryDirectory() as tmp:
            fake = Path(tmp) / "host_sim"
            fake.write_text("#!/bin/sh\ncat <<'EOF'\n%sEOF\nexit %d\n" % (output, code))
            fake.chmod(fake.stat().st_mode | stat.S_IXUSR)
            r = subprocess.run(["sh", str(RUN), str(fake), "lib.so", mask, str(Path(tmp) / "log"), "test"], capture_output=True, text=True)
            return r.returncode

    def read_mask(self, source):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "host_list.inc"
            path.write_text(source)
            return subprocess.run([sys.executable, str(TABLE), "--host-list", str(path), "--round-trip-mask"],
                                  capture_output=True, text=True)

    def test_host_types_and_late_engine_parameter(self):
        result = self.read_mask("""HOST_RESERVED ()
HOST_ENGINE ("master.volume")
HOST_NATIVE (kFxValueBase + 1)
HOST_PAD (0)
HOST_PLAY (1)
HOST_Q (2)
HOST_OVERLAY ()
HOST_ENGINE ("osc1.level")
HOST_NATIVE (kFilterFamily)
""")
        self.assertEqual(result.returncode, 0, result.stderr)
        mask = result.stdout.strip()
        self.assertEqual(mask, "SSDSSDDSD")
        for i, marker in enumerate(mask[:-1]):
            with self.subTest(index=i):
                output = FLAKE.replace("param 2638", f"param {i}").replace("param 2640", "param 8")
                self.assertEqual(self.run_with(output, mask=mask), 0 if marker == "D" else 1)

    def test_invalid_host_list_is_rejected(self):
        for row in ("HOST_UNKNOWN (1)", "HOST_ENGINE (", "HOST_ENGINE ()", "HOST_RESERVED ()", "oops"):
            with self.subTest(row=row):
                self.assertNotEqual(self.read_mask("HOST_RESERVED ()\n" + row).returncode, 0)

    def test_invalid_mask_or_index_is_rejected(self):
        for mask in ("", "0", "D" * len(MASK), MASK + "?", MASK[:2640]):
            with self.subTest(mask=mask):
                self.assertEqual(self.run_with(FLAKE, mask=mask), 1)
        for index in ("-1", "2638", "2637", "bad", str(len(MASK))):
            with self.subTest(index=index):
                self.assertEqual(self.run_with(FLAKE.replace("param 2640", "param " + index)), 1)

    def test_malformed_log_or_abnormal_exit_is_rejected(self):
        self.assertEqual(self.run_with(FLAKE.replace("saved 0.03125", "saved ???")), 1)
        self.assertEqual(self.run_with(FLAKE + "Result: FAIL  (18 passed, 1 warnings, 3 failures)\n"), 1)
        self.assertEqual(self.run_with(FLAKE, code=2), 1)

    def test_success_passes(self):
        self.assertEqual(self.run_with("PASS  all\nResult: PASS  (1 passed, 0 warnings, 0 failures)\n", 0), 0)

    def test_display_parameters_only_is_accepted(self):
        self.assertEqual(self.run_with(FLAKE), 0)

    def test_unlisted_mismatches_are_not_accepted(self):
        self.assertEqual(self.run_with(FLAKE.replace("2 parameter(s)", "6 parameter(s)")), 1)

    def test_summary_without_details_is_not_accepted(self):
        summary = FLAKE[FLAKE.index("FAIL  state round-trip"):]
        self.assertEqual(self.run_with(summary.replace("3 failures", "1 failures")), 1)

    def test_engine_parameter_is_not_accepted(self):
        bad = FLAKE.replace('param 2638 "LFO 2 Cursor"', 'param 12 "Master Volume"')
        self.assertEqual(self.run_with(bad), 1)

    def test_display_name_on_an_engine_index_is_not_accepted(self):
        bad = FLAKE.replace("param 2638", "param 100")
        self.assertEqual(self.run_with(bad), 1)

    def test_another_check_failing_is_not_accepted(self):
        self.assertEqual(self.run_with(FLAKE.replace("PASS  something", "FAIL  no NaN/Inf: found 3").replace("3 failures", "4 failures")), 1)

    def test_uncounted_failure_is_not_accepted(self):
        self.assertEqual(self.run_with(FLAKE.replace("3 failures", "4 failures")), 1)

    def test_nonzero_exit_without_fail_lines_is_not_accepted(self):
        self.assertEqual(self.run_with("PASS  x\nResult: FAIL  (1 passed, 0 warnings, 0 failures)\n"), 1)

    CAPPED = '''PASS  something
FAIL  param 2708 "FX Cell 2": saved 0.00000 but after effSetChunk it is 0.40554 ("1.50 s")
FAIL  param 2709 "FX Cell 3": saved 0.00000 but after effSetChunk it is 0.83333 ("-1.0 dB")
FAIL  param 2710 "FX Cell 4": saved 0.00000 but after effSetChunk it is 0.50000 ("100.0%")
FAIL  param 2711 "FX Cell 5": saved 0.00000 but after effSetChunk it is 0.25000 ("25.0%")
FAIL  param 3043 "": saved 0.00000 but after effSetChunk it is 0.00398 ("MAIN")
FAIL  state round-trip: 25 parameter(s) did not come back from the saved chunk
Result: FAIL  (18 passed, 1 warnings, 6 failures)
'''

    def test_native_ui_cells_with_host_sim_cap_are_accepted(self):
        self.assertEqual(self.run_with(self.CAPPED), 0)

    def test_capped_tail_must_fit_and_contain_only_display_parameters(self):
        self.assertEqual(self.run_with(self.CAPPED, mask=MASK + "S"), 1)
        self.assertEqual(self.run_with(self.CAPPED, mask=MASK[:-1]), 1)
        self.assertEqual(self.run_with(self.CAPPED.replace("25 parameter(s)", "5 parameter(s)"), mask=MASK + "S"), 0)

    def test_engine_parameter_among_the_capped_five_is_not_accepted(self):
        self.assertEqual(self.run_with(self.CAPPED.replace('param 2708 "FX Cell 2"', 'param 40 "Osc 1 Level"')), 1)


if __name__ == "__main__":
    unittest.main()
