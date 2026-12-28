#!/usr/bin/env python3
# SynthyBoy - skin-replacement-strings.py: list or remove replacementStrings entries of the skin.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/skin-replacement-strings.py [--skin SKIN_TUI_JSON] [--remove KEY...] [--rename "OLD=NEW"...] [--append "KEY=TEXT"...] [--set "KEY=A|B|C"...]
Without --remove: prints one line per `replacementStrings` entry of the page (default skin/TUI.json): the key, the number of strings
and the first three. --remove KEY... (e.g. "Parameter 458") takes the named entries out, keeps the file's formatting and prints the
number removed; a key that has no entry is an error. --rename "OLD=NEW"... gives the entry OLD the key NEW (the entry of a control whose
parameter changed); it is applied before --remove. --append "KEY=TEXT"... adds TEXT as the last string of the entry KEY (skipped when it is
already the last one). --set "KEY=A|B|C"... writes the whole list of the entry KEY (the choices of its parameter changed)."""
import argparse
import json
import re
import sys
from pathlib import Path

parser = argparse.ArgumentParser(usage=__doc__)
parser.add_argument("--skin", type=Path, default=Path(__file__).resolve().parents[1] / "skin" / "TUI.json")
parser.add_argument("--remove", nargs="+", default=[])
parser.add_argument("--rename", nargs="+", default=[])
parser.add_argument("--append", nargs="+", default=[])
parser.add_argument("--set", nargs="+", default=[], dest="lists")
args = parser.parse_args()
text = args.skin.read_text(encoding="utf-8")
rows = json.loads(text)["pageData"]["replacementStrings"]
if not args.remove and not args.rename and not args.append and not args.lists:
    for row in rows:
        print(f"{row['key']}\t{len(row['value'])}\t{', '.join(row['value'][:3])}")
    sys.exit(0)
for item in args.rename:
    old, _, new = item.partition("=")
    text, count = re.subn(r'("key": )' + re.escape(json.dumps(old)) + r'(,\s*"value": \[)', lambda m: m.group(1) + json.dumps(new) + m.group(2), text, count=1)
    if count != 1:
        sys.exit(f"skin-replacement-strings: no entry {old}")
for item in args.append:
    key, _, new = item.partition("=")
    row = next((row for row in rows if row["key"] == key), None)
    if row is None:
        sys.exit(f"skin-replacement-strings: no entry {key}")
    if row["value"][-1] == new:
        continue
    last = json.dumps(row["value"][-1])
    pattern = r'("key": ' + re.escape(json.dumps(key)) + r',\s*"value": \[[^\]]*?)(\n\s*)' + re.escape(last) + r'(\s*\])'
    text, count = re.subn(pattern, lambda m: m.group(1) + m.group(2) + last + "," + m.group(2) + json.dumps(new) + m.group(3), text, count=1)
    if count != 1:
        sys.exit(f"skin-replacement-strings: the entry {key} was not rewritten")
for item in args.lists:
    key, _, values = item.partition("=")
    pattern = r'("key": ' + re.escape(json.dumps(key)) + r',\s*"value": \[)(\n\s*)[^\]]*?(\n\s*\])'
    text, count = re.subn(pattern, lambda m: m.group(1) + m.group(2) + ("," + m.group(2)).join(json.dumps(v) for v in values.split("|")) + m.group(3), text, count=1)
    if count != 1:
        sys.exit(f"skin-replacement-strings: no entry {key}")
for key in args.remove:
    # one entry: `{ "key": KEY, "value": [ strings ] }` with the comma that follows or precedes it
    pattern = r'\s*\{\s*"key": ' + re.escape(json.dumps(key)) + r',\s*"value": \[[^\]]*\]\s*\},?'
    text, count = re.subn(pattern, "", text, count=1)
    if count != 1:
        sys.exit(f"skin-replacement-strings: no entry {key}")
text = re.sub(r',(\s*\])', r'\1', text)   # the removed entry was the last of the array
json.loads(text)
args.skin.write_text(text, encoding="utf-8")
print(f"skin-replacement-strings: {len(args.rename)} entries renamed, {len(args.remove)} entries removed, {len(args.append) + len(args.lists)} lists changed")
