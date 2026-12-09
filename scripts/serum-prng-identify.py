#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Tests whether consecutive start draws (Q0.16 turns, +-TOL extraction error) are the output of a small linear congruential generator.

Usage: scripts/serum-prng-identify.py V1 V2 V3 ... [--tol N] [--min-run N] [--selftest] [--scan] [--stream-file FILE] [--seeds N] [--outputs N] [--offsets N]
  For every candidate generator (32-bit and 31-bit LCGs with well known constants, every 16-bit output window) the states whose window is within TOL of V1
  are enumerated (the other bits of the state are unknown), the generator is stepped and the output compared with the next values; a state that reproduces
  the first --min-run values (default 6) is printed. --selftest replaces the values by 12 outputs of a known generator and expects a match.
  --scan: seeded generators instead: xorshift32, xorshift64 and xorshift64*, xorshift128+, xoroshiro128+, PCG32, the minimal-standard LCGs (16807, 48271), Numerical
  Recipes and MSVC rand (15-bit output), each read as the high 16 bits, the low 16 bits and as a float in [0, 1) (value / range scaled to Q0.16), for the seeds
  0 .. --seeds - 1 (default 65536) and the first --outputs outputs (default 600); the values are searched as a run (--min-run) anywhere in the outputs. --stream-file reads the values
  from the second column of a stream list (scripts/serum-stream-assemble.py output). Prints family, reading, seed and offset of a match.
  Exit 0 when something matches; 1 otherwise.
