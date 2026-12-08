#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List the wavetables of a Tables folder with their frame count and the flags of the `clm ` chunk.

Usage: scripts/serum-table-list.py TABLES_DIR [--flags 01000000] [--max-frames N] [--min-frames N]
  One line per table: relative path, frame size, frame count, flags text. Filters: exact flags text, frame count range.
  Quiet on success except for the listing. Exit 0.
"""
import argparse
import re
import struct
import sys
from pathlib import Path


def info(path):
    raw = path.read_bytes()
    pos, size_data, frame, flags, bits = 12, 0, 2048, "", 16
    while pos + 8 <= len(raw):
        cid, size = raw[pos:pos + 4], struct.unpack_from("<I", raw, pos + 4)[0]
        body = raw[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            bits = struct.unpack_from("<H", body, 14)[0]
        elif cid == b"data":
            size_data = size
        elif cid == b"clm ":
            m = re.match(rb"<!>(\d+) ([0-9a-f]+)", body)
            if m:
                frame, flags = int(m.group(1)), m.group(2).decode()
        pos += 8 + size + (size & 1)
    return frame, size_data // (bits // 8) // frame, flags


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dir", type=Path)
    ap.add_argument("--flags")
    ap.add_argument("--max-frames", type=int, default=1 << 30)
    ap.add_argument("--min-frames", type=int, default=0)
    a = ap.parse_args()
    for p in sorted(a.dir.rglob("*.wav")):
        try:
            frame, count, flags = info(p)
        except Exception:
            continue
        if (a.flags is None or flags == a.flags) and a.min_frames <= count <= a.max_frames:
            print(f"{p.relative_to(a.dir)}\t{frame}\t{count}\t{flags}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
