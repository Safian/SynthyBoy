#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Turn the state file that the reference runner dumps (`--probe --preset P --dump-state PREFIX` writes PREFIX.afterset) into a .SerumPreset file.

Usage: scripts/serum-state-to-preset.py STATE.afterset OUT.SerumPreset
  The state is the instrument's own serialisation after it loaded a preset (VST3 state XML, the IComponent element in the JUCE base64 form holding the XferJson container).
  The container is written unchanged, so every tool that reads a .SerumPreset (serum_preset_tool.py, serum-fx-param-values.py) reads the instrument's own saved form: it stores
  every parameter of a unit, the ones a factory file leaves out included.
  Exit 0 on success, 1 when the state has another layout.
"""
import re
import sys

ALPHABET = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"


def juce_base64(text: str) -> bytes:
    size, _, chars = text.partition(".")
    n = int(size)
    bits = 0
    nbits = 0
    out = bytearray()
    for c in chars:
        bits |= ALPHABET.index(c) << nbits
        nbits += 6
        while nbits >= 8:
            out.append(bits & 0xFF)
            bits >>= 8
            nbits -= 8
    return bytes(out[:n])


def main() -> int:
    if len(sys.argv) != 3 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) == 2 else 1
    raw = open(sys.argv[1], "rb").read()
    m = re.search(rb"<IComponent>(.*?)</IComponent>", raw, re.S)
    if not m:
        print("no IComponent element in the state", file=sys.stderr)
        return 1
    blob = juce_base64(m.group(1).decode("ascii").strip())
    if not blob.startswith(b"XferJson"):
        print("the IComponent data is not an XferJson container", file=sys.stderr)
        return 1
    open(sys.argv[2], "wb").write(blob)
    print(f"{sys.argv[2]}: {len(blob)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
