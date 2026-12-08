#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print a subtree of the body of a Serum 2 file (container: `XferJson`, header length, JSON, body size, format 2, zstd + CBOR).

Usage: scripts/serum-dump.py FILE [KEY/KEY/...] [--max-chars N]
  KEY  object key or list index; `*` as the last key lists the sub-keys (or the list length). No path: the top-level keys.
  --max-chars N  cut the output after N characters (default 4000)
  Needs the `zstd` command. Exit 1 when the file, the format or the path is missing.
"""
import argparse
import json
import struct
import subprocess
import sys
from pathlib import Path


def cbor(b, i):
    ib = b[i]
    major, info = ib >> 5, ib & 31
    i += 1
    if info < 24:
        val = info
    elif info in (24, 25, 26, 27):
        n = 1 << (info - 24)
        val = int.from_bytes(b[i:i + n], "big")
        i += n
    else:
        val = None
    if major == 0:
        return val, i
    if major == 1:
        return -1 - val, i
    if major in (2, 3):
        raw = b[i:i + val]
        return (raw.decode("utf-8", "replace") if major == 3 else raw.hex()), i + val
    if major == 4:
        out = []
        for _ in range(val):
            v, i = cbor(b, i)
            out.append(v)
        return out, i
    if major == 5:
        out = {}
        for _ in range(val):
            k, i = cbor(b, i)
            out[k], i = cbor(b, i)
        return out, i
    if major == 6:
        return cbor(b, i)
    if info == 25:
        return struct.unpack(">e", val.to_bytes(2, "big"))[0], i
    if info == 26:
        return struct.unpack(">f", val.to_bytes(4, "big"))[0], i
    if info == 27:
        return struct.unpack(">d", val.to_bytes(8, "big"))[0], i
    return {20: False, 21: True, 22: None}.get(info), i


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", type=Path)
    ap.add_argument("path", nargs="?", default="*")
    ap.add_argument("--max-chars", type=int, default=4000)
    a = ap.parse_args()
    raw = a.file.read_bytes()
    if not raw.startswith(b"XferJson\0"):
        print("not a Serum 2 container", file=sys.stderr)
        return 1
    header = struct.unpack("<Q", raw[9:17])[0]
    pos = 17 + header
    size, fmt = struct.unpack("<II", raw[pos:pos + 8])
    if fmt != 2:
        print(f"body format {fmt} (only zstd + CBOR is read here)", file=sys.stderr)
        return 1
    body = subprocess.run(["zstd", "-dc"], input=raw[pos + 8:], capture_output=True, check=True).stdout
    node, _ = cbor(body, 0)
    for key in filter(None, a.path.split("/")):
        if key == "*":
            node = sorted(node) if isinstance(node, dict) else len(node)
            break
        try:
            node = node[int(key)] if isinstance(node, list) else node[key]
        except (KeyError, IndexError, ValueError):
            print(f"no {key} in {a.path}", file=sys.stderr)
            return 1
    text = json.dumps(node, indent=1)
    print(text[:a.max_chars] + ("..." if len(text) > a.max_chars else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
