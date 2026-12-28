#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/check-osc-detail-text.py [--gap PX]
Measures the captions of the oscillator detail pages (shell-mpc/ui/osc_detail_layout.h) in the skin's font: a dial or number caption keeps PX (default 10) to the caption beside it, stays on
the screen, and a group caption fits its group. Controls on the same place are variants of each other (one shows at a time). Prints the offenders; exit code 1 when there are any."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from components.native.button.button import bold  # noqa: E402
from components.native.osc_detail.osc_detail import layout  # noqa: E402

FONT = bold(24)  # the dial and group captions: font height 36.5 of the skin is 24 px


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--gap", type=int, default=10)
    gap = parser.parse_args().gap
    pages, controls, groups, _ = layout()
    bad = []
    for page in pages:
        spans = []
        for c in controls:
            if c["page"] == page and c["part"] in ("Dial", "DialBi", "Number"):
                x, y, w, _ = c["rect"]
                text = FONT.getlength(c["label"])
                spans.append((x + (w - text) / 2, x + (w + text) / 2, tuple(c["rect"]), c["label"]))
        for i, a in enumerate(spans):
            if a[0] < 0 or a[1] > 1280:
                bad.append(f"{page}: {a[3]} leaves the screen")
            for b in spans[i + 1:]:
                if a[2] != b[2] and a[2][1] == b[2][1] and a[0] < b[1] + gap and b[0] < a[1] + gap:
                    bad.append(f"{page}: {a[3]} and {b[3]} are {max(b[0] - a[1], a[0] - b[1]):.0f} px apart")
        bad += [f"{page}: group {g['title']} is {FONT.getlength(g['title']):.0f} px in {g['rect'][2]}" for g in groups if g["page"] == page and FONT.getlength(g["title"]) > g["rect"][2]]
    print("\n".join(bad) or "osc detail captions: ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
