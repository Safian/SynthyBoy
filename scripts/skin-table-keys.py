#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/skin-table-keys.py [--sizes FILE] [--table NAME [--values KEY...]]
Without --table: per `*.skin_*` table of components/sizes.json the row count and how many rows hold each key.
With --table NAME: the distinct values of the keys --values (default: every key) with the row names that hold each value. Read only; exit 0."""
import argparse
import json
from collections import Counter, defaultdict
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sizes", default=str(Path(__file__).resolve().parent.parent / "components" / "sizes.json"))
    parser.add_argument("--table")
    parser.add_argument("--values", nargs="*")
    args = parser.parse_args()
    data = json.loads(Path(args.sizes).read_text())["sizes"]
    if args.table:
        table = data[args.table]
        keys = args.values or sorted({key for row in table.values() for key in row})
        for key in keys:
            groups = defaultdict(list)
            for name, row in table.items():
                if key in row:
                    groups[json.dumps(row[key], sort_keys=True)].append(name)
            print(f"== {key}: {len(groups)} distinct")
            for value, names in sorted(groups.items(), key=lambda item: -len(item[1])):
                print(f"  {value[:150]}  x{len(names)}  {', '.join(names[:4])}")
        return
    for name, table in data.items():
        if ".skin_" not in name or not isinstance(table, dict):
            continue
        rows = [row for row in table.values() if isinstance(row, dict)]
        if rows:
            counts = Counter(key for row in rows for key in row)
            print(f"{name} ({len(rows)} rows): " + ", ".join(f"{key}={n}" for key, n in sorted(counts.items())))


if __name__ == "__main__":
    main()
