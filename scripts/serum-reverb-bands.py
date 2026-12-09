#!/usr/bin/env python3
# SynthyBoy - per band decay, early reflections and mix law of a reverb capture pair (source and ours, same note script).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-reverb-bands.py decay REF.wav OURS.wav [--t0 S] [--win 0.05] [--drop 35] [--to S]
       scripts/serum-reverb-bands.py taps REF.wav OURS.wav [--t0 S] [--to-ms 100] [--n 14] [--dry-ref DRY_SRC.wav --dry-ours DRY_OURS.wav]
       scripts/serum-reverb-bands.py mix NAME... --dir DIR [--ours-sub rep-high] [--t0 S] [--tail-from 0.1] [--tail-to 5]
       scripts/serum-reverb-bands.py series REF.wav OURS.wav [--t0 S] [--step 0.25] [--to S]
       scripts/serum-reverb-bands.py partials REF.wav OURS.wav --f0 HZ --t0 S --len S [--n 40]
       scripts/serum-reverb-bands.py repeat REF.wav OURS.wav --starts S1,S2,... [--len 0.3]
       scripts/serum-reverb-bands.py firsttaps REF.wav OURS.wav --starts S1,S2,... [--from-ms 20] [--to-ms 200] [--n 4]
       scripts/serum-reverb-bands.py window REF.wav OURS.wav --t0 S --len S [--bins 6]

decay: per octave band (50 Hz .. 20 kHz) of the mean of both channels: the energy in --win windows from --t0 on is fitted by a line from its
  peak down to --drop dB below it (or to --to seconds); printed per band: T60 (s) and the fitted level at --t0 (dB) of the source and of ours and
  ours - source of both (positive = ours decays slower / starts higher), then the whole tail energy difference.
taps: --t0-ours reads our file from another start (compare two clicks of one file: give it as both files).
taps: with --dry-ref / --dry-ours (captures of the same note script at Wet 0) the times are counted from the centroid of the dry click of each file, which removes the voice onset difference.
taps: the strongest samples of each channel in the first --to-ms after the first sample above 1e-4 (minimum spacing 0.3 ms), time (ms after
  --t0, or after the first sample above 1e-4 without it) and level (dB re the strongest), source and ours side by side, plus the energy per 10 ms bin.
mix: for DIR/ref/NAME.wav and DIR/rep-high/NAME.wav (several NAME, for example w10 w25 w50 w75 w100): peak of the first 3 ms after --t0 (the dry click
  and the direct tap) and the tail energy between --tail-from and --tail-to seconds after --t0, in dB, source, ours and ours - source.
series: per octave band the energy of ours minus the source in --step windows from --t0 (the first step of the source in dB in front).
partials: the energy within a quarter of f0 around each harmonic k f0 of the window t0 .. t0 + len, source and ours - source, and their mean and rms.
repeat: the left channel window of --len seconds after each start against the one after the first start: normalised correlation and level (identical clicks of a time invariant unit repeat exactly).
firsttaps: per click start the strongest samples of the left channel in a time window after it (the delay structure of the response of each click).
window: energy (dB) of the mean of both channels in --bins equal bins of the window t0 .. t0 + len, source, ours, difference, and the spectrum
  difference rms (dB, 1/3 octave bands 100 Hz .. 16 kHz) of the whole window.
