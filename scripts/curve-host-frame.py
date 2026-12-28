#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/curve-host-frame.py OUT.png WIDTH HEIGHT [--radius N] [--border N]
Writes the host picture of a drawn window (`window_frame` in components/native/panel/panel.py): ground, keyline, transparent corners; radius and line width default to the theme's. Safe to run twice."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from components.native.panel.panel import window_frame  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out")
    parser.add_argument("width", type=int)
    parser.add_argument("height", type=int)
    parser.add_argument("--radius", type=int)
    parser.add_argument("--border", type=int)
    args = parser.parse_args()
    window_frame(args.width, args.height, args.radius, args.border).save(args.out)
    print(f"curve-host-frame: wrote {args.out} ({args.width}x{args.height})")


if __name__ == "__main__":
    main()
