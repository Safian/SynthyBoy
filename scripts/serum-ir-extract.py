#!/usr/bin/env python3
# SynthyBoy - extract, compare and apply the effective impulse response of a convolution stage from a dry and a wet capture of the same noise.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-ir-extract.py extract DRY.wav WET.wav OUT.wav [--len-ms N] [--eps E] [--cross]
       scripts/serum-ir-extract.py compare A.wav B.wav [--len-ms N] [--bands]
       scripts/serum-ir-extract.py apply IR.wav INPUT.wav OUT.wav [--cross]
       scripts/serum-ir-extract.py lags A.wav B.wav [--win-ms N] [--from-ms T] [--max-ms T] [--search S]
       scripts/serum-ir-extract.py scan A.wav B.wav [--from-ms T] [--to-ms T] [--span S]
       scripts/serum-ir-extract.py bands FILE...
       scripts/serum-ir-extract.py env A.wav B.wav [--win-ms N] [--max-ms T]
       scripts/serum-ir-extract.py stats DRY.wav WET.wav... [--len-ms N]
       scripts/serum-ir-extract.py taps IR.wav [--thresh A] [--min-sep-ms S] [--max-ms T] [--top N]

extract: Wiener deconvolution of the whole capture (H = Y X* / (|X|^2 + eps mean|X|^2)); OUT.wav holds the impulse of left in -> left out and right in -> right out (2 channels);
         --cross: 4 channels L->L, R->L, L->R, R->R (needs a dry input that is not identical on both channels).
