#!/usr/bin/env python3
# SynthyBoy - fit the in-phase path of the imported Bode to the measured phase of the source AND to its waveform tail on a capture (in-phase corners, delay fixed).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/serum-bode-tail-fit.py SOURCE.tf.csv IN.wav OUT.wav --start HZ,HZ,... [--delay 5] [--lo 30] [--floor 3] [--hi 18000] [--phase-weight 3] [--min-corner 1.4] [--tail-weight 1] [--win-ms 100]
                                          [--floor-db -100] [--nfev 60] [--cpp] [--profile]

SOURCE.tf.csv: scripts/serum-tf-table.py --csv of noise through the source Bode at Shift 0, Wet 100 (f_hz,gain_db,phase_deg,coherence). IN.wav / OUT.wav: the capture before and after the
Bode of one case (a stage pair of scripts/serum-stage-capture.sh, Wet routed to 100 percent), left channel. The corners of delay + first-order allpass sections (a + z^-1) / (1 + a z^-1) are fitted
by least squares to two things at once: the phase (the residual in radians on a log grid from --floor to 0.49 x rate, weight 3 times higher above --lo) and the waveform of OUT (the residual of the
cascade output against OUT, divided by the rms of OUT in --win-ms windows with the floor --floor-db relative to the peak rms, so a quiet tail weighs as much as a loud note), scaled by --tail-weight.
Every pole real and stable, none below --min-corner or above 0.49 x rate. Prints the phase error and the waveform error (dB relative to OUT per window class); with --cpp the corner array. Exit 0 / 1."""
import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.optimize import least_squares
from scipy.signal import lfilter

spec = importlib.util.spec_from_file_location("inphase", Path(__file__).with_name("serum-bode-inphase-fit.py"))
ip = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ip)


def load_left(path):
    rate, d = wavfile.read(path)
    d = d.astype(np.float64)
    if np.abs(d).max() > 4.0:
        d /= 32768.0
    return rate, (d[:, 0] if d.ndim == 2 else d)


def run_cascade(x, a, delay):
    n0 = int(np.floor(delay))
    frac = float(np.clip(delay - n0, 0.0, 0.999))
    y = np.concatenate([np.zeros(n0), x])[:len(x)]
    if frac > 0.0:
        c = (1.0 - frac) / (1.0 + frac)
        y = lfilter([c, 1.0], [1.0, c], y)
    for ai in a:
        y = lfilter([ai, 1.0], [1.0, ai], y)
    return y


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("csv")
    ap.add_argument("inwav")
    ap.add_argument("outwav")
    ap.add_argument("--start", required=True)
    ap.add_argument("--delay", type=float, default=5.0)
    ap.add_argument("--lo", type=float, default=30.0)
    ap.add_argument("--floor", type=float, default=3.0)
    ap.add_argument("--hi", type=float, default=18000.0)
    ap.add_argument("--phase-weight", type=float, default=3.0)
    ap.add_argument("--min-corner", type=float, default=1.4)
    ap.add_argument("--tail-weight", type=float, default=1.0)
    ap.add_argument("--win-ms", type=float, default=100.0)
    ap.add_argument("--floor-db", type=float, default=-100.0)
    ap.add_argument("--nfev", type=int, default=60)
    ap.add_argument("--free-delay", action="store_true", help="the delay (samples) is fitted too")
    ap.add_argument("--rate", type=float, default=48000.0)
    ap.add_argument("--cpp", action="store_true")
    ap.add_argument("--profile", action="store_true")
    a = ap.parse_args()
    rate = a.rate
    ip.A_MIN = float(ip.coef(a.min_corner, rate))
    rows = np.loadtxt(a.csv, delimiter=",", skiprows=1)
    ok = (rows[:, 0] >= a.floor) & (rows[:, 0] <= 0.49 * rate) & (rows[:, 3] > 0.9)
    fs, ps = rows[ok, 0], np.unwrap(np.radians(rows[ok, 2]))
    f = np.geomspace(a.floor, 0.49 * rate, 1500)
    tgt = np.interp(f, fs, ps)
    wph = np.where(f < a.lo, 1.0, np.where(f <= a.hi, a.phase_weight, 0.3))
    r_in, x = load_left(a.inwav)
    r_out, y = load_left(a.outwav)
    n = min(len(x), len(y))
    x, y = x[:n], y[:n]
    win = int(a.win_ms * 1e-3 * rate)
    nwin = n // win
    rms = np.sqrt(np.mean(y[:nwin * win].reshape(nwin, win) ** 2, axis=1))
    rms = np.maximum(rms, rms.max() * 10 ** (a.floor_db / 20.0))
    scale = np.repeat(1.0 / rms, win)
    scale = np.concatenate([scale, np.full(n - len(scale), scale[-1])])
    start = np.sort(np.array([float(v) for v in a.start.split(",")]))
    u0 = ip.to_u(ip.coef(start, rate))
    nsec = len(u0)
    if a.free_delay:
        u0 = np.concatenate([u0, [a.delay]])
    k100 = int(np.argmin(np.abs(f - 100.0)))

    def split(v):
        return (v[:nsec], float(v[nsec])) if a.free_delay else (v, a.delay)

    def phase_res(v):
        u, d = split(v)
        ph = ip.cascade_phase(f, rate, ip.to_a(u)) + ip.delay_phase(f, d, rate)
        ph = ph - 2.0 * np.pi * np.round((ph[k100] - tgt[k100]) / (2.0 * np.pi))
        return wph * (ph - tgt)

    def tail_res(v):
        u, d = split(v)
        return a.tail_weight * scale * (run_cascade(x, ip.to_a(u), d) - y) / np.sqrt(n / 1000.0)

    def residual(u):
        return np.concatenate([phase_res(u), tail_res(u)])

    v = least_squares(residual, u0, method="trf", max_nfev=a.nfev, x_scale=1.0).x
    u, dly = split(v)
    e = np.degrees(phase_res(v) / wph)
    inb = (f >= a.lo) & (f <= a.hi)
    print(f"{len(u)} sections: phase error on {a.lo:.0f} .. {a.hi:.0f} Hz: rms {np.sqrt(np.mean(e[inb] ** 2)):.3f} deg max {np.max(np.abs(e[inb])):.3f} deg")
    iw = int(np.argmax(np.where(inb, np.abs(e), 0.0)))
    print(f"worst point {f[iw]:.1f} Hz {e[iw]:+.2f} deg")
    if a.profile:
        for lo in [15 * 2 ** k for k in range(11)]:
            sel = (f >= lo) & (f < lo * 2) & (f <= 18000)
            if sel.any():
                print(f"  {lo:7.0f} .. {lo * 2:7.0f} Hz  max {np.max(np.abs(e[sel])):6.3f} deg")
    yo = run_cascade(x, ip.to_a(u), dly)
    res = np.sqrt(np.mean((y - yo)[:nwin * win].reshape(nwin, win) ** 2, axis=1))
    rel = 20 * np.log10(np.maximum(res, 1e-30) / rms)
    print("waveform error per window (dB relative to the output rms of the window; time s: error dB / output dB):")
    print("  " + "  ".join(f"{i * a.win_ms / 1000.0:.1f}:{rel[i]:+.0f}/{20 * np.log10(rms[i]):+.0f}" for i in range(0, nwin, max(1, nwin // 30))))
    if a.cpp:
        print("corners:\n    " + ", ".join(f"{v:.17g}" for v in np.sort(ip.corner(ip.to_a(u), rate))))
        print(f"delay: {dly:.12g}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
