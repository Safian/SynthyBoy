#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Look for the generator behind the measured start draws (Q0.16 turns) of the imported RandomPhase.

Usage:
  scripts/serum-draw-generator.py extract HEADER [--extra FILE ...] -o DATA.json
  scripts/serum-draw-generator.py test DATA.json [--tol N] [--min-run N]

extract: reads every `inline constexpr ... kName ... = { ... }` table of HEADER (core/engine/osc/classic_unison_opening.h) and writes one sequence per braced
  row of numbers (name `kName#row`, values in source order, zeros of unmeasured cells dropped); --extra adds lines `name: v v v ...` (one sequence each).
test: (a) shared windows: pairs and triples of draws (stride 1 .. 4) that two different places of the data have in common within --tol turns, against the number
  that chance gives; (b) 32-bit LCGs with the usual multipliers (high or low 16 bits, and the value or its complement), every candidate state of the 16 unknown bits is
  tried for runs of four consecutive draws; (c) a 16-bit state recurrence x' = a x + c (mod 2^16) solved for all a over runs of four draws; (d) xorshift32 variants
  over the same runs; (h) 64-bit generators (PCG-XSH-RR, splitmix64, xoshiro256**, xoroshiro128+, MT19937) with the seeds 0 .. --seeds64 - 1, top or low 16 bits. Measured draws carry an error of a few tens of turns, so every comparison is within --tol. Prints one line per test and exits 0.
