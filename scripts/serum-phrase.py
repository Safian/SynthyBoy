#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print a note list (key:velocity:start:length,...) of groups of overlapping notes.

Usage: scripts/serum-phrase.py (--groups N --size K | --sizes S1,S2,...) [--coverage] [--first-start S] [--spacing SEC] [--stagger SEC] [--length SEC] [--key 36] [--key-step 7] [--key-mod 36]
  N groups of K notes: the notes of a group start STAGGER seconds apart and end together (so the j-th note of a group starts while j notes are held),
  groups start SPACING seconds apart; --size 1 gives detached notes. Every note has its own key (KEY + KEY-STEP x serial mod KEY-MOD) so a demodulation at the
  key frequency separates them. The note serial is the position in the list. Prints one line. Exit 0.
"""
import argparse


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--groups", type=int)
    ap.add_argument("--size", type=int)
    ap.add_argument("--sizes", help="group sizes one after the other (comma separated, e.g. 1,2,3,1,4) instead of --groups N --size K")
    ap.add_argument("--coverage", action="store_true", help="print the (serial, held) pair of every note instead of the note list")
    ap.add_argument("--first-start", type=float, default=0.1)
    ap.add_argument("--spacing", type=float, default=1.2)
    ap.add_argument("--stagger", type=float, default=0.1)
    ap.add_argument("--length", type=float, default=0.7, help="length of the first note of a group")
    ap.add_argument("--key", type=int, default=36)
    ap.add_argument("--key-step", type=int, default=7)
    ap.add_argument("--key-mod", type=int, default=36, help="keys run KEY + (KEY-STEP x serial) % KEY-MOD, so notes that sound together are far apart in pitch")
    a = ap.parse_args()
    sizes = [int(x) for x in a.sizes.split(",")] if a.sizes else [a.size] * a.groups
    notes, serial, pairs = [], 0, []
    for g, size in enumerate(sizes):
        t0 = a.first_start + g * a.spacing
        for j in range(size):
            pairs.append(f"({serial},{j})")
            notes.append(f"{a.key + (a.key_step * serial) % a.key_mod}:64:{t0 + j * a.stagger:.3f}:{a.length - j * a.stagger:.3f}")
            serial += 1
    print(" ".join(pairs) if a.coverage else ",".join(notes))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
