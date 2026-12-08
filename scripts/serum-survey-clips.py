#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Survey the clip player and arpeggiator settings of Serum 2 presets.

Usage: scripts/serum-survey-clips.py DIR_OR_FILE... [--limit N]
  Prints one line per preset whose ClipPlayer0 is enabled or whose Arp0 has any non-default parameter: path, ClipPlayer0 params, Arp0 params, the active clip's
  note count, playback / span modes and the number of notes of the longest clip. Ends with counts. Needs the `zstd` command (scripts/serum-dump.py).
"""
import argparse
import importlib.util
import subprocess
import sys
from pathlib import Path

spec = importlib.util.spec_from_file_location("serum_dump", Path(__file__).with_name("serum-dump.py"))
dump = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dump)


def body(path):
    raw = path.read_bytes()
    import struct
    header = struct.unpack("<Q", raw[9:17])[0]
    pos = 17 + header
    fmt = struct.unpack("<II", raw[pos:pos + 8])[1]
    if fmt != 2:
        return None
    data = subprocess.run(["zstd", "-dc"], input=raw[pos + 8:], capture_output=True).stdout
    return dump.cbor(data, 0)[0]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("paths", nargs="+", type=Path)
    ap.add_argument("--limit", type=int, default=0)
    a = ap.parse_args()
    files = [f for p in a.paths for f in ([p] if p.is_file() else sorted(p.rglob("*.SerumPreset")))]
    if a.limit:
        files = files[:a.limit]
    clip_on = arp_on = both = total = 0
    for f in files:
        d = body(f)
        if not isinstance(d, dict):
            continue
        total += 1
        cp = d.get("ClipPlayer0", {}).get("plainParams", {})
        ap0 = d.get("Arp0", {}).get("plainParams", {})
        cp = {} if cp == "default" else cp
        ap0 = {} if ap0 == "default" else ap0
        on = bool(cp.get("kParamEnabled"))
        clip_on += on
        arp_on += bool(ap0)
        both += on and bool(ap0)
        if on or ap0:
            idx = int(cp.get("kParamSpanKeyboardClip", 0))
            clip = d.get(f"MidiClip{idx}", {})
            notes = clip.get("clip", {}).get("notes", [])
            mode = clip.get("plainParams", {})
            print(f"{f.name}\tclip={cp}\tarp={ap0}\tactive={idx} notes={len(notes)} mode={mode}")
    print(f"{total} presets, clip player enabled {clip_on}, arp parameters set {arp_on}, both {both}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