"""
import argparse
import json
import re
import sys

import numpy as np

LCGS = {
    "numrec 1664525/1013904223": (1664525, 1013904223),
    "borland 22695477/1": (22695477, 1),
    "msvc 214013/2531011": (214013, 2531011),
    "glibc 1103515245/12345": (1103515245, 12345),
    "69069/1": (69069, 1),
    "0x343FD/0x269EC3": (0x343FD, 0x269EC3),
    "ansi 1103515245/12345 mod 2^31": (1103515245, 12345),
    "knuth mmix-lo 6364136223846793005 (low 32)": (6364136223846793005 & 0xFFFFFFFF, 1442695040888963407 & 0xFFFFFFFF),
}


def extract(header, extras):
    text = open(header).read()
    seqs = {}
    for m in re.finditer(r"inline constexpr[^=;]*?\b(k\w+)\b[^=;]*=\s*\{", text):
        name, pos, depth, i = m.group(1), m.end(), 1, m.end()
        while depth and i < len(text):
            depth += (text[i] == "{") - (text[i] == "}")
            i += 1
        body = re.sub(r"//[^\n]*", "", text[pos:i - 1])
        rows = re.findall(r"\{([^{}]*)\}", body) or [body]
        for r, row in enumerate(rows):
            vals = [int(v) for v in re.findall(r"\b\d+\b", row) if int(v) != 0]
            if len(vals) >= 2:
                seqs[f"{name}#{r}"] = vals
    for path in extras:
        for line in open(path):
            if ":" in line and not line.startswith("#"):
                name, rest = line.split(":", 1)
                vals = [int(v) for v in rest.split()]
                if vals:
                    seqs[name.strip()] = vals
    return seqs


def circ(a, b):
    d = abs(int(a) - int(b)) % 65536
    return min(d, 65536 - d)


def shared_windows(seqs, tol, min_run):
    names = list(seqs)
    total = sum(len(v) for v in seqs.values())
    for stride in (1, 2, 3, 4):
        found = []
        items = []
        for n in names:
            v = seqs[n]
            for i in range(len(v) - stride):
                items.append((n, i, v[i], v[i + stride]))
        arr = np.array([[x[2], x[3]] for x in items])
        order = np.argsort(arr[:, 0])
        a0 = arr[order, 0]
        for k in range(len(a0)):
            j = k + 1
            while j < len(a0) and a0[j] - a0[k] <= tol:
                p, q = items[order[k]], items[order[j]]
                if p[0] != q[0] and circ(p[3], q[3]) <= tol:
                    found.append((p[0], p[1], q[0], q[1]))
                j += 1
        pairs = len(items) * (len(items) - 1) / 2
        chance = pairs * ((2 * tol + 1) / 65536) ** 2
        print(f"(a) shared pairs stride {stride}: {len(found)} found, chance {chance:.1f}, items {len(items)}")
        for f in found[:6 if len(found) > chance * 3 else 0]:
            print("    ", f)
    # runs: windows of min_run consecutive values common to two tables at any offset
    runs = 0
    for ai, a in enumerate(names):
        for b in names[ai + 1:]:
            va, vb = seqs[a], seqs[b]
            for i in range(len(va) - min_run + 1):
                for j in range(len(vb) - min_run + 1):
                    if all(circ(va[i + k], vb[j + k]) <= tol for k in range(min_run)):
                        runs += 1
                        print(f"(a) common run of {min_run}: {a}[{i}] == {b}[{j}]")
    print(f"(a) common runs of {min_run} at any offset: {runs}")


def lcg_runs(seqs, tol):
    runs = []
    for n, v in seqs.items():
        for i in range(len(v) - 3):
            runs.append((n, i, v[i:i + 4]))
    for name, (a, c) in LCGS.items():
        mod = 1 << 31 if "2^31" in name else 1 << 32
        for sel in ("high16", "low16"):
            for comp in (False, True):
                hits = 0
                low = np.arange(65536, dtype=np.uint64)
                for n, i, r in runs[:400]:
                    vals = [(65536 - x) % 65536 if comp else x for x in r]
                    if sel == "high16":
                        s = (np.uint64(vals[0]) << np.uint64(16)) | low
                        sh = 16 if mod == 1 << 32 else 15
                        s = (np.uint64(vals[0]) << np.uint64(sh)) | (low & np.uint64((1 << sh) - 1))
                    else:
                        s = (low << np.uint64(16)) | np.uint64(vals[0])
                    ok = np.ones(len(s), bool)
                    for k in range(1, 4):
                        s = (s * np.uint64(a) + np.uint64(c)) % np.uint64(mod)
                        out = (s >> np.uint64(16 if mod == 1 << 32 else 15)) & np.uint64(0xFFFF) if sel == "high16" else s & np.uint64(0xFFFF)
                        d = np.abs(out.astype(np.int64) - vals[k]) % 65536
                        ok &= np.minimum(d, 65536 - d) <= tol
                    if ok.any():
                        hits += 1
                print(f"(b) {name} {sel}{' complement' if comp else ''}: {hits} of {min(len(runs), 400)} runs have a solution")


def recurrence16(seqs, tol):
    runs = []
    for n, v in seqs.items():
        for i in range(len(v) - 3):
            runs.append(v[i:i + 4])
    a = np.arange(65536, dtype=np.int64)
    best = 0
    for r in runs[:600]:
        x1, x2, x3, x4 = r
        c = (x2 - a * x1) % 65536
        e3 = (a * x2 + c - x3) % 65536
        e4 = (a * ((a * x2 + c) % 65536) + c - x4) % 65536
        ok = (np.minimum(e3, 65536 - e3) <= tol) & (np.minimum(e4, 65536 - e4) <= tol)
        best += int(ok.sum() > 0)
    expect = 600 * 65536 * ((2 * tol + 1) / 65536) ** 2
    print(f"(c) x' = a x + c mod 2^16 within {tol}: {best} of {min(len(runs), 600)} runs have a solution, chance about {expect:.1f} solutions per run set")


def xorshift(seqs, tol):
    def xs(s, v):
        a, b, c = v
        s ^= (s << a) & 0xFFFFFFFF
        s ^= s >> b
        s ^= (s << c) & 0xFFFFFFFF
        return s
    variants = {"13/17/5": (13, 17, 5), "7/1/9": (7, 1, 9), "5/9/7": (5, 9, 7), "17/13/5": (17, 13, 5)}
    runs = [(n, v[i:i + 4]) for n, v in seqs.items() for i in range(len(v) - 3)][:200]
    for name, var in variants.items():
        for sel in ("high16", "low16"):
            hits = 0
            for n, r in runs:
                for low in range(0, 65536, 1):
                    s = ((r[0] << 16) | low) if sel == "high16" else ((low << 16) | r[0])
                    ok = True
                    for k in (1, 2, 3):
                        s = xs(s, var)
                        out = s >> 16 if sel == "high16" else s & 0xFFFF
                        if circ(out, r[k]) > tol:
                            ok = False
                            break
                    if ok:
                        hits += 1
                        break
            print(f"(d) xorshift32 {name} {sel}: {hits} of {len(runs)} runs have a solution")


def align(seqs, tol, min_run, show):
    """Place every sequence on one common axis: sequences that share a run of min_run draws get the offset that lines them up."""
    names = list(seqs)
    edges = {n: [] for n in names}
    for ai, a in enumerate(names):
        va = seqs[a]
        for b in names[ai + 1:]:
            vb = seqs[b]
            offs = set()
            for i in range(len(va) - min_run + 1):
                for j in range(len(vb) - min_run + 1):
                    if all(circ(va[i + k], vb[j + k]) <= tol for k in range(min_run)):
                        offs.add(i - j)
            if offs:
                edges[a].append((b, sorted(offs)))
                edges[b].append((a, [-o for o in sorted(offs)]))
    seen, groups = {}, []
    for n in names:
        if n in seen:
            continue
        comp, stack = {n: 0}, [n]
        while stack:
            x = stack.pop()
            for y, offs in edges[x]:
                if y not in comp:
                    comp[y] = comp[x] + offs[0]
                    stack.append(y)
        for k in comp:
            seen[k] = len(groups)
        groups.append(comp)
    groups.sort(key=lambda g: -len(g))
    print(f"align: {len(groups)} groups of tables (offsets by common runs of {min_run}); largest {len(groups[0])} tables, {sum(1 for g in groups if len(g) == 1)} tables alone")
    for gi, g in enumerate(groups[:show]):
        lo = min(g.values())
        axis = {}
        clash = 0
        for n, o in g.items():
            for i, v in enumerate(seqs[n]):
                p = o - lo + i
                if p in axis and circ(axis[p], v) > tol:
                    clash += 1
                axis.setdefault(p, v)
        span = max(axis) + 1
        print(f"  group {gi}: {len(g)} tables, axis length {span}, filled {len(axis)}, clashes {clash}; tables {', '.join(sorted(g)[:6])}{' ...' if len(g) > 6 else ''}")
        print("   ", " ".join(str(axis.get(p, "_")) for p in range(min(span, 80))))


def lcg48(seqs, tol, nruns):
    """The 48-bit LCG of java.util.Random, drand48 and juce::Random (a = 0x5DEECE66D, c = 11): the top 16 bits are the draw, the low 32 bits of the state are tried in full."""
    a, c, mask = np.uint64(0x5DEECE66D), np.uint64(11), np.uint64((1 << 48) - 1)
    runs = [v[i:i + 6] for v in seqs.values() for i in range(len(v) - 5)]
    step = max(1, len(runs) // nruns)
    hits = 0
    for r in runs[::step][:nruns]:
        found = 0
        for lo0 in range(0, 1 << 32, 1 << 24):
            low = np.arange(lo0, lo0 + (1 << 24), dtype=np.uint64)
            s = (np.uint64(r[0]) << np.uint64(32)) | low
            idx = np.arange(len(s))
            for k in range(1, 6):
                s = (s * a + c) & mask
                d = np.abs((s >> np.uint64(32)).astype(np.int64) - r[k]) % 65536
                keep = np.minimum(d, 65536 - d) <= tol
                s, idx = s[keep], idx[keep]
                if not len(s):
                    break
            found += len(s)
        hits += found > 0
    print(f"(e) 48-bit LCG 0x5DEECE66D/11 (java, drand48, juce) top 16 bits, {nruns} runs of six, tol {tol}: {hits} with a solution (chance about {nruns * (2 * tol + 1) ** 5 * (1 << 32) / 65536 ** 5:.4f} per run set)")


def seeded(seqs, tol, seeds, length, names_like):
    """Streams of small-seed generators: every seed 1 .. seeds, the first `length` outputs (top 16 bits and low 16 bits), searched for the first four draws of the chosen tables."""
    targets = [(n, v[:4]) for n, v in seqs.items() if any(n.startswith(p) for p in names_like) and len(v) >= 4][:12]
    s0 = np.arange(seeds, dtype=np.uint64)
    mask32 = np.uint64(0xFFFFFFFF)

    def xs32(v):
        x = v & mask32
        x ^= (x << np.uint64(13)) & mask32
        x ^= x >> np.uint64(17)
        x ^= (x << np.uint64(5)) & mask32
        return x
    gens = {"xorshift32 13/17/5": xs32}
    for name, (a, c) in LCGS.items():
        if "mmix" in name:
            continue
        mod = np.uint64(1 << 31) if "2^31" in name else np.uint64(1 << 32)
        gens[f"LCG {name}"] = (lambda a, c, mod: lambda v: (v * np.uint64(a) + np.uint64(c)) % mod)(a, c, mod)
    gens["minstd 16807 mod 2^31-1"] = lambda v: (v * np.uint64(16807)) % np.uint64(2147483647)
    gens["minstd 48271 mod 2^31-1"] = lambda v: (v * np.uint64(48271)) % np.uint64(2147483647)
    for gname, step in gens.items():
        best = 0
        for sel in ("high16", "low16"):
            st = s0.copy() + np.uint64(1)
            outs = []
            for _ in range(length):
                st = step(st)
                outs.append(((st >> np.uint64(16)) if sel == "high16" else st) & np.uint64(0xFFFF))
            outs = np.array(outs, dtype=np.int64)
            for n, t in targets:
                for p in range(length - 3):
                    ok = np.ones(seeds, bool)
                    for k in range(4):
                        d = np.abs(outs[p + k] - t[k]) % 65536
                        ok &= np.minimum(d, 65536 - d) <= tol
                    best += int(ok.sum())
        print(f"(f) {gname}, seeds 1 .. {seeds}, first {length} outputs, {len(targets)} four-draw targets: {best} matches (chance about {2 * len(targets) * (length - 3) * seeds * ((2 * tol + 1) / 65536) ** 4:.4f})")

def seeded64(seqs, tol, seeds, length, names_like):
    """Streams of 64-bit generators with the seeds 0 .. seeds - 1: PCG-XSH-RR (64/32, default stream), splitmix64, xoshiro256** and xoroshiro128+ (state from splitmix64 of the
    seed) and MT19937 (init_genrand, numpy RandomState); the 16-bit draw is the top 16 or the low 16 bits of the output. Searched for the first four draws of the chosen
    tables at strides 1 and 2 (lanes may be interleaved), tolerance `tol` turns."""
    targets = [(n, v[:4]) for n, v in seqs.items() if any(n.startswith(p) for p in names_like) and len(v) >= 4][:12]
    s0 = np.arange(seeds, dtype=np.uint64)
    with np.errstate(over="ignore"):
        def rotl(x, k):
            return (x << np.uint64(k)) | (x >> np.uint64(64 - k))

        def splitmix(state):
            state = state + np.uint64(0x9E3779B97F4A7C15)
            z = state
            z = (z ^ (z >> np.uint64(30))) * np.uint64(0xBF58476D1CE4E5B9)
            z = (z ^ (z >> np.uint64(27))) * np.uint64(0x94D049BB133111EB)
            return state, z ^ (z >> np.uint64(31))

        def stream_pcg():
            inc = np.uint64((54 << 1) | 1)
            mult = np.uint64(6364136223846793005)
            st = np.zeros(seeds, dtype=np.uint64)
            st = st * mult + inc
            st = st + s0
            st = st * mult + inc
            for _ in range(length):
                old = st
                st = old * mult + inc
                xs = (((old >> np.uint64(18)) ^ old) >> np.uint64(27)) & np.uint64(0xFFFFFFFF)
                rot = old >> np.uint64(59)
                out = ((xs >> rot) | (xs << ((np.uint64(32) - rot) & np.uint64(31)))) & np.uint64(0xFFFFFFFF)
                yield out, 32

        def stream_splitmix():
            st = s0.copy()
            for _ in range(length):
                st, z = splitmix(st)
                yield z, 64

        def stream_xoshiro():
            st = s0.copy()
            s = []
            for _ in range(4):
                st, z = splitmix(st)
                s.append(z)
            for _ in range(length):
                out = rotl(s[1] * np.uint64(5), 7) * np.uint64(9)
                t = s[1] << np.uint64(17)
                s[2] ^= s[0]
                s[3] ^= s[1]
                s[1] ^= s[2]
                s[0] ^= s[3]
                s[2] ^= t
                s[3] = rotl(s[3], 45)
                yield out, 64

        def stream_xoroshiro():
            st = s0.copy()
            st, a = splitmix(st)
            st, b = splitmix(st)
            for _ in range(length):
                out = a + b
                b ^= a
                a = rotl(a, 24) ^ b ^ (b << np.uint64(16))
                b = rotl(b, 37)
                yield out, 64

        def stream_mt():
            rows = np.stack([np.random.RandomState(int(s)).randint(0, 1 << 32, size=length, dtype=np.int64) for s in range(seeds)]).astype(np.uint64)
            for i in range(length):
                yield rows[:, i], 32
        gens = {"PCG-XSH-RR 64/32": stream_pcg, "splitmix64": stream_splitmix, "xoshiro256** (splitmix seeded)": stream_xoshiro,
                "xoroshiro128+ (splitmix seeded)": stream_xoroshiro, "MT19937 init_genrand": stream_mt}
        for gname, make in gens.items():
            best = {"top16": 0, "low16": 0}
            raw = list(make())
            for sel in ("top16", "low16"):
                outs = np.array([((o >> np.uint64(bits - 16)) if sel == "top16" else o) & np.uint64(0xFFFF) for o, bits in raw], dtype=np.int64)
                for n, t in targets:
                    for stride in (1, 2):
                        for p in range(length - 3 * stride):
                            ok = np.ones(seeds, bool)
                            for k in range(4):
                                d = np.abs(outs[p + k * stride] - t[k]) % 65536
                                ok &= np.minimum(d, 65536 - d) <= tol
                            best[sel] += int(ok.sum())
                            if ok.any():
                                sd = int(np.nonzero(ok)[0][0])
                                full = seqs[n]
                                cont = sum(1 for k in range(4, min(len(full), (length - p) // stride)) if min(abs(int(outs[p + k * stride, sd]) - full[k]) % 65536, 65536 - abs(int(outs[p + k * stride, sd]) - full[k]) % 65536) <= tol)
                                print(f"    hit {gname} {sel} seed {sd} output {p} stride {stride} target {n}: {cont} of the next {len(full) - 4} draws agree too")
            chance = 2 * 2 * len(targets) * (length - 6) * seeds * ((2 * tol + 1) / 65536) ** 4
            print(f"(h) {gname}, seeds 0 .. {seeds - 1}, first {length} outputs, {len(targets)} four-draw targets, strides 1 and 2: top16 {best['top16']}, low16 {best['low16']} matches (chance about {chance:.4f})")



def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    e = sub.add_parser("extract")
    e.add_argument("header")
    e.add_argument("--extra", action="append", default=[])
    e.add_argument("-o", "--out", required=True)
    t = sub.add_parser("test")
    t.add_argument("data")
    t.add_argument("--tol", type=int, default=64)
    t.add_argument("--min-run", type=int, default=3)
    t.add_argument("--only", default="abcd")
    t.add_argument("--show", type=int, default=6)
    t.add_argument("--runs", type=int, default=6)
    t.add_argument("--seeds", type=int, default=1 << 20)
    t.add_argument("--length", type=int, default=400)
    t.add_argument("--seeds64", type=int, default=65536)
    t.add_argument("--tables", default="kDetachedOpening#0,kDetachedOpening#1,kStandardClean,kMonoDraws,keys_t1")
    a = ap.parse_args()
    if a.cmd == "extract":
        seqs = extract(a.header, a.extra)
        json.dump(seqs, open(a.out, "w"), indent=0)
        print(f"{len(seqs)} sequences, {sum(len(v) for v in seqs.values())} draws -> {a.out}")
        return 0
    seqs = json.load(open(a.data))
    print(f"{len(seqs)} sequences, {sum(len(v) for v in seqs.values())} draws, tol {a.tol}")
    if "a" in a.only:
        shared_windows(seqs, a.tol, a.min_run)
    if "e" in a.only:
        lcg48(seqs, a.tol, a.runs)
    if "f" in a.only:
        seeded(seqs, a.tol, a.seeds, a.length, a.tables.split(","))
    if "h" in a.only:
        seeded64(seqs, a.tol, a.seeds64, a.length, a.tables.split(","))
    if "g" in a.only:
        align(seqs, a.tol, a.min_run, a.show)
    if "b" in a.only:
        lcg_runs(seqs, a.tol)
    if "c" in a.only:
        recurrence16(seqs, a.tol)
    if "d" in a.only:
        xorshift(seqs, a.tol)
    return 0


if __name__ == "__main__":
    sys.exit(main())
