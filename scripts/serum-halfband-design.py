#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Design a two path all-pass (polyphase IIR) half-band filter from an elliptic prototype and report its passband and stopband.

Usage: scripts/serum-halfband-design.py --order N --stop-db DB [--pass-hz HZ] [--rate HZ]
  H (z) = 0.5 (A0 (z^2) + z^-1 A1 (z^2)), A0 and A1 products of first order sections (a + z^-2) / (1 + a z^-2). The elliptic halfband of odd order N and stopband
  attenuation DB has all poles on the imaginary axis (z = +- j sqrt (a)); the coefficients a are those pole radii squared, alternating between the two paths from
  the smallest. Prints the coefficients of path 0 and path 1, the response at --pass-hz (default 20500 for --rate 96000) and at the stopband edge, and the group delay
  at --pass-hz in samples of --rate. Exit 0.
"""
import argparse

import numpy as np
from scipy import signal


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--order", type=int, required=True)
    ap.add_argument("--stop-db", type=float, required=True)
    ap.add_argument("--pass-hz", type=float, default=20500.0)
    ap.add_argument("--rate", type=float, default=96000.0)
    a = ap.parse_args()
    rp = -10 * np.log10(1 - 10 ** (-a.stop_db / 10))
    b, aa = signal.ellip(a.order, rp, a.stop_db, 0.5, "low")
    poles = np.roots(aa)
    upper = sorted(p for p in poles if p.imag > 1e-9)
    coefs = sorted(float(abs(p) ** 2) for p in upper)
    c0, c1 = coefs[0::2], coefs[1::2]
    # response from the two paths
    w = np.linspace(0, np.pi, 4097)
    z2 = np.exp(-2j * w)

    def path(cs):
        r = np.ones_like(z2)
        for c in cs:
            r = r * (c + z2) / (1 + c * z2)
        return r

    h = 0.5 * (path(c0) + np.exp(-1j * w) * path(c1))
    f = w / (2 * np.pi) * a.rate
    i = np.argmin(abs(f - a.pass_hz))
    gd = -np.gradient(np.unwrap(np.angle(h)), w)
    stop = np.max(20 * np.log10(np.abs(h[f >= a.rate / 2 - a.pass_hz])))
    print(f"path0 {' '.join(f'{c:.9f}' for c in c0)}")
    print(f"path1 {' '.join(f'{c:.9f}' for c in c1)}")
    print(f"at {a.pass_hz:.0f} Hz: {20 * np.log10(abs(h[i])):+.4f} dB  group delay {gd[i]:.2f} samples; stopband above {a.rate / 2 - a.pass_hz:.0f} Hz: {stop:.1f} dB; max passband ripple below {a.pass_hz:.0f} Hz {np.max(np.abs(20 * np.log10(np.abs(h[f <= a.pass_hz])))):.4f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
