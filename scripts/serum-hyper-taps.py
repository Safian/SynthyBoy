#!/usr/bin/env python3
# SynthyBoy - the tap table of a multi-voice Hyper stage: per click and channel the delay and gain of every voice, from the impulse response of the stage.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-hyper-taps.py DRY.wav WET.wav [WET2.wav ...] --times 1.0,2.0 [--win 0.06] [--max-ms 30] [--taps 8] [--hp-hz 240] [--reg 0.003] [--min-gain 0.04] [--channel left|right|both]

DRY is the capture of the clicks with the stage off (the input), every WET the same clicks through the stage (source capture, engine render, ...). For every click time (seconds)
the impulse response of each channel is read by Wiener deconvolution of the window [t - 2 ms, t + win] (left in -> left out, right in -> right out), the known voice high-pass
(--hp-hz, 2-pole Butterworth, 0 = off) is divided out with the same regularisation so every voice is one narrow peak, the dry tap (first 0.8 ms) is reported as `dry`, and the
--taps largest peaks above --min-gain (relative to the dry click) are listed as `delay_ms:gain` sorted by delay (parabolic sub-sample position). Two captures side by side give the
tap table of the source and of ours per click; the per-voice sweep is read down the clicks of one channel. --csv FILE also writes one row per tap (capture, click, channel, delay, gain).
Exit 0; 1 on a bad file."""
import argparse
import csv
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, freqz


def load(path):
    rate, x = wavfile.read(path)
    x = x.astype(np.float64) / (np.iinfo(x.dtype).max if x.dtype.kind == "i" else 1.0)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    return rate, x


def impulse_response(dry, wet, rate, hi, reg, hp_hz):
    """Wiener deconvolution of one window; the voice high-pass divided out (Wiener) when hp_hz > 0."""
    nfft = 1 << int(np.ceil(np.log2(len(dry) + len(wet))))
    d = np.fft.rfft(dry, nfft)
    w = np.fft.rfft(wet, nfft)
    spec = w * np.conj(d) / (np.abs(d) ** 2 + reg * float(np.mean(np.abs(d) ** 2)) + 1e-30)
    if hp_hz > 0:
        b, a = butter(2, hp_hz / (rate / 2), btype="high")
        _, hp = freqz(b, a, worN=nfft // 2 + 1)
        spec = spec * np.conj(hp) / (np.abs(hp) ** 2 + 0.02)
    return np.fft.irfft(spec, nfft)[:hi]


def peaks(h, rate, count, min_gain, dry_gain):
    """Largest peaks of |h| after the dry tap, parabolic sub-sample delays in ms; returns (delay_ms, gain relative to dry_gain)."""
    skip = int(0.0008 * rate)
    a = np.abs(h.copy())
    a[:skip] = 0.0
    out = []
    for _ in range(count):
        k = int(np.argmax(a))
        if k < 1 or k >= len(a) - 1 or a[k] < min_gain * abs(dry_gain):
            break
        y0, y1, y2 = abs(h[k - 1]), abs(h[k]), abs(h[k + 1])
        den = y0 - 2 * y1 + y2
        off = 0.5 * (y0 - y2) / den if den != 0 else 0.0
        out.append((1000.0 * (k + off) / rate, float(h[k] / dry_gain)))
        a[max(0, k - int(0.0004 * rate)):k + int(0.0004 * rate) + 1] = 0.0
    return sorted(out)


def tri(ph):
    ph = ph - np.floor(ph)
    return 1.0 - np.abs(2.0 * ph - 1.0)


def fit_voices(name, ch, times, obs, lo, hi):
    """Per voice (one per positive peak of the first click) the triangle start phase and rate that put the model delays on the observed peaks of every click."""
    t = np.array(times) - times[0]
    first = sorted(obs[0])
    best = None
    for dmax in np.arange(lo, hi, 0.05):
        total, res = 0.0, []
        for d0 in first:
            if d0 > dmax:
                total += 1e3
                res.append(None)
                continue
            cands = []
            for ph0 in (d0 / (2 * dmax), 1.0 - d0 / (2 * dmax)):
                for f in np.arange(0.0, 0.2, 0.0005):
                    model = dmax * tri(ph0 + f * t)
                    cost = 0.0
                    for m, o in zip(model, obs):
                        cost += min(min((abs(m - x) for x in o), default=3.0), 3.0) ** 2
                    cands.append((cost, ph0, f))
            c = min(cands)
            total += c[0]
            res.append(c)
        if best is None or total < best[0]:
            best = (total, dmax, res)
    print("%s %s Dmax %.2f ms  total cost %.2f" % (name, ch, best[1], best[0]))
    for d0, c in zip(first, best[2]):
        if c is not None:
            print("  start %.2f ms  phase0 %.4f  rate %.4f Hz  rms %.3f ms" % (d0, c[1], c[2], np.sqrt(c[0] / len(times))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wets", nargs="+")
    ap.add_argument("--times", required=True)
    ap.add_argument("--win", type=float, default=0.06)
    ap.add_argument("--max-ms", type=float, default=30.0)
    ap.add_argument("--taps", type=int, default=8)
    ap.add_argument("--hp-hz", type=float, default=240.0)
    ap.add_argument("--reg", type=float, default=0.003)
    ap.add_argument("--min-gain", type=float, default=0.04)
    ap.add_argument("--channel", default="both", choices=["left", "right", "both"])
    ap.add_argument("--csv")
    ap.add_argument("--fit", action="store_true", help="fit every voice of every capture and channel as a delay triangle Dmax * tri(phi0 + f * (t - first click)) to the positive peaks (gain above 0.5) of all clicks; prints phi0, f (Hz) and the rms residual, Dmax in ms scanned over --dmax-ms LO,HI")
    ap.add_argument("--dmax-ms", default="10,24")
    ap.add_argument("--match", action="store_true", help="with two captures (source, ours): the rms distance of every positive peak of ours to the nearest positive peak of the source over the clicks, per channel")
    ap.add_argument("--probe", help="comma separated delays (ms): print the impulse response (relative to the dry tap, largest of +-3 samples) at each of them per click")
    ap.add_argument("--quiet", action="store_true", help="do not print the tap lines")
    a = ap.parse_args()
    try:
        rate, dry = load(a.dry)
        wets = [load(p)[1] for p in a.wets]
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    chans = {"left": [0], "right": [1], "both": [0, 1]}[a.channel]
    pre, win, hi = int(0.002 * rate), int(a.win * rate), int(a.max_ms * 0.001 * rate)
    rows = []
    for t in [float(s) for s in a.times.split(",")]:
        s0 = int(t * rate) - pre
        for ch in chans:
            for wi, wet in enumerate(wets):
                n = min(len(dry), len(wet))
                seg = slice(s0, min(s0 + pre + win, n))
                h = impulse_response(dry[seg, ch], wet[seg, ch], rate, hi, a.reg, a.hp_hz)
                dg = float(h[:int(0.0008 * rate)][np.argmax(np.abs(h[:int(0.0008 * rate)]))])
                pk = peaks(h, rate, a.taps, a.min_gain, dg if dg != 0 else 1.0)
                if not a.quiet:
                    print("t %.3f %s #%d dry %.3f  " % (t, "LR"[ch], wi, dg) + " ".join("%.2f:%+.2f" % p for p in pk))
                if a.probe:
                    vals = []
                    for pd in [float(s) for s in a.probe.split(",")]:
                        k = int(round(pd * 0.001 * rate))
                        vals.append(h[k - 3:k + 4][np.argmax(np.abs(h[k - 3:k + 4]))] / (dg if dg != 0 else 1.0))
                    print("t %.3f %s #%d probe " % (t, "LR"[ch], wi) + " ".join("%+.3f" % v for v in vals))
                rows += [(a.wets[wi], t, "LR"[ch], d, g) for d, g in pk]
    if a.csv:
        with open(a.csv, "w", newline="") as f:
            csv.writer(f).writerows([("capture", "click_s", "channel", "delay_ms", "gain")] + rows)
    if a.match:
        if len(a.wets) != 2:
            print("--match needs exactly two captures: source first, then ours", file=sys.stderr)
            return 1
        times = [float(s) for s in a.times.split(",")]
        for c in chans:
            err = []
            for tt in times:
                src = [d for (n, t, ch, d, g) in rows if n == a.wets[0] and ch == "LR"[c] and t == tt and g > 0.5]
                our = [d for (n, t, ch, d, g) in rows if n == a.wets[1] and ch == "LR"[c] and t == tt and g > 0.5]
                err.append(float(np.mean([min((abs(x - y) for y in src), default=3.0) ** 2 for x in our])) if our else 9.0)
            print("match %s rms %.3f ms (first 3 clicks %.3f, last 3 %.3f)" % ("LR"[c], np.sqrt(np.mean(err)), np.sqrt(np.mean(err[:3])), np.sqrt(np.mean(err[-3:]))))
    if a.fit:
        lo, hi_d = [float(s) for s in a.dmax_ms.split(",")]
        times = [float(s) for s in a.times.split(",")]
        for wi, name in enumerate(a.wets):
            for c in chans:
                obs = [[d for (n, t, ch, d, g) in rows if n == name and ch == "LR"[c] and t == tt and g > 0.5] for tt in times]
                fit_voices(name, "LR"[c], times, obs, lo, hi_d)
    return 0


if __name__ == "__main__":
    sys.exit(main())
