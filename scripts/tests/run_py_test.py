#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Runs ONE test file of scripts/tests as one ctest entry (scripts/tests/CMakeLists.txt) and the same from a shell:

    python3 scripts/tests/run_py_test.py test_docs_mpc.py

The discovery is the one of `unittest discover -s scripts/tests -p <file>`, with the repository root on sys.path (the tests import `components.*` and `scripts.*`).
Exit codes: 0 passed, 1 a test failed, 77 SKIPPED: every test of the file skipped itself (an external tool it needs is absent), or the only problems are missing third party modules (Pillow, numpy, pypdf), i.e. a Python without them; ctest shows
"Not Run" for 77 (SKIP_RETURN_CODE), so a missing module is visible and never reads as a pass or as a failure of the code. CI installs the modules and skips nothing.
"""
import re
import sys
import unittest
from pathlib import Path

OPTIONAL_MODULES = ("PIL", "numpy", "pypdf")
SKIP = 77


def main(argv):
    if len(argv) != 2 or not Path(argv[1]).name.startswith("test_") or not argv[1].endswith(".py"):
        print(__doc__)
        return 2
    here = Path(__file__).resolve().parent
    sys.path.insert(0, str(here.parent.parent))
    test = Path(argv[1])
    directory = here if test.parent == Path('.') else test.resolve().parent
    suite = unittest.defaultTestLoader.discover(str(directory), pattern=test.name)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    problems = [text for _, text in result.errors + result.failures]
    if not problems and result.testsRun > 0:
        if len(result.skipped) == result.testsRun:
            print("SKIPPED: every test of %s was skipped (%s)" % (test.name, "; ".join(sorted({reason for _, reason in result.skipped}))))
            return SKIP
        return 0
    if problems and all(re.search(r"ModuleNotFoundError: No module named '(%s)(\.|')" % "|".join(OPTIONAL_MODULES), p) for p in problems):
        missing = sorted({m.group(1) for p in problems for m in re.finditer(r"No module named '(\w+)", p)})
        print("SKIPPED: this Python lacks the module(s) %s (python3 -m pip install -r scripts/tests/requirements.txt)" % ", ".join(missing))
        return SKIP
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
