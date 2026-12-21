# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("audit", Path(__file__).resolve().parents[1] / "dsp-assembly-audit.py")
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


class AssemblyAuditTests(unittest.TestCase):
    def test_gnu_and_llvm(self):
        rows = audit.audit("""
00000000 <voice()>:
  0: ee800a20 vdiv.f32 s0, s0, s1
  4: eb000000 bl 0 <expf@plt>
  8: ed9d0a00 vldr s0, [sp]
00000020 <filter()>:
  20: 00 18 00 1e fdiv s0, s0, s0
  24: 00 00 00 00 fsqrt s0, s0
  28: 00 00 00 00 ldr s0, [x2]
""")
        self.assertEqual(rows[0], {"function": "voice()", "instructions": 3, "divide": 1, "libm_call": 1, "stack_access": 1})
        self.assertEqual(rows[1], {"function": "filter()", "instructions": 3, "divide": 1, "sqrt": 1})

    def test_empty(self):
        self.assertEqual(audit.audit("garbage"), [])


if __name__ == "__main__":
    unittest.main()