"""
import argparse
import sys
from pathlib import Path

import numpy as np

LCG = {
    "numrec": (1664525, 1013904223),
    "msvc": (214013, 2531011),
    "ansic": (1103515245, 12345),
    "borland": (22695477, 1),
    "glibc-old": (69069, 1),
    "lehmer": (134775813, 1),
    "turbo": (0x08088405, 1),
    "cc65": (16843009, 826366247),
    "park": (16807, 0),
    "minstd2": (48271, 0),
    "randu": (65539, 0),
    "knuth32": (1812433253, 0),
    "pcg-mul32": (747796405, 2891336453),
}


def dist(out, v):
    d = (out.astype(np.int64) - int(v)) % 65536
    return np.minimum(d, 65536 - d)


def search(values, tol, min_run):
    hits = []
    for name, (mul, inc) in LCG.items():
        for mod_bits in (32, 31):
            mask = np.uint64((1 << mod_bits) - 1)
            for shift in range(0, mod_bits - 15):
                lo = np.arange(1 << shift, dtype=np.uint64)
                hi = np.arange(1 << (mod_bits - 16 - shift), dtype=np.uint64)
                wins = np.array([(values[0] + o) & 0xFFFF for o in range(-tol, tol + 1)], dtype=np.uint64)
                states = ((hi[:, None, None] << np.uint64(16 + shift)) | (wins[None, :, None] << np.uint64(shift)) | lo[None, None, :]).ravel() & mask
                cur = states
                for i in range(min_run):
                    out = (cur >> np.uint64(shift)) & np.uint64(0xFFFF)
                    ok = dist(out, values[i]) <= tol
                    cur, states = cur[ok], states[ok]
                    if len(cur) == 0:
                        break
                    cur = (cur * np.uint64(mul) + np.uint64(inc)) & mask
                for s in states[:3]:
                    hits.append((name, mod_bits, shift, int(s)))
    return hits


M64 = (1 << 64) - 1


def circ(out, v):
    d = (out.astype(np.int64) - int(v)) % 65536
    return np.minimum(d, 65536 - d)


def splitmix(seed):
    z = (seed + np.uint64(0x9E3779B97F4A7C15))
    z = (z ^ (z >> np.uint64(30))) * np.uint64(0xBF58476D1CE4E5B9)
    z = (z ^ (z >> np.uint64(27))) * np.uint64(0x94D049BB133111EB)
    return z ^ (z >> np.uint64(31))


def gen_outputs(family, seeds, n):
    """Outputs of a family for an array of seeds: (array [seeds, n] of raw outputs, bits of the raw output)."""
    seeds = seeds.astype(np.uint64)
    out = np.zeros((len(seeds), n), dtype=np.uint64)
    with np.errstate(over="ignore"):
        if family in ("xorshift32", "xorshift32b"):
            x = np.where(seeds == 0, np.uint64(2463534242), seeds) & np.uint64(0xFFFFFFFF)
            for i in range(n):
                if family == "xorshift32":
                    x ^= (x << np.uint64(13)) & np.uint64(0xFFFFFFFF)
                    x ^= x >> np.uint64(17)
                    x ^= (x << np.uint64(5)) & np.uint64(0xFFFFFFFF)
                else:
                    x ^= (x << np.uint64(15)) & np.uint64(0xFFFFFFFF)
                    x ^= x >> np.uint64(4)
                    x ^= (x << np.uint64(23)) & np.uint64(0xFFFFFFFF)
                out[:, i] = x
            return out, 32
        if family in ("xorshift64", "xorshift64star"):
            x = np.where(seeds == 0, np.uint64(88172645463325252), seeds)
            for i in range(n):
                x ^= x << np.uint64(13)
                x ^= x >> np.uint64(7)
                x ^= x << np.uint64(17)
                out[:, i] = x * np.uint64(0x2545F4914F6CDD1D) if family == "xorshift64star" else x
            return out, 64
        if family in ("xorshift128plus", "xoroshiro128plus"):
            s0, s1 = splitmix(seeds), splitmix(splitmix(seeds))
            for i in range(n):
                if family == "xorshift128plus":
                    a, b = s0, s1
                    s0 = b
                    a = a ^ (a << np.uint64(23))
                    s1 = a ^ b ^ (a >> np.uint64(18)) ^ (b >> np.uint64(5))
                    out[:, i] = s1 + b
                else:
                    r = s0 + s1
                    t = s1 ^ s0
                    s0 = ((s0 << np.uint64(24)) | (s0 >> np.uint64(40))) ^ t ^ (t << np.uint64(16))
                    s1 = (t << np.uint64(37)) | (t >> np.uint64(27))
                    out[:, i] = r
            return out, 64
        if family == "pcg32":
            inc = np.uint64(1442695040888963407 | 1)
            mul = np.uint64(6364136223846793005)
            state = np.zeros(len(seeds), dtype=np.uint64)
            state = state * mul + inc
            state = state + seeds
            state = state * mul + inc
            for i in range(n):
                old = state
                state = old * mul + inc
                xs = (((old >> np.uint64(18)) ^ old) >> np.uint64(27)) & np.uint64(0xFFFFFFFF)
                rot = old >> np.uint64(59)
                out[:, i] = ((xs >> rot) | (xs << ((np.uint64(32) - rot) & np.uint64(31)))) & np.uint64(0xFFFFFFFF)
            return out, 32
        lcg = {"minstd16807": (16807, 0, 2147483647, 31), "minstd48271": (48271, 0, 2147483647, 31),
               "numrec": (1664525, 1013904223, 1 << 32, 32), "msvc": (214013, 2531011, 1 << 32, 15)}
        if family in lcg:
            mul, inc, mod, bits = lcg[family]
            x = seeds % np.uint64(mod)
            if mod == 2147483647:
                x = np.where(x == 0, np.uint64(1), x)
            for i in range(n):
                x = (x * np.uint64(mul) + np.uint64(inc)) % np.uint64(mod)
                out[:, i] = (x >> np.uint64(16)) & np.uint64(0x7FFF) if family == "msvc" else x
            return out, bits
    raise ValueError(family)


FAMILIES = ["xorshift32", "xorshift32b", "xorshift64", "xorshift64star", "xorshift128plus", "xoroshiro128plus", "pcg32", "minstd16807", "minstd48271", "numrec", "msvc"]


def readings(raw, bits):
    """The Q0.16 readings of a raw output: high 16 bits, low 16 bits, and the float [0, 1) scaled (equal to the high bits for a full width output)."""
    if bits == 15:
        return {"float15": raw << np.uint64(1), "low15": raw & np.uint64(0x7FFF), "high15": raw << np.uint64(1)}
    top = {32: 16, 64: 48, 31: 15}[bits]
    r = {"high16": (raw >> np.uint64(top)) & np.uint64(0xFFFF), "low16": raw & np.uint64(0xFFFF)}
    if bits == 64:
        r["high16-of-low32"] = (raw >> np.uint64(16)) & np.uint64(0xFFFF)
    if bits == 31:
        r["float"] = raw >> np.uint64(15)
    return r


def xorshift32_states(values, tol, min_run):
    """Every state of xorshift32 (both shift triples) whose high or low 16 bits are within tol of the first value (the output is the state, so 2^16 (2 tol + 1) candidates),
    stepped and compared with the next values."""
    hits = []
    for triple, (a, b, c) in (("13,17,5", (13, 17, 5)), ("15,4,23", (15, 4, 23))):
        for part, name in (("high", "high16"), ("low", "low16")):
            win = np.array([(values[0] + o) & 0xFFFF for o in range(-tol, tol + 1)], dtype=np.uint64)
            rest = np.arange(65536, dtype=np.uint64)
            states = ((win[:, None] << np.uint64(16)) | rest[None, :]).ravel() if part == "high" else ((rest[:, None] << np.uint64(16)) | win[None, :]).ravel()
            for i in range(1, min_run):
                states ^= (states << np.uint64(a)) & np.uint64(0xFFFFFFFF)
                states ^= states >> np.uint64(b)
                states ^= (states << np.uint64(c)) & np.uint64(0xFFFFFFFF)
                out = (states >> np.uint64(16)) & np.uint64(0xFFFF) if part == "high" else states & np.uint64(0xFFFF)
                states = states[circ(out, values[i]) <= tol]
                if len(states) == 0:
                    break
            for st in states[:3]:
                hits.append((f"xorshift32({triple}) state", name, int(st), 0))
    return hits


def scan(values, tol, min_run, seeds, outputs):
    hits = xorshift32_states(values, tol, min_run)
    run = values[:min_run]
    for family in FAMILIES:
        for lo in range(0, seeds, 4096):
            sd = np.arange(lo, min(seeds, lo + 4096))
            raw, bits = gen_outputs(family, sd, outputs)
            for name, r in readings(raw, bits).items():
                span = r.shape[1] - min_run + 1
                ok = np.ones((r.shape[0], span), dtype=bool)
                for i, v in enumerate(run):
                    ok &= circ(r[:, i:i + span], v) <= tol
                for si, off in zip(*np.nonzero(ok)):
                    hits.append((family, name, int(sd[si]), int(off)))
        print(f"scanned {family}", file=sys.stderr)
    return hits


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("values", nargs="*", type=int)
    ap.add_argument("--tol", type=int, default=2)
    ap.add_argument("--min-run", type=int, default=6)
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--scan", action="store_true")
    ap.add_argument("--stream-file", type=Path)
    ap.add_argument("--seeds", type=int, default=65536)
    ap.add_argument("--outputs", type=int, default=600)
    a = ap.parse_args()
    if a.stream_file:
        a.values = [int(line.split()[1]) for line in a.stream_file.read_text().splitlines() if line.strip()]
    if a.scan:
        if a.selftest:
            a.values = [int(v) for v in (gen_outputs("xorshift64", np.array([12345]), 40)[0][0, 7:20] >> np.uint64(48))]
            x32 = gen_outputs("xorshift32", np.array([12345]), 40)[0][0, 7:20]
            if not xorshift32_states([int(v) >> 16 for v in x32], a.tol, a.min_run):
                print("selftest: xorshift32 state enumeration found nothing", file=sys.stderr)
                return 1
        hits = scan(a.values, a.tol, a.min_run, a.seeds, a.outputs)
        for family, name, seed, off in hits:
            print(f"{family} read as {name}: seed {seed} offset {off}")
        print(f"{len(hits)} match(es) in {len(FAMILIES)} families")
        return 0 if hits else 1
    if a.selftest:
        s, a.values = 12345, []
        for _ in range(12):
            s = (s * 1664525 + 1013904223) & 0xFFFFFFFF
            a.values.append(s >> 16)
    hits = search(a.values, a.tol, a.min_run)
    for name, bits, shift, s in hits:
        print(f"{name} mod 2^{bits} window bits {shift}..{shift + 15}: first state {s}")
    return 0 if hits else 1


if __name__ == "__main__":
    sys.exit(main())
