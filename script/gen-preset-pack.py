#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Generate or check the factory preset pack from script/src/presets."""

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "script/src/presets"
OUTPUT = ROOT / "content/presets"
INDEX_TOOL = ROOT / "scripts/build-preset-index.py"
PACK_TOOL = ROOT / "tools/contentpack/contentpack.py"


def generate(source, candidate):
    presets = sorted(source.rglob("*.sbpreset"))
    if not presets:
        raise ValueError(f"No .sbpreset files below {source}")
    for preset in presets:
        relative = preset.relative_to(source)
        if preset.is_symlink() or not preset.is_file():
            raise ValueError(f"Preset must be a regular file: {preset}")
        dst = candidate / relative
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(preset, dst)
    subprocess.run([sys.executable, INDEX_TOOL, "--presets-dir", candidate], check=True, stdout=subprocess.DEVNULL)
    meta = json.loads((source / "pack.json").read_text(encoding="utf-8"))
    if not isinstance(meta, dict) or not isinstance(meta.get("description"), str):
        raise ValueError(f"{source / 'pack.json'} must contain a pack description")
    meta["description"] = meta["description"].replace("{count}", str(len(presets)))
    (candidate / "contentpack.json").write_text(json.dumps(meta, ensure_ascii=False), encoding="utf-8")
    subprocess.run([sys.executable, PACK_TOOL, "manifest", "--dir", candidate], check=True, stdout=subprocess.DEVNULL)
    return len(presets)


def pack_files(folder):
    if folder.is_symlink() or (folder.exists() and not folder.is_dir()):
        raise ValueError(f"Expected a generated pack directory: {folder}")
    files = set()
    for path in folder.rglob("*"):
        relative = path.relative_to(folder)
        if not path.is_symlink() and path.is_dir():
            continue
        if not path.is_symlink() and path.is_file() and (
            path.suffix == ".sbpreset" or relative.as_posix() in ("index.json", "contentpack.json")
        ):
            files.add(relative)
        else:
            raise ValueError(f"Unexpected file in generated pack: {path}")
    return files


def show_differences(candidate, destination, expected, existing):
    different = expected ^ existing
    different.update(path for path in expected & existing
                     if (candidate / path).read_bytes() != (destination / path).read_bytes())
    for path in sorted(different):
        print(f"Preset pack differs: {destination / path}", file=sys.stderr)
    return bool(different)


def publish(candidate, destination, scratch):
    # Serialise writers and keep the previous complete pack until the new one is in place.
    lock = destination.with_name(f".{destination.name}.generating")
    lock.mkdir()
    try:
        existing = pack_files(destination)
        expected = pack_files(candidate)
        if existing == expected and all((destination / p).read_bytes() == (candidate / p).read_bytes()
                                        for p in expected):
            return
        if existing and Path("contentpack.json") not in existing:
            raise ValueError(f"{destination} contains presets without a generated manifest")
        backup = scratch / "previous"
        if destination.exists():
            destination.rename(backup)
        try:
            candidate.rename(destination)
        except BaseException:
            if backup.exists():
                backup.rename(destination)
            raise
    finally:
        lock.rmdir()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--out", type=Path, default=OUTPUT)
    parser.add_argument("--check", action="store_true", help="compare against a fresh render without writing the output")
    args = parser.parse_args()
    source = args.source.resolve()
    out = args.out.absolute()
    resolved_out = out.resolve()
    if source == resolved_out or source in resolved_out.parents or resolved_out in source.parents:
        parser.error("source and output must be separate directories")

    try:
        if not args.check:
            out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".preset-pack-", dir=None if args.check else out.parent) as temp:
            scratch = Path(temp)
            candidate = scratch / "candidate"
            candidate.mkdir()
            count = generate(source, candidate)
            if args.check:
                if show_differences(candidate, out, pack_files(candidate), pack_files(out)):
                    print("Regenerate with python3 script/gen-preset-pack.py", file=sys.stderr)
                    return 1
            else:
                publish(candidate, out, scratch)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"gen-preset-pack: {error}\n")
    print(f"Factory preset pack {'is current' if args.check else 'generated'} ({count} presets)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
