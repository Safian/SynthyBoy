#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/prune-skin.py [--check]
Deletes from skin/ what scripts/validate_synthyboy_skin.py reports as unreachable: definitions of defs_*.json no tab reaches, and pictures no reachable definition names. Run it after
the generator dropped or renamed a cell. --check only lists them. Exit code 1 when other errors remain (or, with --check, when there is anything to delete)."""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def errors():
    run = subprocess.run([sys.executable, str(ROOT / "scripts/validate_synthyboy_skin.py"), "--schema-only", str(ROOT / "skin")], capture_output=True, text=True)
    found = [line for line in (run.stderr + run.stdout).splitlines() if line.startswith("ERROR")]
    return found or ([run.stderr[-600:] or "ERROR   the validator failed"] if run.returncode else [])


def main():
    if set(sys.argv[1:]) - {"--check"}:
        sys.exit(__doc__)
    deleted = []
    while True:
        found = errors()
        definitions = [m.groups() for line in found if (m := re.search(r"definition '([^']+)' \(([^)]+)\) is not reachable", line))]
        pictures = [m[1] for line in found if (m := re.search(r"skin picture '([^']+)' is named by no reachable", line))]
        if "--check" in sys.argv or not (definitions or pictures):
            break
        for file in {file for _, file in definitions}:
            path = ROOT / "skin" / file
            data = json.loads(path.read_text(encoding="utf-8"))
            home = data["componentDefinitions"]
            gone = {key for key, where in definitions if where == file}
            home["localComponentDefinitions"] = [item for item in home["localComponentDefinitions"] if item["key"] not in gone]
            path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        for name in pictures:
            (ROOT / "skin" / name).unlink()
        deleted += [key for key, _ in definitions] + pictures
    print("\n".join(found[:20]) if found else f"skin: ok, {len(deleted)} deleted" + (": " + ", ".join(deleted[:12]) if deleted else ""))
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
