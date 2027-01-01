#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Check the MPC browser presets shipped alongside the native preset pack."""

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import xml.etree.ElementTree as ET

ALPHABET = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"
PLUGIN_PATH = "/nvme/VST2 Plugins/Safian - VST - SynthyBoy/VST/synthyboy-arm64.so"


def decode_state(encoded):
    """Read JUCE's length-prefixed, least-significant-bit-first encoding."""
    count, data = encoded.split(".", 1)
    size = int(count)
    if size < 160 or len(data) != (size * 8 + 5) // 6:
        raise ValueError("invalid state length")
    bits = 0
    bit_count = 0
    output = bytearray()
    for char in data:
        bits |= ALPHABET.index(char) << bit_count
        bit_count += 6
        if bit_count >= 8:
            output.append(bits & 255)
            bits >>= 8
            bit_count -= 8
    if bits or len(output) != size:
        raise ValueError("invalid state padding")
    return output


def verify(content, release=False):
    index = json.loads((content / "presets/index.json").read_bytes())
    indexed = {entry["name"]: entry for entry in index["presets"]}
    if not indexed or len(indexed) != index["count"] or len(indexed) != len(index["presets"]):
        raise ValueError("invalid preset count or duplicate names in the native index")

    # The MPC splits the browser file name NNN-[Group-]Folder-Name.xpl at every "-".
    dashed = sorted(v for e in indexed.values() for v in (e["name"], e["group"]) if "-" in v)
    if dashed:
        raise ValueError(f'hyphen in a preset or group name (the MPC splits the file name at it): {", ".join(dashed)}')

    browser = content / "browser-presets"
    files = sorted(browser.iterdir())
    if len(files) != len(indexed) + 1:   # and Init
        raise ValueError("browser preset count differs from the native index")
    names = set()
    for number, path in enumerate(files):
        try:
            if path.is_symlink() or not path.is_file():
                raise ValueError("expected a regular file")
            raw = path.read_bytes()
            if b"\n" in raw.replace(b"\r\n", b""):
                raise ValueError("expected CRLF line endings")
            root = ET.fromstring(raw)
            name = root.findtext("preset")
            group = indexed.get(name, {}).get("group")
            init = number == 0 and name == "Init"
            if not (init or group) or name in names or path.name != (
                    "000-Init.xpl" if init else f"{number:03d}-{group}-{name}.xpl"):
                raise ValueError("preset name, group or number differs from the native index")
            plugin = root.find("PLUGIN")
            if plugin is None or plugin.get("file") != PLUGIN_PATH or plugin.get("uid") != "53665342":
                raise ValueError("invalid plugin descriptor")
            data = decode_state(root.findtext("state", "").strip())
            if data[:4] != b"CcnK" or data[8:12] != b"FBCh" or data[16:20] != b"SfSB":
                raise ValueError("invalid bank header")
            if struct.unpack_from(">I", data, 24)[0] != len(files):
                raise ValueError("invalid bank program count")
            if struct.unpack_from(">I", data, 156)[0] != len(data) - 160:
                raise ValueError("invalid chunk length")
            state = json.loads(data[160:])
            if state.get("mpcProgramName") != name or state.get("format") != "synthyboy-state":
                raise ValueError("invalid native program state")
            if init:
                if state.get("mpcProgram") != 0 or state.get("params") != {}:
                    raise ValueError("Init is not program 0 with the default values")
                names.add(name)
                continue
            native = json.loads((content / "presets" / indexed[name]["path"]).read_bytes())
            if native["meta"]["name"] != name or any(
                    key not in state or state[key] != value for key, value in native["state"].items()):
                raise ValueError("browser state differs from the native preset")
            names.add(name)
        except (ValueError, KeyError, ET.ParseError) as exc:
            raise ValueError(f"{path.name}: {exc}") from exc

    # A project finds the name of its preset by position: the released order must stand, and a release fixes every preset.
    order = [line for line in (content / "preset-order.txt").read_text(encoding="utf-8").splitlines()
             if line and not line.startswith("#")]
    shown = [path.stem.split("-")[-1] for path in files[1:]]
    if shown[:len(order)] != order:
        raise ValueError("the browser presets do not start with the order of preset-order.txt")
    if release and len(order) != len(shown):
        raise ValueError(f"presets without a fixed place (sync-browser-presets.py --lock): {', '.join(shown[len(order):])}")

    # The published receipt binds the checked browser states to the native pack they came with.
    paths = sorted([*files, content / "presets/contentpack.json"])
    receipt = "".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(content).as_posix()}\n"
                      for p in paths)
    if (content / "browser-presets.sha256").read_text(encoding="utf-8") != receipt:
        raise ValueError("browser set and native preset manifest differ from the published checksums")
    return len(files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("content", type=Path)
    parser.add_argument("--release", action="store_true", help="also require a fixed place for every preset")
    args = parser.parse_args()
    try:
        count = verify(args.content, args.release)
    except (OSError, ValueError, KeyError) as exc:
        print(exc, file=sys.stderr)
        return 1
    print(f"{count} MPC browser presets verified")
    return 0


if __name__ == "__main__":
    sys.exit(main())
