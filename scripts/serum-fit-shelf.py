#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Fit one RBJ second order shelf or peaking filter to the gain table of a held-note capture (the output of serum-harmonic-gain.py).

Usage: scripts/serum-fit-shelf.py TABLE --kind high|low|peak|hpmix|lpmix|bpmix|ihpmix|ilpmix|ibpmix [--sr 48000] [--no-phase] [--fix-fc HZ] [--fix-gain DB] [--fix-q Q] [--fix-tau SAMPLES] [--fix-loss L] [--fmin HZ] [--fmax HZ] [--show]
  TABLE has the lines `f Hz  gain dB  phase deg` (serum-harmonic-gain.py output, native or reference). The model is the cookbook shelf the engine uses
  (A = 10^(dB/40), alpha = sin w0 / (2 Q)); the residual is the dB error plus, unless --no-phase, the phase error in degrees scaled by 0.1 (phase wrapped).
  hpmix, lpmix, bpmix: the model 1 + (A - 1) * H with H the RBJ highpass, lowpass or bandpass (unit peak gain) and A = 10^(dB/20) (the engine's one pole 6 dB types are of this form); the i forms are the inverse 1 / (1 + (1 / A - 1) * H).
  hpmixp: the filter part is followed by a first order section (1 + a - b + b z^-1) / (1 + a z^-1) of unit gain at DC (the two extra parameters are b = delay slot and a = loss slot).
  hpmixd, lpmixd, bpmixd, ihpmixd: the same with the filter part multiplied by exp (-j w tau) * (1 - loss (w / pi)^2) (two more free parameters: a delay in samples and a loss towards Nyquist).
  Free parameters: corner frequency, gain, Q (each can be fixed). Prints the fit (fc, gain dB, Q), the rms and the worst dB error, and with --show the table
  against the model. Exit 0.
"""
import argparse
import sys

import numpy as np
from scipy.optimize import least_squares
from scipy.signal import freqz


def coefficients(kind, fc, gain_db, q, sr):
    a = 10.0 ** (gain_db / 40.0)
    sq = np.sqrt(a)
    w0 = 2.0 * np.pi * fc / sr
    cw, sw = np.cos(w0), np.sin(w0)
    al = sw / (2.0 * max(0.1, q))
    t = 2.0 * sq * al
    if kind == "high":
        a0 = (a + 1) - (a - 1) * cw + t
        b = [a * ((a + 1) + (a - 1) * cw + t), -2 * a * ((a - 1) + (a + 1) * cw), a * ((a + 1) + (a - 1) * cw - t)]
        aa = [a0, 2 * ((a - 1) - (a + 1) * cw), (a + 1) - (a - 1) * cw - t]
    elif kind == "low":
        a0 = (a + 1) + (a - 1) * cw + t
        b = [a * ((a + 1) - (a - 1) * cw + t), 2 * a * ((a - 1) - (a + 1) * cw), a * ((a + 1) - (a - 1) * cw - t)]
        aa = [a0, -2 * ((a - 1) + (a + 1) * cw), (a + 1) + (a - 1) * cw - t]
    else:
        a0 = 1 + al / a
        b = [1 + al * a, -2 * cw, 1 - al * a]
        aa = [a0, -2 * cw, 1 - al / a]
    return np.array(b) / aa[0], np.array(aa) / aa[0]


LINEAR_DELAY = False
PORTION = ""
OUTER = False


def response(kind, fc, gain_db, q, sr, hz, tau=0.0, loss=0.0):
    if kind.endswith(("mix", "mixd", "mixp")):
        return mix_response(kind[:-1] if kind.endswith(("mixd", "mixp")) else kind, fc, gain_db, q, sr, hz, tau, loss)
    b, a = coefficients(kind, fc, gain_db, q, sr)
    _, h = freqz(b, a, worN=2.0 * np.pi * np.asarray(hz) / sr)
    return h


def mix_response(kind, fc, gain_db, q, sr, hz, tau=0.0, loss=0.0):
    """1 + (A - 1) * H with H the RBJ highpass, lowpass or bandpass (unit peak gain) of the same corner and Q, A = 10^(dB/20)."""
    w0 = 2.0 * np.pi * fc / sr
    cw, sw = np.cos(w0), np.sin(w0)
    al = sw / (2.0 * max(0.1, q))
    inverse = kind.startswith("i")
    kind = kind.lstrip("i") if inverse else kind
    g1 = np.tan(np.pi * fc / sr)
    if kind in ("hp1mix", "lp1mix"):
        b = [1.0, -1.0] if kind == "hp1mix" else [g1, g1]
        aa = [1.0 + g1, g1 - 1.0]
    elif kind == "hpmix":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
    elif kind == "lpmix":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
    else:
        b = [al, 0.0, -al]
    if kind not in ("hp1mix", "lp1mix"):
        aa = [1 + al, -2 * cw, 1 - al]
    w = 2.0 * np.pi * np.asarray(hz) / sr
    _, h = freqz(np.array(b) / aa[0], np.array(aa) / aa[0], worN=w)
    if PORTION == "p":
        h = h * ((1.0 + loss - tau) + tau * np.exp(-1j * w)) / (1.0 + loss * np.exp(-1j * w))
    elif LINEAR_DELAY:
        h = h * ((1.0 - tau) + tau * np.exp(-1j * w))
    else:
        h = h * np.exp(-1j * w * tau) * (1.0 - loss * (w / np.pi) ** 2)
    a_lin = 10.0 ** (gain_db / 20.0)
    if OUTER:
        d = np.exp(-1j * w * tau) * (1.0 - loss * (w / np.pi) ** 2)
        return d * (1.0 + (a_lin - 1.0) * (h / d))
    return 1.0 / (1.0 + (1.0 / a_lin - 1.0) * h) if inverse else 1.0 + (a_lin - 1.0) * h


def read_table(path, fmin, fmax):
    rows = []
    for line in open(path):
        p = line.split()
        if len(p) >= 3:
            try:
                rows.append((float(p[0]), float(p[1]), float(p[2])))
            except ValueError:
                pass
    rows = [r for r in rows if fmin <= r[0] <= fmax]
    return np.array([r[0] for r in rows]), np.array([r[1] for r in rows]), np.array([r[2] for r in rows])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("table")
    ap.add_argument("--kind", choices=["high", "low", "peak", "hpmix", "lpmix", "bpmix", "ihpmix", "ilpmix", "ibpmix", "hpmixd", "lpmixd", "bpmixd", "ihpmixd", "hpmixp", "hp1mixp", "lp1mixp", "lpmixp", "bpmixp"], required=True)
    ap.add_argument("--sr", type=float, default=48000.0)
    ap.add_argument("--no-phase", action="store_true")
    ap.add_argument("--fix-fc", type=float)
    ap.add_argument("--fix-gain", type=float)
    ap.add_argument("--fix-q", type=float)
    ap.add_argument("--fix-tau", type=float)
    ap.add_argument("--linear-delay", action="store_true", help="the d kinds use the two tap delay (1 - tau) + tau z^-1 (loss unused) instead of exp (-j w tau) (1 - loss (w / pi)^2)")
    ap.add_argument("--fix-loss", type=float)
    ap.add_argument("--outer-delay", action="store_true", help="the d kinds put the delay and loss in front of the whole mix, D (1 + (A - 1) H), instead of on the band part only")
    ap.add_argument("--fmin", type=float, default=0.0)
    ap.add_argument("--fmax", type=float, default=1e9)
    ap.add_argument("--show", action="store_true")
    ap.add_argument("--extract-d", action="store_true", help="with fixed --fix-fc --fix-gain --fix-q on a hpmix kind: print the measured delay section D = (H - 1) / (H0 - 1) (H0 the model without D): f, |D| dB, phase degrees")
    a = ap.parse_args()
    global LINEAR_DELAY, PORTION, OUTER
    OUTER = a.outer_delay
    LINEAR_DELAY = a.linear_delay
    PORTION = "p" if a.kind.endswith("p") else ""
    hz, db, ph = read_table(a.table, a.fmin, a.fmax)
    if len(hz) < 4:
        print("fewer than four rows", file=sys.stderr)
        return 1

    def unpack(x):
        it = iter(x)
        fc = a.fix_fc if a.fix_fc is not None else next(it)
        g = a.fix_gain if a.fix_gain is not None else next(it)
        q = a.fix_q if a.fix_q is not None else next(it)
        tau = (a.fix_tau if a.fix_tau is not None else next(it)) if a.kind.endswith(("d", "p")) else 0.0
        loss = (a.fix_loss if a.fix_loss is not None else next(it)) if a.kind.endswith(("d", "p")) else 0.0
        return fc, g, q, tau, loss

    def resid(x):
        fc, g, q, tau, loss = unpack(x)
        h = response(a.kind, fc, g, q, a.sr, hz, tau, loss)
        e = 20 * np.log10(np.maximum(np.abs(h), 1e-9)) - db
        if a.no_phase:
            return e
        pe = (np.degrees(np.angle(h)) - ph + 180.0) % 360.0 - 180.0
        return np.concatenate([e, 0.1 * pe])

    if a.extract_d:
        h0 = response(a.kind.rstrip("dp"), a.fix_fc, a.fix_gain, a.fix_q, a.sr, hz)
        hm = 10.0 ** (db / 20.0) * np.exp(1j * np.radians(ph))
        dd = (hm - 1.0) / (h0 - 1.0)
        for f, v in zip(hz, dd):
            print(f"{f:9.1f} {20 * np.log10(abs(v)):+7.2f} {np.degrees(np.angle(v)):+7.1f}")
        return 0
    best = None
    for fc in (80.0, 150.0, 250.0, 400.0, 700.0, 1200.0, 2500.0, 6000.0):
        for g in (-18.0, -8.0, 8.0, 18.0):
            for q in (0.5, 1.5, 4.0):
                x0, lo, hi = [], [], []
                if a.fix_fc is None:
                    x0.append(fc); lo.append(20.0); hi.append(0.45 * a.sr)
                if a.fix_gain is None:
                    x0.append(g); lo.append(-40.0); hi.append(40.0)
                if a.fix_q is None:
                    x0.append(q); lo.append(0.1); hi.append(40.0)
                if a.kind.endswith(("d", "p")):
                    if a.fix_tau is None:
                        x0.append(0.05); lo.append(-1.0); hi.append(1.0)
                    if a.fix_loss is None:
                        x0.append(0.1); lo.append(-1.0); hi.append(1.0)
                r = least_squares(resid, x0, bounds=(lo, hi))
                if best is None or r.cost < best.cost:
                    best = r
    fc, g, q, tau, loss = unpack(best.x)
    h = response(a.kind, fc, g, q, a.sr, hz, tau, loss)
    e = 20 * np.log10(np.maximum(np.abs(h), 1e-9)) - db
    print(f"{a.kind} shelf fc {fc:.1f} Hz  gain {g:+.2f} dB  Q {q:.3f}" + (f"  delay {tau:+.3f} samples  loss {loss:+.3f}" if a.kind.endswith(("d", "p")) else "") + f"  rms {np.sqrt(np.mean(e ** 2)):.2f} dB  worst {np.max(np.abs(e)):.2f} dB  ({len(hz)} rows)")
    if a.show:
        for f, d, p, m in zip(hz, db, ph, h):
            print(f"{f:9.1f} {d:+7.2f} {20 * np.log10(abs(m)):+7.2f}  {p:+7.1f} {np.degrees(np.angle(m)):+7.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
