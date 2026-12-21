# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The committed skin archives (`mpc-package/skins/*.zip`) are what `scripts/build-studio-skin.py` builds from `skin/` and `components/` now: the same member
names, and the same bytes in every member that is not a picture. Pictures are left out because font rasterising differs between machines, and
`manifest.json` because it records the source commit."""
import subprocess
import sys
import tempfile
import unittest
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
ARCHIVES = REPO_ROOT / "mpc-package" / "skins"
BUILDER = REPO_ROOT / "scripts" / "build-studio-skin.py"


def members(path):
    with zipfile.ZipFile(path) as archive:
        return {name: archive.read(name) for name in archive.namelist() if not name.endswith("/")}


def compared(name):
    return not name.endswith(".png") and Path(name).name != "manifest.json"


class SkinArchivesMatchGeneratorTest(unittest.TestCase):
    def test_every_committed_archive_is_the_generator_output(self):
        committed = sorted(ARCHIVES.glob("*.zip"))
        self.assertTrue(committed, "no skin archive in mpc-package/skins")
        with tempfile.TemporaryDirectory() as tmp:
            def build(archive):
                output = Path(tmp) / archive.name
                # one process per variant: the generator's caches are palette-specific
                result = subprocess.run([sys.executable, str(BUILDER), str(output), "--variant", archive.stem.lower()],
                                        cwd=REPO_ROOT, capture_output=True, text=True)
                return archive, output, result

            with ThreadPoolExecutor(max_workers=3) as pool:
                builds = list(pool.map(build, committed))
            problems = []
            for archive, output, result in builds:
                if result.returncode:
                    problems.append(f"{archive.name}: the generator failed: {(result.stderr or result.stdout).strip()[-400:]}")
                    continue
                old, new = members(archive), members(output)
                names = sorted(set(old) ^ set(new))
                changed = sorted(name for name in set(old) & set(new) if compared(name) and old[name] != new[name])
                if names:
                    problems.append(f"{archive.name}: member names differ ({len(names)}): {', '.join(names[:10])}")
                if changed:
                    problems.append(f"{archive.name}: content differs ({len(changed)}): {', '.join(changed[:10])}")
        self.assertFalse(problems, "rebuild with scripts/build-studio-skin.py --all --zip:\n" + "\n".join(problems))


if __name__ == "__main__":
    unittest.main()
