#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Report the pictures of a skin folder: how many, how large once decoded, which are copies of each other.

usage: skin-images.py [SKIN_DIR] [--top N] [--groups N] [--max-count N] [--max-rgba-mb N] [--strips] [--frames NAME:I,J,.. --out FILE]
  SKIN_DIR        folder with the skin JSON files and PNGs (default: skin)
  --top N         list the N largest pictures by decoded size (default 10)
  --groups N      list the N largest groups of byte-identical files and of name families (default 10)
  --max-count N, --max-rgba-mb N   exit 1 when the skin has more pictures or more decoded megabytes than this
  --strips        list only the film strips (pictures named with `numFrames` by a Knob or an Image): widget, frames, frame size, decoded MB, users
  --frames NAME:I,J,..  with --out FILE: write the frames I, J, .. of the strip NAME side by side (on the page ground, enlarged by --zoom) into FILE
                  to look at what moves between frames (needs Pillow); the frame count is read from the skin JSON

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
# A film strip reference in the skin JSON: a widget data object (no nested object) that holds `numFrames` next to a Knob `filmStrip` or an Image `image`.
STRIP_DATA = re.compile(r'\{[^{}]*"numFrames"[^{}]*\}')
STRIP_NAME = re.compile(r'"(filmStrip|image)":\s*"([^"]+)"')
STRIP_COUNT = re.compile(r'"numFrames":\s*(\d+)')


def strip_refs(json_text: str) -> list[tuple[str, str, int]]:
    """(key, picture name, frame count) of every film strip reference."""
    refs = []
    for block in STRIP_DATA.findall(json_text):
        key, name = STRIP_NAME.search(block).groups()
        refs.append((key, name, int(STRIP_COUNT.search(block).group(1))))
    return refs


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


def film_strips(root: Path, json_text: str) -> list[tuple[int, str, str, int, int, int, int]]:
    """(decoded bytes, name, widget, frames, frame width, frame height, users) of every film strip of the skin, largest first."""
    found: dict[tuple[str, str, int], int] = collections.Counter()
    for key, name, frames in strip_refs(json_text):
        found[(name, "Knob" if key == "filmStrip" else "Image", int(frames))] += 1
    rows = []
    for (name, widget, frames), users in found.items():
        w, h = png_size((root / name).read_bytes())
        rows.append((w * h * 4, name, widget, frames, w, h // frames, users))
    return sorted(rows, reverse=True)


def print_strips(root: Path, json_text: str) -> None:
    mb = 1024 * 1024
    rows = film_strips(root, json_text)
    print(f"film strips: {len(rows)}  decoded {sum(r[0] for r in rows) / mb:.1f} MB")
    for rgba, name, widget, frames, w, h, users in rows:
        print(f"  {rgba / mb:7.2f} MB  {widget:5s}  {frames:3d} frames of {w}x{h}  used {users}x  {name}")


def write_frames(root: Path, json_text: str, spec: str, out: str, zoom: int) -> int:
    from PIL import Image
    name, _, picks = spec.partition(":")
    counts = {f for _, n, f in strip_refs(json_text) if n == name}
    if len(counts) != 1:
        print(f"skin-images: {name} is not a film strip of the skin (frame counts found: {sorted(counts)})", file=sys.stderr)
        return 1
    frames = counts.pop()
    strip = Image.open(root / name).convert("RGBA")
    height = strip.height // frames
    indices = [int(i) for i in picks.split(",")] if picks else [0, frames // 2, frames - 1]
    sheet = Image.new("RGBA", (strip.width * len(indices), height), (9, 13, 25, 255))   # only a viewing ground for this sheet
    for column, index in enumerate(indices):
        sheet.alpha_composite(strip.crop((0, index * height, strip.width, (index + 1) * height)), (column * strip.width, 0))
    sheet.resize((sheet.width * zoom, sheet.height * zoom), Image.Resampling.NEAREST).save(out)
    print(f"skin-images: {name} frames {indices} of {frames} ({strip.width}x{height}) -> {out}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("skin_dir", nargs="?", default="skin")
    ap.add_argument("--top", type=int, default=10)
    ap.add_argument("--groups", type=int, default=10)
    ap.add_argument("--max-count", type=int)
    ap.add_argument("--max-rgba-mb", type=float)
    ap.add_argument("--strips", action="store_true")
    ap.add_argument("--frames")
    ap.add_argument("--out")
    ap.add_argument("--zoom", type=int, default=1)
    args = ap.parse_args()

    root = Path(args.skin_dir)
    json_text = "".join(p.read_text(errors="replace") for p in sorted(root.glob("*.json")))
    if args.frames:
        if not args.out:
            print("skin-images: --frames needs --out FILE", file=sys.stderr)
            return 1
        return write_frames(root, json_text, args.frames, args.out, args.zoom)
    if args.strips:
        print_strips(root, json_text)
        return 0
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
