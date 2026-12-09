#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Copy modules of one Serum preset into another (a modulation slot with its source LFO / envelope into a clean probe preset) and set parameters.

Usage: scripts/serum-graft.py BASE.SerumPreset OUT.SerumPreset [--from SOURCE.SerumPreset] [--copy DEST_MODULE=SRC_MODULE]... [--set MODULE[/SUB].PARAM=JSON]... [--key MODULE.KEY=JSON]...
  --copy takes the whole module SRC_MODULE (e.g. ModSlot10, LFO4, Env1) of --from and stores it as DEST_MODULE of BASE (ModSlot0=ModSlot10 puts the slot
  10 of the source into slot 0 of the probe; the source and destination ids inside the slot stay as they are).
  --set changes a plain parameter of a module of the result (MODULE/SUB.PARAM for a sub block: Oscillator0/WTOsc0.kParamTablePos); the value is JSON.
  Quiet on success: prints the output path. Exit 0 / 1.
"""
import argparse
import copy
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import ensure_plain, load_preset, save_preset  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("base", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--from", dest="src", type=Path)
    ap.add_argument("--copy", action="append", default=[])
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--key", action="append", default=[], help="MODULE.KEY=JSON sets a key of the module itself (not of its plainParams), e.g. ModSlot0.source=[12,0]")
    a = ap.parse_args()
    prefix, fmt, data = load_preset(a.base)
    if a.copy:
        if not a.src:
            print("--copy needs --from", file=sys.stderr)
            return 1
        _, _, other = load_preset(a.src)
        for item in a.copy:
            dest, _, src = item.partition("=")
            if src not in other:
                print(f"{src} is not a module of {a.src}", file=sys.stderr)
                return 1
            data[dest] = copy.deepcopy(other[src])
    for item in a.set:
        path, _, value = item.partition("=")
        module, _, param = path.rpartition(".")
        mod = data
        for part in module.split("/"):
            mod = mod[part]
        ensure_plain(mod)[param] = json.loads(value)
    for item in a.key:
        path, _, value = item.partition("=")
        module, _, key = path.rpartition(".")
        data[module][key] = json.loads(value)
    save_preset(a.out, prefix, fmt, data)
    print(a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
