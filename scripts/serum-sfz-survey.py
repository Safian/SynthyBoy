#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-sfz-survey.py [--root DIR] [--grep REGEX] [--sort FIELD]

One line per factory multisample instrument (SFZ): amp_veltrack, volume, region count, velocity layers (distinct lovel-hivel
ranges), the opcodes that change the level (volume, amp_keytrack, loop_mode, xfin/xfout). Used to pick instruments that differ in
layer count and group volume for a velocity sweep. Quiet on success except the table.
"""
import argparse
import re
import sys
from pathlib import Path

DEFAULT_ROOT = "/Library/Audio/Presets/Xfer Records/Serum 2 Presets/Multisamples"
OPCODE = re.compile(r"([A-Za-z0-9_]+)=([^\s]+)")


def parse(text):
    scope = {"global": {}, "master": {}, "group": {}}
    regions = []
    current = None
    kind = None
    for raw in text.splitlines():
        line = raw.split("//")[0]
        for token in re.split(r"(<[a-z]+>)", line):
            if token.startswith("<") and token.endswith(">"):
                kind = token[1:-1]
                if kind in ("global", "master", "group"):
                    scope[kind] = {}
                    if kind == "master":
                        scope["group"] = {}
                    if kind == "global":
                        scope["master"] = {}
                        scope["group"] = {}
                elif kind == "region":
                    merged = {}
                    for s in ("global", "master", "group"):
                        merged.update(scope[s])
                    current = merged
                    regions.append(current)
                continue
            for k, v in OPCODE.findall(token):
                if kind == "region" and current is not None:
                    current[k] = v
                elif kind in scope:
                    scope[kind][k] = v
    return regions


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", default=DEFAULT_ROOT)
    ap.add_argument("--grep", default="")
    ap.add_argument("--sort", default="name", choices=["name", "veltrack", "layers", "volume"])
    a = ap.parse_args()
    rows = []
    for p in sorted(Path(a.root).rglob("*.sfz")):
        if a.grep and not re.search(a.grep, str(p)):
            continue
        regions = parse(p.read_text(errors="replace"))
        if not regions:
            continue
        vt = sorted({r.get("amp_veltrack", "-") for r in regions})
        vol = sorted({r.get("volume", "0") for r in regions}, key=float)
        layers = sorted({(r.get("lovel", "1"), r.get("hivel", "127")) for r in regions}, key=lambda x: int(x[0]))
        extra = sorted({k for r in regions for k in r if k.startswith(("xf", "amp_vel", "amp_key", "loop_mode", "rt_"))})
        rows.append((p.stem, ",".join(vt), ",".join(vol), len(regions), len(layers),
                     " ".join(f"{lo}-{hi}" for lo, hi in layers[:6]), ",".join(extra)))
    key = {"name": lambda r: r[0], "veltrack": lambda r: r[1], "layers": lambda r: -r[4], "volume": lambda r: r[2]}[a.sort]
    for r in sorted(rows, key=key):
        print(f"{r[0]:34s} veltrack={r[1]:8s} volume={r[2]:10s} regions={r[3]:3d} layers={r[4]:2d} [{r[5]}] {r[6]}")
    print(f"{len(rows)} instruments", file=sys.stderr)


if __name__ == "__main__":
    main()