Exit 0 / 1."""
import argparse
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

EDGES = [(50, 100), (100, 200), (200, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 12800), (12800, 20000)]


def read(path):
    rate, d = wavfile.read(str(path))
    d = d.astype(np.float64)
    if d.dtype.kind == "i" or np.abs(d).max() > 4:
        d = d / 32768.0
    if d.ndim == 1:
        d = np.stack([d, d], 1)
    return rate, d


def db(x):
    return 10.0 * np.log10(np.maximum(x, 1e-30))


def band_series(m, rate, t0, win, to):
    n = int(win * rate)
    i0 = int(t0 * rate)
    i1 = len(m) if to <= 0 else min(len(m), int(to * rate))
    frames = [m[i : i + n] * np.hanning(n) for i in range(i0, i1 - n, n)]
    spec = np.array([np.abs(np.fft.rfft(f)) ** 2 for f in frames])
    f = np.fft.rfftfreq(n, 1.0 / rate)
    return [db(spec[:, (f >= lo) & (f < hi)].sum(axis=1)) for lo, hi in EDGES], spec


def fit(e, win, drop):
    top = int(np.argmax(e))
    end = top
    while end + 1 < len(e) and e[end + 1] > e[top] - drop:
        end += 1
    if end - top < 2:
        return 0.0, float(e[top])
    slope, icpt = np.polyfit(np.arange(top, end + 1) * win, e[top : end + 1], 1)
    return (-60.0 / slope if slope < -0.5 else 99.0), float(icpt)


def cmd_decay(a):
    (r, x), (r2, y) = read(a.ref), read(a.ours)
    mx, my = 0.5 * (x[:, 0] + x[:, 1]), 0.5 * (y[:, 0] + y[:, 1])
    ex, _ = band_series(mx, r, a.t0, a.win, a.to)
    ey, _ = band_series(my, r2, a.t0, a.win, a.to)
    print("band Hz        T60 src  T60 ours  ratio | level0 src  ours   diff dB")
    for i, (lo, hi) in enumerate(EDGES):
        tx, lx = fit(ex[i], a.win, a.drop)
        ty, ly = fit(ey[i], a.win, a.drop)
        print(f"{lo:5d}-{hi:5d}   {tx:8.2f} {ty:8.2f} {ty / tx if tx else 0:7.3f} | {lx:9.2f} {ly:7.2f} {ly - lx:+8.2f}")
    i0 = int(a.t0 * r)
    print(f"tail energy t0..end: src {db((mx[i0:] ** 2).sum()):.2f} dB ours {db((my[int(a.t0 * r2):] ** 2).sum()):.2f} dB")
    return 0


def first_sample(c, thr=1e-4):
    idx = np.nonzero(np.abs(c) > thr)[0]
    return int(idx[0]) if len(idx) else 0


def taps_of(c, rate, i0, to_ms, n):
    L = int(to_ms * 1e-3 * rate)
    seg = np.abs(c[i0 : i0 + L])
    out = []
    sp = max(1, int(0.3e-3 * rate))
    for _ in range(n):
        k = int(np.argmax(seg))
        if seg[k] <= 0:
            break
        out.append((k * 1000.0 / rate, float(seg[k])))
        seg[max(0, k - sp) : k + sp + 1] = 0
    out.sort()
    top = max(v for _, v in out) if out else 1.0
    return [(t, 20 * np.log10(v / top)) for t, v in out], 20 * np.log10(top + 1e-30)


def centroid(d, rate, t0):
    i = int(t0 * rate)
    e = (d[i : i + int(0.012 * rate)] ** 2).sum(axis=1)
    return float((e * np.arange(len(e))).sum() / e.sum())


def cmd_taps(a):
    (r, x), (r2, y) = read(a.ref), read(a.ours)
    sx = sy = 0
    if a.dry_ref:
        sx, sy = (int(round(centroid(read(p)[1], read(p)[0], a.t0))) for p in (a.dry_ref, a.dry_ours))
        print(f"dry click centroid: src {sx} samples ours {sy} samples after t0: tap times are relative to it")
    for ch, name in ((0, "L"), (1, "R")):
        ix = sx + int(a.t0 * r) if a.t0 else first_sample(x[:, ch])
        iy = sy + int((a.t0 if a.t0_ours is None else a.t0_ours) * r2) if a.t0 else first_sample(y[:, ch])
        tx, px = taps_of(x[:, ch], r, ix, a.to_ms, a.n)
        ty, py = taps_of(y[:, ch], r2, iy, a.to_ms, a.n)
        print(f"{name} strongest tap: src {px:.2f} dBFS ours {py:.2f} dBFS (diff {py - px:+.2f})")
        for k in range(max(len(tx), len(ty))):
            s = f"{tx[k][0]:7.2f} ms {tx[k][1]:6.1f} dB" if k < len(tx) else " " * 20
            o = f"{ty[k][0]:7.2f} ms {ty[k][1]:6.1f} dB" if k < len(ty) else ""
            print(f"  src {s}   ours {o}")
        bins = []
        for c, rate, i in ((x[:, ch], r, ix), (y[:, ch], r2, iy)):
            nb = int(0.01 * rate)
            bins.append([db((c[i + b * nb : i + (b + 1) * nb] ** 2).sum()) for b in range(int(a.to_ms / 10))])
        print("  energy per 10 ms bin src : " + " ".join(f"{v:6.1f}" for v in bins[0]))
        print("  energy per 10 ms bin ours: " + " ".join(f"{v:6.1f}" for v in bins[1]))
    return 0


def cmd_mix(a):
    print("name      dry+direct peak dB: src   ours   diff | tail energy dB: src   ours   diff")
    for name in a.names:
        (r, x), (r2, y) = read(Path(a.dir) / "ref" / f"{name}.wav"), read(Path(a.dir) / a.ours_sub / f"{name}.wav")
        vals = []
        for rate, d in ((r, x), (r2, y)):
            i = int(a.t0 * rate)
            pk = db(np.abs(d[i : i + int(0.003 * rate)]).max() ** 2)
            tl = db((d[i + int(a.tail_from * rate) : i + int(a.tail_to * rate)] ** 2).sum())
            vals.append((pk, tl))
        print(f"{name:10s}{vals[0][0]:21.2f} {vals[1][0]:6.2f} {vals[1][0] - vals[0][0]:+6.2f} | {vals[0][1]:21.2f} {vals[1][1]:6.2f} {vals[1][1] - vals[0][1]:+6.2f}")
    return 0


def cmd_window(a):
    (r, x), (r2, y) = read(a.ref), read(a.ours)
    mx, my = 0.5 * (x[:, 0] + x[:, 1]), 0.5 * (y[:, 0] + y[:, 1])
    n = int(a.len * r)
    i = int(a.t0 * r)
    nb = n // a.bins
    print("bin   src dB   ours dB   diff")
    for b in range(a.bins):
        sx = db((mx[i + b * nb : i + (b + 1) * nb] ** 2).sum())
        sy = db((my[i + b * nb : i + (b + 1) * nb] ** 2).sum())
        print(f"{b:3d} {sx:8.2f} {sy:8.2f} {sy - sx:+7.2f}")
    w = np.hanning(n)
    fx, fy = np.abs(np.fft.rfft(mx[i : i + n] * w)) ** 2, np.abs(np.fft.rfft(my[i : i + n] * w)) ** 2
    f = np.fft.rfftfreq(n, 1.0 / r)
    centres = 100.0 * 2 ** (np.arange(0, 22) / 3.0)
    d = []
    for c in centres:
        if c > 16000:
            break
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        d.append(db(fy[sel].sum()) - db(fx[sel].sum()))
    d = np.array(d)
    print(f"spectrum diff rms {np.sqrt((d ** 2).mean()):.2f} dB, mean {d.mean():+.2f} dB")
    return 0


def cmd_series(a):
    (r, x), (r2, y) = read(a.ref), read(a.ours)
    mx, my = 0.5 * (x[:, 0] + x[:, 1]), 0.5 * (y[:, 0] + y[:, 1])
    ex, _ = band_series(mx, r, a.t0, a.step, a.to)
    ey, _ = band_series(my, r2, a.t0, a.step, a.to)
    n = min(len(ex[0]), len(ey[0]))
    print("band Hz       ours - source (dB) per " + str(a.step) + " s step from t0; source level of the first step in front")
    for i, (lo, hi) in enumerate(EDGES):
        print(f"{lo:5d}-{hi:5d} {ex[i][0]:6.1f} | " + " ".join(f"{ey[i][k] - ex[i][k]:+5.1f}" for k in range(n)))
    return 0


def cmd_mixfit(a):
    d = Path(a.dir)
    print("name      dry gain src   ours | wet gain src   ours  (first --ms of the click: y = a dry + b wet100; dry = NAME0, wet100 = NAME100)")
    for sub in ("ref", a.ours_sub):
        pass
    def load(sub, n):
        r, x = read(d / sub / f"{n}.wav")
        i = int(a.t0 * r)
        return x[i : i + int(a.ms * 1e-3 * r)].ravel()
    for name in a.names:
        row = []
        for sub in ("ref", a.ours_sub):
            y0 = load(sub if sub == "ref" else "ref", a.dry)
            y1 = load(sub, a.wet100)
            y = load(sub, name)
            m = np.stack([y0, y1], 1)
            row.append(np.linalg.lstsq(m, y, rcond=None)[0])
        print(f"{name:10s}{row[0][0]:11.4f} {row[1][0]:9.4f} | {row[0][1]:9.4f} {row[1][1]:8.4f}   ours/src dB dry {20 * np.log10(abs(row[1][0] / row[0][0]) + 1e-30):+.2f} wet {20 * np.log10(abs(row[1][1] / row[0][1]) + 1e-30):+.2f}")
    return 0


def cmd_partials(a):
    (r, x), (r2, y) = read(a.ref), read(a.ours)
    n = int(a.len * r)
    i = int(a.t0 * r)
    w = np.hanning(n)
    f = np.fft.rfftfreq(n, 1.0 / r)
    sx = np.abs(np.fft.rfft(0.5 * (x[i : i + n, 0] + x[i : i + n, 1]) * w)) ** 2
    sy = np.abs(np.fft.rfft(0.5 * (y[i : i + n, 0] + y[i : i + n, 1]) * w)) ** 2
    out = []
    for k in range(1, a.n + 1):
        sel = (f >= k * a.f0 - a.f0 / 4) & (f < k * a.f0 + a.f0 / 4)
        if f[sel].size and k * a.f0 < 20000:
            out.append((k, db(sx[sel].sum()), db(sy[sel].sum())))
    d = np.array([o[2] - o[1] for o in out])
    print("harmonic: source dB, ours - source dB (energy within a quarter of the f0 either side of the partial)")
    print(" ".join(f"{k}:{s:.0f}/{o - s:+.1f}" for k, s, o in out))
    band = (f >= 100) & (f < 12000)
    inside = np.zeros(len(f), bool)
    for k in range(1, a.n + 1):
        inside |= (f >= k * a.f0 - a.f0 / 4) & (f < k * a.f0 + a.f0 / 4)
    inside &= band
    fr = [db(s[inside].sum()) - db(s[band].sum()) for s in (sx, sy)]
    print(f"energy inside the partial bands over 100 Hz .. 12 kHz total: source {fr[0]:.2f} dB, ours {fr[1]:.2f} dB (the bands cover {inside.sum() / band.sum() * 100:.0f} percent of the spectrum)")
    print(f"mean {d.mean():+.2f} dB, rms {np.sqrt((d ** 2).mean()):.2f} dB, energy-weighted {db(sum(10 ** (o / 10) for _, _, o in out)) - db(sum(10 ** (s / 10) for _, s, _ in out)):+.2f} dB")
    return 0


def cmd_repeat(a):
    starts = [float(v) for v in a.starts.split(",")]
    for path in (a.ref, a.ours):
        r, x = read(path)
        n = int(a.len * r)
        base = x[int(starts[0] * r) : int(starts[0] * r) + n, 0]
        out = []
        for s in starts[1:]:
            seg = x[int(s * r) : int(s * r) + n, 0]
            out.append(f"{s:.2f}s corr {float(np.dot(base, seg) / np.sqrt(np.dot(base, base) * np.dot(seg, seg) + 1e-30)):+.4f} level {db(np.dot(seg, seg)) - db(np.dot(base, base)):+.2f} dB")
        print(f"{Path(path).name}: response windows against the one at {starts[0]}s: " + "; ".join(out))
    return 0


def cmd_firsttaps(a):
    for path in (a.ref, a.ours):
        r, x = read(path)
        print(Path(path).name + ": start s -> the --n strongest samples (ms after the start, left channel) between --from-ms and --to-ms, in time order")
        for s in (float(v) for v in a.starts.split(",")):
            seg = np.abs(x[int(s * r) + int(a.from_ms * 1e-3 * r) : int(s * r) + int(a.to_ms * 1e-3 * r), 0])
            idx = []
            for _ in range(a.n):
                k = int(np.argmax(seg))
                idx.append(k)
                seg[max(0, k - 20) : k + 21] = 0
            print(f"  {s:6.2f}: " + " ".join(f"{a.from_ms + k * 1000.0 / r:7.2f}" for k in sorted(idx)))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("decay")
    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--t0", type=float, default=0.1); p.add_argument("--win", type=float, default=0.05)
    p.add_argument("--drop", type=float, default=35.0); p.add_argument("--to", type=float, default=0.0)
    p.set_defaults(func=cmd_decay)
    p = sub.add_parser("series")
    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--t0", type=float, default=0.1); p.add_argument("--step", type=float, default=0.25); p.add_argument("--to", type=float, default=0.0)
    p.set_defaults(func=cmd_series)
    p = sub.add_parser("taps")
    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--t0", type=float, default=0.0); p.add_argument("--to-ms", type=float, default=100.0)
    p.add_argument("--n", type=int, default=14)
    p.add_argument("--t0-ours", type=float, default=None)
    p.add_argument("--dry-ref", type=Path, default=None); p.add_argument("--dry-ours", type=Path, default=None)
    p.set_defaults(func=cmd_taps)
    p = sub.add_parser("mix")
    p.add_argument("names", nargs="+"); p.add_argument("--dir", required=True); p.add_argument("--ours-sub", default="rep-high")
    p.add_argument("--t0", type=float, default=0.1)
    p.add_argument("--tail-from", type=float, default=0.1); p.add_argument("--tail-to", type=float, default=5.0)
    p.set_defaults(func=cmd_mix)
    p = sub.add_parser("mixfit")
    p.add_argument("names", nargs="+"); p.add_argument("--dir", required=True); p.add_argument("--ours-sub", default="rep-high")
    p.add_argument("--dry", required=True, help="NAME of the Wet 0 capture (in ref and in the input of the replay)"); p.add_argument("--wet100", required=True)
    p.add_argument("--t0", type=float, default=0.1); p.add_argument("--ms", type=float, default=6.0)
    p.set_defaults(func=cmd_mixfit)
    p = sub.add_parser("partials")
    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--f0", type=float, required=True); p.add_argument("--t0", type=float, required=True); p.add_argument("--len", type=float, required=True); p.add_argument("--n", type=int, default=40)
    p.set_defaults(func=cmd_partials)
    p = sub.add_parser("repeat")
    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--starts", required=True); p.add_argument("--len", type=float, default=0.3)
    p.set_defaults(func=cmd_repeat)
    p = sub.add_parser("firsttaps")
    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--starts", required=True); p.add_argument("--from-ms", type=float, default=20.0); p.add_argument("--to-ms", type=float, default=200.0); p.add_argument("--n", type=int, default=4)
    p.set_defaults(func=cmd_firsttaps)
    p = sub.add_parser("window")

    p.add_argument("ref", type=Path); p.add_argument("ours", type=Path)
    p.add_argument("--t0", type=float, required=True); p.add_argument("--len", type=float, required=True)
    p.add_argument("--bins", type=int, default=6)
    p.set_defaults(func=cmd_window)
    a = ap.parse_args()
    try:
        return a.func(a)
    except (OSError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
