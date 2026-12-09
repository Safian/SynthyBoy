#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Census of the clip player state of the factory presets: enabled, selected clip stored, mode values stored on the selected clip.

Usage: scripts/serum-clip-census.py --serum-root DIR [--category A,B] [--list KEY=VALUE]
  Reads every preset under DIR/Presets with scripts/serum_preset_tool.py. For presets with ClipPlayer0 `kParamEnabled` on, counts how many store
  `kParamSpanKeyboardClip`, and for the clip selected by it (slot 0 when absent) the stored values of `kParamPlaybackMode` and `kParamSpanKeyboardMode`
  (`-` when not stored); --list KEY=VALUE (a key of the summary, e.g. `select=none`) prints the presets of that class. Exit 0 / 1.
"""
import argparse
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import load_preset  # noqa: E402


def plain(module):
    pp = module.get("plainParams") if isinstance(module, dict) else None
    return pp if isinstance(pp, dict) else {}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--serum-root", type=Path, required=True)
    ap.add_argument("--category")
    ap.add_argument("--list", metavar="KEY=VALUE")
    a = ap.parse_args()
    root = a.serum_root / "Presets"
    cats = {c.strip() for c in a.category.split(",")} if a.category else None
    count, members, total = defaultdict(Counter), defaultdict(list), 0
    for path in sorted(root.rglob("*.SerumPreset")):
        rel = path.relative_to(root)
        if cats and (len(rel.parts) < 3 or rel.parts[1] not in cats):
            continue
        try:
            data = load_preset(path)[2]
        except Exception:  # noqa: BLE001 - an unreadable preset is skipped
            continue
        total += 1
        cp = plain(data.get("ClipPlayer0"))
        if not cp.get("kParamEnabled", 0.0):
            continue
        sel = cp.get("kParamSpanKeyboardClip")
        clip = plain(data.get(f"MidiClip{int(sel) if sel is not None else 0}"))
        facts = {"select": "none" if sel is None else "stored", "playback": str(clip.get("kParamPlaybackMode", "-")), "span": str(clip.get("kParamSpanKeyboardMode", "-")),
                 "active_clips": str(len(data["ClipPlayer0"].get("activeClips", [])) if isinstance(data.get("ClipPlayer0"), dict) else 0)}
        facts["class"] = f"select={facts['select']} span={facts['span']}"
        for k, v in facts.items():
            count[k][v] += 1
            members[(k, v)].append(str(rel))
    print(f"presets {total}, clip player enabled {sum(count['select'].values())}")
    for k in ("class", "playback", "span", "active_clips"):
        print(f"{k}: " + ", ".join(f"{v} {n}" for v, n in count[k].most_common()))
    if a.list:
        k, _, v = a.list.partition("=")
        for m in members.get((k, v), []):
            print(m)
    return 0


if __name__ == "__main__":
    sys.exit(main())