compare: per channel normalised correlation of two impulses, the level ratio (dB) and the 1/3 octave magnitude difference (--bands), the first peaks of both.
lags:    lag of B behind A per window (parabolic peak of the correlation), and the duration of B over A and the offset from the straight line through them (a time scale difference is a drift of the lag);
scan:    best time scale of B against A (B(t s) matches A(t)) by correlation;
stats:   peak and energy (dB) of the impulse extracted from every WET capture, nothing written;
env:     rms level of the left channel of two impulses per window (dB), A/B and B-A;
taps:    list prominent isolated impulse peaks (time in ms, sample index, signed amplitude) per channel;
bands:   1/3 octave levels of files (WAV or FLAC), relative to 500 .. 2000 Hz.
apply:   convolve INPUT.wav with the impulse of IR.wav (2 or 4 channels) and write OUT.wav (the length of the input).
Exit 0 / 1."""
import argparse
import sys

import numpy as np
from scipy.io import wavfile


def read(path):
    rate, raw = wavfile.read(path)
    x = raw.astype(np.float64)
    if raw.dtype == np.int16:
        x /= 32768.0
    elif raw.dtype == np.int32:
        x /= 2147483648.0
    if x.ndim == 1:
        x = x[:, None]
    return rate, x


def write(path, rate, x):
    wavfile.write(path, rate, x.astype(np.float32))


def extract(dry, wet, n, eps, cross):
    m = min(len(dry), len(wet))
    nfft = 1 << int(np.ceil(np.log2(m + n)))
    X = [np.fft.rfft(dry[:m, c], nfft) for c in range(2)]
    Y = [np.fft.rfft(wet[:m, c], nfft) for c in range(2)]
    pw = [np.abs(X[c]) ** 2 for c in range(2)]
    out = []
    if not cross:
        for c in range(2):
            h = Y[c] * np.conj(X[c]) / (pw[c] + eps * np.mean(pw[c]))
            out.append(np.fft.irfft(h, nfft)[:n])
        return np.stack(out, 1)
    # 2 x 2: solve per bin [Y_L Y_R] = [X_L X_R] [[hLL hLR] [hRL hRR]]
    a = pw[0] + eps * np.mean(pw[0])
    d = pw[1] + eps * np.mean(pw[1])
    b = X[0] * np.conj(X[1])
    det = a * d - np.abs(b) ** 2 + 1e-30
    res = []
    for ycol in range(2):
        y = Y[ycol]
        r0 = y * np.conj(X[0])
        r1 = y * np.conj(X[1])
        h0 = (r0 * d - r1 * np.conj(b)) / det
        h1 = (r1 * a - r0 * b) / det
        res.append((h0, h1))
    # order L->L, R->L, L->R, R->R
    for ycol in range(2):
        for xin in range(2):
            out.append(np.fft.irfft(res[ycol][xin], nfft)[:n])
    return np.stack(out, 1)


def third_octave(h, rate, lo=50.0, hi=23000.0):
    nfft = 1 << int(np.ceil(np.log2(len(h))))
    mag = np.abs(np.fft.rfft(h, nfft)) ** 2
    f = np.fft.rfftfreq(nfft, 1.0 / rate)
    out = []
    c = lo
    while c <= hi:
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        out.append((c, 10 * np.log10(np.mean(mag[sel]) + 1e-30)))
        c *= 2 ** (1 / 3)
    return out


def peaks(h, rate, k=5):
    idx = np.argsort(np.abs(h))[::-1]
    chosen = []
    for i in idx:
        if all(abs(int(i) - c) > int(0.0005 * rate) for c in chosen):
            chosen.append(int(i))
            if len(chosen) >= k:
                break
    return " ".join(f"{1000.0 * c / rate:.2f}ms:{h[c]:+.4f}" for c in sorted(chosen))


def cmd_compare(a, b, n, bands):
    ra, ia = read(a)
    rb, ib = read(b)
    if ra != rb:
        raise SystemExit("sample rates differ")
    m = min(len(ia), len(ib), n or 10 ** 9)
    for c in range(min(ia.shape[1], ib.shape[1])):
        x, y = ia[:m, c], ib[:m, c]
        corr = float(np.dot(x, y) / (np.linalg.norm(x) * np.linalg.norm(y) + 1e-30))
        lvl = 20 * np.log10((np.linalg.norm(y) + 1e-30) / (np.linalg.norm(x) + 1e-30))
        print(f"ch{c}: corr {corr:+.4f}  level B-A {lvl:+.2f} dB")
        print(f"   A peaks {peaks(x, ra)}")
        print(f"   B peaks {peaks(y, ra)}")
        if bands:
            ta, tb = third_octave(x, ra), third_octave(y, ra)
            print("   1/3 oct B-A: " + " ".join(f"{int(round(f))}:{(q - p):+.1f}" for (f, p), (_, q) in zip(ta, tb)))
    return 0


def cmd_scan(args):
    from scipy.interpolate import CubicSpline
    ra, ia = read(args.a)
    _, ib = read(args.b)
    i0, i1 = int(args.from_ms * 1e-3 * ra), int(args.to_ms * 1e-3 * ra)
    t = np.arange(i0, i1)
    for c in range(min(ia.shape[1], ib.shape[1])):
        spl = CubicSpline(np.arange(len(ib)), ib[:, c])
        best = None
        for s in np.linspace(1.0 - args.span, 1.0 + args.span, 401):
            tt = t * s
            ok = tt < len(ib) - 1
            y = spl(tt[ok])
            x = ia[i0:i1, c][ok]
            r = float(np.dot(x, y) / (np.linalg.norm(x) * np.linalg.norm(y) + 1e-30))
            if best is None or r > best[1]:
                best = (s, r)
        print(f"ch{c}: best scale of B (B(t*s) matches A(t)) {best[0]:.5f}  corr {best[1]:+.4f}")
    return 0


def cmd_lags(args):
    ra, ia = read(args.a)
    _, ib = read(args.b)
    w = int(args.win_ms * 1e-3 * ra)
    for c in range(min(ia.shape[1], ib.shape[1])):
        row = []
        pts = []
        prev = 0
        first = True
        for i0 in range(int(args.from_ms * 1e-3 * ra), int(args.max_ms * 1e-3 * ra), w):
            x = ia[i0:i0 + w, c]
            span = args.search if first else 6
            scores = {}
            for lag in range(prev - span, prev + span + 1):
                j0 = i0 + lag
                if j0 < 0 or j0 + w > len(ib):
                    continue
                y = ib[j0:j0 + w, c]
                scores[lag] = float(np.dot(x, y) / (np.linalg.norm(x) * np.linalg.norm(y) + 1e-30))
            if not scores:
                continue
            lag = max(scores, key=scores.get)
            frac = float(lag)
            if lag - 1 in scores and lag + 1 in scores:
                a, b, d = scores[lag - 1], scores[lag], scores[lag + 1]
                den = a - 2 * b + d
                if abs(den) > 1e-12:
                    frac = lag + 0.5 * (a - d) / den
            prev = lag
            first = False
            pts.append((i0 + 0.5 * w, frac, scores[lag]))
            row.append(f"{1000.0 * i0 / ra:.0f}ms:{frac:+.2f}({scores[lag]:.2f})")
        print(f"ch{c} lag of B behind A (samples): " + " ".join(row))
        good = [(t, l) for t, l, r in pts if r > 0.8]
        if len(good) >= 3:
            tt = np.array([g[0] for g in good])
            ll = np.array([g[1] for g in good], dtype=float)
            slope, icpt = np.polyfit(tt, ll, 1)
            print(f"ch{c} duration of B over A (lag slope): {1.0 + slope:.6f}  offset at t=0: {icpt:+.2f} samples")
    return 0


def cmd_stats(args):
    rate, dry = read(args.dry)
    if dry.shape[1] == 1:
        dry = np.repeat(dry, 2, 1)
    for w in args.wets:
        _, wet = read(w)
        if wet.shape[1] == 1:
            wet = np.repeat(wet, 2, 1)
        h = extract(dry, wet, int(args.len_ms * 1e-3 * rate), 1e-3, False)
        pk = [20 * np.log10(np.max(np.abs(h[:, c])) + 1e-30) for c in range(2)]
        en = [10 * np.log10(np.sum(h[:, c] ** 2) + 1e-30) for c in range(2)]
        print(f"{w.split(chr(47))[-1]}: extracted impulse peak L {pk[0]:+.2f} R {pk[1]:+.2f} dB, energy L {en[0]:+.2f} R {en[1]:+.2f} dB")
    return 0


def cmd_env(args):
    ra, ia = read(args.a)
    _, ib = read(args.b)
    w = int(args.win_ms * 1e-3 * ra)
    ca = []
    for i0 in range(0, int(args.max_ms * 1e-3 * ra), w):
        a = 10 * np.log10(np.mean(ia[i0:i0 + w, 0] ** 2) + 1e-30)
        b = 10 * np.log10(np.mean(ib[i0:i0 + w, 0] ** 2) + 1e-30)
        ca.append(f"{1000.0 * i0 / ra:.0f}ms:{a:+.1f}/{b:+.1f}({b - a:+.1f})")
    print("rms dB of A/B (B-A) per window, left: " + " ".join(ca))
    return 0


def cmd_bands(files):
    import soundfile as sf
    for f in files:
        x, rate = sf.read(f)
        x = x if x.ndim == 1 else x[:, 0]
        tb = third_octave(x, rate)
        ref = np.mean([p for c, p in tb if 500 <= c <= 2000])
        print(f"{f.split(chr(47))[-1]} ({rate} Hz): " + " ".join(f"{int(round(c))}:{p - ref:+.1f}" for c, p in tb))
    return 0


def cmd_taps(args):
    rate, ir = read(args.ir)
    limit = min(len(ir), int(args.max_ms * 1e-3 * rate)) if args.max_ms > 0 else len(ir)
    sep = max(1, int(args.min_sep_ms * 1e-3 * rate))
    for c in range(ir.shape[1]):
        h = ir[:limit, c]
        idx = np.argsort(np.abs(h))[::-1]
        chosen = []
        for i in idx:
            val = abs(h[i])
            if val < args.thresh:
                break
            if all(abs(int(i) - p) >= sep for p in chosen):
                chosen.append(int(i))
                if args.top > 0 and len(chosen) >= args.top:
                    break
        chosen.sort()
        e_taps = sum(float(h[p]) ** 2 for p in chosen)
        e_tot = float(np.sum(h ** 2)) + 1e-30
        print(f"ch{c} ({len(chosen)} taps >= {args.thresh}, tap energy {100.0 * e_taps / e_tot:.1f}% of {10 * np.log10(e_tot):+.2f} dB):")
        print("  " + " ".join(f"{1000.0 * p / rate:.2f}ms[{p}]:{h[p]:+.4f}" for p in chosen))
        if args.shape:
            for p in ([0] if 0 not in chosen[:5] else []) + chosen[:5]:
                a = max(0, p - 2)
                b = min(len(h), p + 6)
                print(f"  shape@{p}: " + " ".join(f"{k}:{h[k]:+.4f}" for k in range(a, b)))
    return 0


def main():
    ap = argparse.ArgumentParser(usage=__doc__.split("\n\n")[0].replace("Usage: ", ""), description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    e = sub.add_parser("extract")
    e.add_argument("dry")
    e.add_argument("wet")
    e.add_argument("out")
    e.add_argument("--len-ms", type=float, default=600.0)
    e.add_argument("--eps", type=float, default=1e-3)
    e.add_argument("--cross", action="store_true")
    e.add_argument("--ref-ch0", action="store_true", help="use dry ch0 for both channels (mono/panned dry)")
    w = sub.add_parser("scan")
    w.add_argument("a")
    w.add_argument("b")
    w.add_argument("--from-ms", type=float, default=0.0)
    w.add_argument("--to-ms", type=float, default=300.0)
    w.add_argument("--span", type=float, default=0.01)
    lg = sub.add_parser("lags")
    lg.add_argument("a")
    lg.add_argument("b")
    lg.add_argument("--win-ms", type=float, default=20.0)
    lg.add_argument("--from-ms", type=float, default=40.0)
    lg.add_argument("--max-ms", type=float, default=300.0)
    lg.add_argument("--search", type=int, default=300)
    st = sub.add_parser("stats")
    st.add_argument("dry")
    st.add_argument("wets", nargs="+")
    st.add_argument("--len-ms", type=float, default=3900.0)
    ev = sub.add_parser("env")
    ev.add_argument("a")
    ev.add_argument("b")
    ev.add_argument("--win-ms", type=float, default=100.0)
    ev.add_argument("--max-ms", type=float, default=2000.0)
    bd = sub.add_parser("bands")
    bd.add_argument("files", nargs="+")
    tp = sub.add_parser("taps")
    tp.add_argument("ir")
    tp.add_argument("--thresh", type=float, default=0.015)
    tp.add_argument("--min-sep-ms", type=float, default=0.5)
    tp.add_argument("--max-ms", type=float, default=1500.0)
    tp.add_argument("--top", type=int, default=60)
    tp.add_argument("--shape", action="store_true")
    c = sub.add_parser("compare")
    c.add_argument("a")
    c.add_argument("b")
    c.add_argument("--len-ms", type=float, default=0.0)
    c.add_argument("--bands", action="store_true")
    p = sub.add_parser("apply")
    p.add_argument("ir")
    p.add_argument("input")
    p.add_argument("out")
    p.add_argument("--cross", action="store_true")
    args = ap.parse_args()
    if args.cmd == "extract":
        rate, dry = read(args.dry)
        _, wet = read(args.wet)
        if dry.shape[1] == 1 or getattr(args, "ref_ch0", False):
            dry = np.repeat(dry[:, :1], 2, 1)
        if wet.shape[1] == 1:
            wet = np.repeat(wet, 2, 1)
        h = extract(dry, wet, int(args.len_ms * 1e-3 * rate), args.eps, args.cross)
        write(args.out, rate, h)
        print(f"wrote {args.out} ({len(h)} frames, {h.shape[1]} channels)")
        return 0
    if args.cmd == "stats":
        return cmd_stats(args)
    if args.cmd == "env":
        return cmd_env(args)
    if args.cmd == "bands":
        return cmd_bands(args.files)
    if args.cmd == "taps":
        return cmd_taps(args)
    if args.cmd == "lags":
        return cmd_lags(args)
    if args.cmd == "scan":
        return cmd_scan(args)
    if args.cmd == "compare":
        return cmd_compare(args.a, args.b, int(args.len_ms * 1e-3 * read(args.a)[0]) if args.len_ms else 0, args.bands)
    rate, ir = read(args.ir)
    _, x = read(args.input)
    if x.shape[1] == 1:
        x = np.repeat(x, 2, 1)
    n = len(x)
    nfft = 1 << int(np.ceil(np.log2(n + len(ir))))
    X = [np.fft.rfft(x[:, c], nfft) for c in range(2)]
    if ir.shape[1] == 2:
        y = np.stack([np.fft.irfft(X[c] * np.fft.rfft(ir[:, c], nfft), nfft)[:n] for c in range(2)], 1)
    else:
        H = [np.fft.rfft(ir[:, k], nfft) for k in range(4)]
        y = np.stack([np.fft.irfft(X[0] * H[0] + X[1] * H[1], nfft)[:n], np.fft.irfft(X[0] * H[2] + X[1] * H[3], nfft)[:n]], 1)
    write(args.out, rate, y)
    print(f"wrote {args.out} ({n} frames)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
