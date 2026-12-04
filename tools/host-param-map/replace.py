#!/usr/bin/env python3
"""Literal replacements over files: replace.py <rules.tsv> <file>...   (rules.tsv: OLD<TAB>NEW per line; each OLD must occur in at least one file, else exit 1)."""
import sys
from pathlib import Path

rules = [line.rstrip("\n").split("\t") for line in Path(sys.argv[1]).read_text(encoding="utf-8").splitlines() if line and not line.startswith("#")]
files = [Path(p) for p in sys.argv[2:]]
texts = {p: p.read_text(encoding="utf-8") for p in files}
bad = 0
for old, new in rules:
    hits = sum(t.count(old) for t in texts.values())
    if not hits:
        print(f"not found: {old!r}")
        bad = 1
    texts = {p: t.replace(old, new) for p, t in texts.items()}
for p, t in texts.items():
    p.write_text(t, encoding="utf-8")
sys.exit(bad)
