#!/usr/bin/env python3
# SynthyBoy - list the tap delays a chorus gives to each impulse of an impulse-train capture, or score one capture against another.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-chorus-taps.py DRY.wav WET.wav [--window-ms 40] [--threshold 0.1] [--first 12]
       serum-chorus-taps.py DRY.wav REF.wav --vs OTHER.wav [--skip 1] [--first 40] [--fit]

DRY holds the impulse train (one click per note), WET the chorus output for the same notes. For every click of DRY the peaks of WET
within the window after it are printed per channel as (delay ms : height relative to the click), so the sweep of the tap delays
over the clicks can be compared between two captures. With --vs the first peak of every click (per channel) of REF and OTHER is
compared instead: the rms and the mean signed difference in ms over the clicks after the first --skip ones (a positive mean means
OTHER has the larger delays) and the rms of the click to click steps of both (the sweep slope).
"""
import argparse

import numpy as np
from scipy.io import wavfile


def to_float(a):
    return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)


def find_clicks(dry, rate):
    mono = np.abs(dry).max(axis=1)
    clicks = [i for i in range(1, len(mono) - 1) if mono[i] > 0.3 * mono.max() and mono[i] >= mono[i - 1] and mono[i] > mono[i + 1]]
    merged = []
    for i in clicks:
        if not merged or i - merged[-1] > rate * 0.01:
            merged.append(i)
    return merged, mono


def peaks(wet, c, ch, window, height, threshold):
    seg = np.abs(wet[c : c + window, ch]) / height
    return [(j, seg[j]) for j in range(1, len(seg) - 1) if seg[j] > threshold and seg[j] >= seg[j - 1] and seg[j] > seg[j + 1]]


def first_taps_ms(wet, clicks, mono, rate, window, threshold, ch):
    out = []
    for c in clicks:
        taps = peaks(wet, c, ch, window, mono[c], threshold)
        out.append(1000.0 * taps[0][0] / rate if taps else np.nan)
    return np.array(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dry")
    ap.add_argument("wet")
    ap.add_argument("--window-ms", type=float, default=40.0)
    ap.add_argument("--threshold", type=float, default=0.1, help="peak height relative to the click height")
    ap.add_argument("--first", type=int, default=12, help="number of clicks to print / compare")
    ap.add_argument("--vs", help="second wet capture: print the first tap difference of WET and this file")
    ap.add_argument("--fit", action="store_true", help="with --vs: fit the difference as a constant plus a time shift of the sweep (difference = a + b * slope of REF per click): the constant is a tap offset, b x the click spacing the sweep shift")
    ap.add_argument("--skip", type=int, default=1, help="with --vs: leave out this many first clicks (the source treats the first one differently)")
    ap.add_argument("--summary", action="store_true", help="summarise min/max delay, median step slope, and zero-crossing LFO period per channel (use --window-ms 85 for high depths)")
    ap.add_argument("--fit-model", action="store_true", help="fit d1, d2, extent (ms), rate (Hz), and phase (cycles) to both taps per channel using exact read times (use --window-ms 90)")
    args = ap.parse_args()
    rate, dry = wavfile.read(args.dry)
    _, wet = wavfile.read(args.wet)
    dry, wet = to_float(dry), to_float(wet)
    merged, mono = find_clicks(dry, rate)
    window = int(rate * args.window_ms * 0.001)
    if args.fit_model:
        from scipy.optimize import minimize

        def tri(ph):
            f = ph - np.floor(ph)
            return 1.0 - np.abs(2.0 * f - 1.0)

        clicks = merged[args.skip : args.first]
        c0 = merged[0]
        obs = [[], []]
        for ch in range(2):
            for c in clicks:
                raw = peaks(wet, c, ch, window, mono[c], max(args.threshold, 0.65))
                if not raw:
                    raw = peaks(wet, c, ch, window, mono[c], args.threshold)
                ms = [1000.0 * j / rate for j, _ in raw]
                if len(ms) >= 2:
                    obs[ch].append((c / rate, c0 / rate, ms[0], ms[-1]))
        fits = []
        for ch, name in enumerate("LR"):
            rows = obs[ch]
            t_arr = np.array([r[0] for r in rows])
            t0 = rows[0][1]
            y_lo = np.array([r[2] for r in rows])
            y_hi = np.array([r[3] for r in rows])
            ext0 = max(5.0, float(np.max(y_hi) - 12.0))
            best = None
            for f0 in np.linspace(0.05, 1.5, 30):
                for p0 in np.linspace(0.0, 0.9, 10):
                    def loss(x):
                        d1, d2, ext, f, ph = x
                        # evaluate LFO at arrival time t + delay (exact Doppler read time)
                        tr1 = (t_arr - t0) + y_lo * 0.001
                        tr2 = (t_arr - t0) + y_hi * 0.001
                        # two candidates depending on whether y_lo is tap1 or tap2 at each sample
                        p1_lo = d1 + ext * tri(f * tr1 + ph)
                        p2_lo = d2 + ext * (1.0 - tri(f * tr1 + ph))
                        p1_hi = d1 + ext * tri(f * tr2 + ph)
                        p2_hi = d2 + ext * (1.0 - tri(f * tr2 + ph))
                        err_a = (p1_lo - y_lo) ** 2 + (p2_hi - y_hi) ** 2
                        err_b = (p2_lo - y_lo) ** 2 + (p1_hi - y_hi) ** 2
                        return float(np.mean(np.minimum(err_a, err_b)))
                    v = loss([5.3, 12.3, ext0, f0, p0])
                    if best is None or v < best[0]:
                        best = (v, [5.3, 12.3, ext0, f0, p0])
            res = minimize(
                lambda x: (lambda d1, d2, ext, f, ph: float(np.mean(np.minimum(
                    (d1 + ext * tri(f * ((t_arr - t0) + y_lo * 0.001) + ph) - y_lo) ** 2 + (d2 + ext * (1.0 - tri(f * ((t_arr - t0) + y_hi * 0.001) + ph)) - y_hi) ** 2,
                    (d2 + ext * (1.0 - tri(f * ((t_arr - t0) + y_lo * 0.001) + ph)) - y_lo) ** 2 + (d1 + ext * tri(f * ((t_arr - t0) + y_hi * 0.001) + ph) - y_hi) ** 2
                ))))(*x),
                best[1],
                method="Nelder-Mead",
                options={"maxiter": 4000, "xatol": 1e-4, "fatol": 1e-6},
            )
            d1, d2, ext, f, ph = res.x
            ph = ph % 1.0
            rms = np.sqrt(res.fun)
            fits.append((d1, d2, ext, f, ph, rms))
            print(f"{name}: d1={d1:.3f} d2={d2:.3f} extent={ext:.3f} ms  rate={f:.4f} Hz  phase={ph:.4f}  rms={rms:.3f} ms  ({len(rows)} clicks)")
        if len(fits) == 2:
            print(f"   R/L extent={fits[1][2] / fits[0][2]:.4f}  rate_ratio={fits[1][3] / fits[0][3]:.4f}  dPhase={(fits[1][4] - fits[0][4]) % 1.0:.4f}")
        return
    if args.summary:
        clicks = merged[args.skip : args.first]
        dt = float(np.mean(np.diff(clicks))) / rate
        for ch, name in enumerate("LR"):
            t1, t2 = [], []
            for c in clicks:
                raw = peaks(wet, c, ch, window, mono[c], max(args.threshold, 0.65))
                if not raw:
                    raw = peaks(wet, c, ch, window, mono[c], args.threshold)
                ms = [1000.0 * j / rate for j, _ in raw]
                t1.append(ms[0] if len(ms) >= 1 else np.nan)
                t2.append(ms[-1] if len(ms) >= 2 else np.nan)
            a1, a2 = np.array(t1), np.array(t2)
            vals = np.concatenate([a1[~np.isnan(a1)], a2[~np.isnan(a2)]])
            # Estimate LFO rate from turning points / slope of a1 + a2 separation
            sep = np.abs(a2 - a1)
            dstep = np.abs(np.diff(a1))
            med_slope = float(np.nanmedian(dstep)) / dt
            print(f"{name}: min1={np.nanmin(a1):.2f} max1={np.nanmax(a1):.2f} max2={np.nanmax(a2):.2f} min2={np.nanmin(a2):.2f} med_slope={med_slope:.2f} ms/s  (peaks={len(vals)})")
        return
    if args.vs:
        _, other = wavfile.read(args.vs)
        other = to_float(other)
        clicks = merged[args.skip : args.first]
        for ch, name in enumerate("LR"):
            a = first_taps_ms(wet, clicks, mono, rate, window, args.threshold, ch)
            b = first_taps_ms(other, clicks, mono, rate, window, args.threshold, ch)
            d = b - a
            ok = ~np.isnan(d)
            sa, sb = np.diff(a), np.diff(b)
            print(f"{name}: {ok.sum()} clicks, rms {np.sqrt(np.mean(d[ok] ** 2)):.3f} ms, mean {np.mean(d[ok]):+.3f} ms, step rms ref {np.sqrt(np.nanmean(sa ** 2)):.3f} other {np.sqrt(np.nanmean(sb ** 2)):.3f}")
            if args.fit and ok.sum() > 3:
                slope = np.gradient(a)
                good = ok & ~np.isnan(slope)
                mat = np.stack([np.ones(good.sum()), slope[good]], axis=1)
                coef, *_ = np.linalg.lstsq(mat, d[good], rcond=None)
                res = d[good] - mat @ coef
                spacing = 1000.0 * float(np.mean(np.diff(clicks))) / rate
                print(f"   fit: constant {coef[0]:+.3f} ms, sweep shift {coef[1] * spacing:+.2f} ms (OTHER later when positive), residual rms {np.sqrt(np.mean(res ** 2)):.3f} ms")
        return
    for n, c in enumerate(merged[: args.first]):
        parts = []
        for ch, name in enumerate("LR"):
            taps = peaks(wet, c, ch, window, mono[c], args.threshold)
            parts.append(name + " " + " ".join(f"{1000.0 * j / rate:.2f}:{h:.2f}" for j, h in taps[:4]))
        print(f"click {n} at {c / rate:.3f}s  " + "   ".join(parts))


if __name__ == "__main__":
    main()
