#!/usr/bin/env python3
# SynthyBoy - skin-replacement-strings.py: list or remove replacementStrings entries of the skin.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-replacement-strings.py [--skin SKIN_TUI_JSON] [--remove KEY...]
Without --remove: prints one line per `replacementStrings` entry of the page (default skin/TUI.json): the key, the number of strings
and the first three. --remove KEY... (e.g. "Parameter 458") takes the named entries out, keeps the file's formatting and prints the
number removed; a key that has no entry is an error."""
import argparse
import json
import re
import sys
from pathlib import Path

parser = argparse.ArgumentParser(usage=__doc__)
parser.add_argument("--skin", type=Path, default=Path(__file__).resolve().parents[1] / "skin" / "TUI.json")
parser.add_argument("--remove", nargs="+", default=[])
args = parser.parse_args()
text = args.skin.read_text(encoding="utf-8")
rows = json.loads(text)["pageData"]["replacementStrings"]
if not args.remove:
    for row in rows:
        print(f"{row['key']}\t{len(row['value'])}\t{', '.join(row['value'][:3])}")
    sys.exit(0)
for key in args.remove:
    # one entry: `{ "key": KEY, "value": [ strings ] }` with the comma that follows or precedes it
    pattern = r'\s*\{\s*"key": ' + re.escape(json.dumps(key)) + r',\s*"value": \[[^\]]*\]\s*\},?'
    text, count = re.subn(pattern, "", text, count=1)
    if count != 1:
        sys.exit(f"skin-replacement-strings: no entry {key}")
text = re.sub(r',(\s*\])', r'\1', text)   # the removed entry was the last of the array
json.loads(text)
args.skin.write_text(text, encoding="utf-8")
print(f"skin-replacement-strings: {len(args.remove)} entries removed")
