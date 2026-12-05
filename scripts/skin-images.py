#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Report the pictures of a skin folder: how many, how large once decoded, which are copies of each other.

usage: skin-images.py [SKIN_DIR] [--top N] [--groups N] [--max-count N] [--max-rgba-mb N]
  SKIN_DIR        folder with the skin JSON files and PNGs (default: skin)
  --top N         list the N largest pictures by decoded size (default 10)
  --groups N      list the N largest groups of byte-identical files and of name families (default 10)
  --max-count N, --max-rgba-mb N   exit 1 when the skin has more pictures or more decoded megabytes than this

Decoded size is width * height * 4 bytes (one RGBA allocation per file, what a host keeps after decoding). A name family is the
file name without its size, state and number parts (selector_face_391x56_disabled.png -> selector_face). Prints a summary; exit 0,
or 1 when a limit is exceeded or a file is not a PNG."""
import argparse
import collections
import hashlib
import re
import struct
import sys
from pathlib import Path

PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def png_size(data: bytes) -> tuple[int, int]:
    if data[:8] != PNG_MAGIC or data[12:16] != b"IHDR":
        raise ValueError("not a PNG")
    return struct.unpack(">II", data[16:24])


def family(name: str) -> str:
    stem = name.rsplit(".", 1)[0]
    stem = re.sub(r"_[0-9a-f]{8}$", "", stem)
    stem = re.sub(r"_\d+x\d+", "", stem)
    stem = re.sub(r"_(on|off|disabled|inactive|active|prev|next|pressed)\b", "", stem)
    stem = re.sub(r"[_ ]?\d+$", "", stem)
    return stem


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("skin_dir", nargs="?", default="skin")
    ap.add_argument("--top", type=int, default=10)
    ap.add_argument("--groups", type=int, default=10)
    ap.add_argument("--max-count", type=int)
    ap.add_argument("--max-rgba-mb", type=float)
    args = ap.parse_args()

    root = Path(args.skin_dir)
    json_text = "".join(p.read_text(errors="replace") for p in sorted(root.glob("*.json")))
    files = sorted(root.glob("*.png"))
    if not files:
        print(f"skin-images: no PNG in {root}", file=sys.stderr)
        return 1

    rows = []
    by_hash: dict[str, list[str]] = collections.defaultdict(list)
    by_family: dict[str, list[tuple[str, int]]] = collections.defaultdict(list)
    by_size: dict[tuple[int, int], int] = collections.Counter()
    for path in files:
        data = path.read_bytes()
        try:
            w, h = png_size(data)
        except ValueError:
            print(f"skin-images: {path} is not a PNG", file=sys.stderr)
            return 1
        rgba = w * h * 4
        refs = json_text.count(f'"{path.name}"')
        rows.append((rgba, w, h, len(data), refs, path.name))
        by_hash[hashlib.sha256(data).hexdigest()].append(path.name)
        by_family[family(path.name)].append((path.name, rgba))
        by_size[(w, h)] += 1

    total_rgba = sum(r[0] for r in rows)
    total_file = sum(r[3] for r in rows)
    copies = {h: names for h, names in by_hash.items() if len(names) > 1}
    copy_files = sum(len(n) - 1 for n in copies.values())
    copy_rgba = sum(next(r[0] for r in rows if r[5] == names[0]) * (len(names) - 1) for names in copies.values())
    unreferenced = [r for r in rows if r[4] == 0]
    mb = 1024 * 1024

    print(f"pictures: {len(rows)}  files {total_file / mb:.1f} MB  decoded {total_rgba / mb:.1f} MB  distinct sizes {len(by_size)}")
    print(f"byte-identical copies: {copy_files} files in {len(copies)} groups, decoded {copy_rgba / mb:.1f} MB")
    print(f"not named in the skin JSON: {len(unreferenced)} files, decoded {sum(r[0] for r in unreferenced) / mb:.1f} MB")
    print(f"largest {args.top} by decoded size:")
    for rgba, w, h, size, refs, name in sorted(rows, reverse=True)[: args.top]:
        print(f"  {rgba / mb:7.1f} MB  {w}x{h}  used {refs}x  {name}")
    print(f"largest {args.groups} name families (files, decoded MB):")
    for fam, members in sorted(by_family.items(), key=lambda kv: -sum(m[1] for m in kv[1]))[: args.groups]:
        print(f"  {len(members):4d}  {sum(m[1] for m in members) / mb:7.1f} MB  {fam}")
    print(f"largest {args.groups} groups of byte-identical files:")
    for names in sorted(copies.values(), key=len, reverse=True)[: args.groups]:
        print(f"  {len(names):4d}  {names[0]}  = {names[1]}{' ...' if len(names) > 2 else ''}")

    bad = 0
    if args.max_count is not None and len(rows) > args.max_count:
        print(f"skin-images: {len(rows)} pictures, limit {args.max_count}", file=sys.stderr)
        bad = 1
    if args.max_rgba_mb is not None and total_rgba / mb > args.max_rgba_mb:
        print(f"skin-images: decoded {total_rgba / mb:.1f} MB, limit {args.max_rgba_mb}", file=sys.stderr)
        bad = 1
    return bad


if __name__ == "__main__":
    sys.exit(main())
