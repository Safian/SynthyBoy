#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compare measured fixed and moving voice filter carriers across engines.

Factors out the dry carrier to compute complex gain and inferred cutoff versus
time, rejects ill-conditioned (non-identifiable) samples, and quantifies whether
movement error follows cutoff amount, cutoff slope, or a consistent time lag
across pitches.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicSpline
from scipy.io.wavfile import read as wav_read
from scipy.ndimage import uniform_filter1d


def read_mono(path: Path) -> tuple[int, np.ndarray]:
    sr, data = wav_read(path)
    arr = np.asarray(data, dtype=np.float64)
    if arr.ndim > 1:
        arr = arr.mean(axis=1)
    return int(sr), arr


def note_freq_hz(midi_note: int) -> float:
    return 440.0 * (2.0 ** ((midi_note - 69) / 12.0))


def demodulate_grid_file(
    path: Path, notes: list[int], expected_sr: int | None = None
) -> tuple[int, np.ndarray]:
    sr, x = read_mono(path)
    if expected_sr is not None and sr != expected_sr:
        raise ValueError(f"Sample rate mismatch in {path}: {sr} != {expected_sr}")
    vals = []
    for j, note in enumerate(notes):
        i0 = int((j * 1.55 + 0.25) * sr)
        i1 = int((j * 1.55 + 0.90) * sr)
        idx = np.arange(i0, min(i1, len(x)))
        freq = note_freq_hz(note)
        carrier = np.exp(-2j * np.pi * freq * idx / sr)
        win = np.hanning(len(idx))
        vals.append(np.dot(x[idx], carrier * win))
    return sr, np.asarray(vals, dtype=np.complex128)


def build_static_splines(
    cut_grid_dir: Path,
    side: int,
    engine: str,
    notes: list[int],
    expected_sr: int | None = None,
) -> tuple[int, np.ndarray, CubicSpline]:
    pattern = f"law-{side}-*-{engine}.wav"
    files = sorted(cut_grid_dir.glob(pattern))
    if not files:
        raise FileNotFoundError(f"No files matching {pattern} in {cut_grid_dir}")

    grid = []
    vals = []
    sr_out = expected_sr
    for f in files:
        parts = f.stem.split("-")
        cutoff = float(parts[2])
        sr_out, z = demodulate_grid_file(f, notes, sr_out)
        grid.append(cutoff)
        vals.append(z)

    grid_arr = np.asarray(grid, dtype=np.float64)
    order = np.argsort(grid_arr)
    grid_arr = grid_arr[order]
    vals_arr = np.asarray(vals, dtype=np.complex128)[order]
    # Normalize each note to its highest-cutoff passband response.
    vals_norm = vals_arr / vals_arr[-1]
    spline = CubicSpline(grid_arr, vals_norm, axis=0)
    return sr_out, grid_arr, spline


def demodulate_motion_note(
    wet: np.ndarray,
    dry: np.ndarray,
    sr: int,
    note_index: int,
    midi_note: int,
    hop: int,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    freq = note_freq_hz(midi_note)
    width = max(1, round(2.0 * sr / freq))
    t0 = 0.6 + 2.5 * note_index + 0.13
    t1 = 0.6 + 2.5 * note_index + 1.98
    i0 = round(t0 * sr)
    i1 = min(round(t1 * sr), len(wet), len(dry))
    ii = np.arange(i0, i1, hop)

    n_samples = min(len(wet), len(dry))
    t_idx = np.arange(n_samples, dtype=np.float64)
    carrier = np.exp(-2j * np.pi * freq * t_idx / sr)

    def env(sig: np.ndarray) -> np.ndarray:
        z = sig[:n_samples] * carrier
        re = uniform_filter1d(z.real, width)[ii]
        im = uniform_filter1d(z.imag, width)[ii]
        return re + 1j * im

    u = env(wet)
    v = env(dry)
    dry_mag = np.abs(v)
    gain = np.where(dry_mag > 1e-12, u / np.where(dry_mag > 1e-12, v, 1.0), 0.0 + 0.0j)
    return ii / sr, gain, dry_mag


def invert_cutoff_with_confidence(
    gain: np.ndarray,
    dry_mag: np.ndarray,
    spline: CubicSpline,
    note_col: int,
    c_min: float,
    c_max: float,
    min_sensitivity: float,
    min_mag: float,
    max_phase_err: float,
    n_grid: int = 3000,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    cs = np.linspace(c_min, c_max, n_grid)
    h = spline(cs)[:, note_col]
    dh_dc = spline.derivative()(cs)[:, note_col]

    # Phase sensitivity |d(angle(H))/dc| = |Im((dH/dc) / H)|
    h_mag = np.abs(h)
    safe_h = np.where(h_mag > 1e-12, h, 1.0 + 0.0j)
    dphi_dc = np.abs(np.imag(dh_dc / safe_h))

    h_phase = np.angle(h)
    meas_phase = np.angle(gain)
    phase_err_mat = np.abs(np.angle(np.exp(1j * (h_phase[:, None] - meas_phase[None, :]))))
    best_k = phase_err_mat.argmin(axis=0)
    c_hat = cs[best_k]
    best_phase_err = phase_err_mat[best_k, np.arange(len(gain))]
    sens = dphi_dc[best_k]
    model_mag = h_mag[best_k]

    identifiable = (
        (dry_mag > 1e-9)
        & (model_mag >= min_mag)
        & (sens >= min_sensitivity)
        & (best_phase_err <= max_phase_err)
        & (c_hat > c_min + 0.01)
        & (c_hat < c_max - 0.01)
    )
    return c_hat, identifiable, sens


def r2_score(y: np.ndarray, y_pred: np.ndarray) -> float:
    ss_res = float(np.sum((y - y_pred) ** 2))
    ss_tot = float(np.sum((y - np.mean(y)) ** 2))
    if ss_tot <= 1e-18:
        return 0.0
    return 1.0 - ss_res / ss_tot


def analyze_note_motion(
    t_s: np.ndarray,
    c_ref: np.ndarray,
    valid_ref: np.ndarray,
    c_sb: np.ndarray,
    valid_sb: np.ndarray,
    hop: int,
    sr: int,
    max_lag_samples: int,
) -> dict:
    dt = hop / sr
    valid = valid_ref & valid_sb
    # Smooth central difference for slope dc_ref/dt
    dc_dt = np.gradient(c_ref, dt)

    # Trim edges slightly for lag sweep
    margin = max_lag_samples
    n = min(len(c_ref), len(c_sb))
    if n <= 2 * margin + 10:
        return {"accepted": 0, "total": n, "status": "insufficient_length"}

    inner = np.zeros(n, dtype=bool)
    inner[margin : n - margin] = True
    mask = valid[:n] & inner
    accepted = int(np.sum(mask))
    if accepted < 20:
        return {"accepted": accepted, "total": n, "status": "ill_conditioned"}

    idx = np.where(mask)[0]
    err = c_sb[idx] - c_ref[idx]
    amt = c_ref[idx]
    slope = dc_dt[idx]

    # 1. Amount-only linear fit: err ~ a + b * amt
    X_amt = np.column_stack([np.ones_like(amt), amt])
    beta_amt, *_ = np.linalg.lstsq(X_amt, err, rcond=None)
    r2_amt = r2_score(err, X_amt @ beta_amt)

    # 2. Slope-only linear fit: err ~ a + (-tau) * slope
    X_slp = np.column_stack([np.ones_like(slope), slope])
    beta_slp, *_ = np.linalg.lstsq(X_slp, err, rcond=None)
    r2_slp = r2_score(err, X_slp @ beta_slp)
    tau_slope_us = float(-beta_slp[1] * 1e6)

    # 3. Joint fit: err ~ a + b * amt + (-tau) * slope
    X_jnt = np.column_stack([np.ones_like(amt), amt, slope])
    beta_jnt, *_ = np.linalg.lstsq(X_jnt, err, rcond=None)
    r2_jnt = r2_score(err, X_jnt @ beta_jnt)
    tau_joint_us = float(-beta_jnt[2] * 1e6)

    # 4. Discrete lag sweep: min_lag mean(|c_sb[idx + lag] - c_ref[idx]|)
    lag_range = range(-max_lag_samples, max_lag_samples + 1)
    best_mae = float("inf")
    best_lag = 0
    mae_at_zero = float(np.mean(np.abs(err)))
    for lag in lag_range:
        mae = float(np.mean(np.abs(c_sb[idx + lag] - c_ref[idx])))
        if mae < best_mae:
            best_mae = mae
            best_lag = lag

    return {
        "accepted": accepted,
        "total": n,
        "accept_ratio": round(accepted / n, 4),
        "status": "ok",
        "err_quantiles": [round(float(q), 6) for q in np.quantile(err, [0.05, 0.5, 0.95])],
        "mae_at_zero": round(mae_at_zero, 6),
        "best_lag_samples": best_lag,
        "best_lag_us": round(best_lag * dt * 1e6, 2),
        "mae_at_best_lag": round(best_mae, 6),
        "r2_amount": round(r2_amt, 4),
        "r2_slope": round(r2_slp, 4),
        "r2_joint": round(r2_jnt, 4),
        "tau_slope_us": round(tau_slope_us, 2),
        "tau_joint_us": round(tau_joint_us, 2),
    }


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Compare measured fixed and moving voice filter carriers."
    )
    parser.add_argument("--cut-grid", type=Path, required=True, help="Static cutoff grid WAV dir")
    parser.add_argument("--motion", type=Path, required=True, help="Moving filter WAV dir")
    parser.add_argument("--ref-engine", default="ref", help="Reference engine suffix (default: ref)")
    parser.add_argument("--sb-engine", default="sb", help="Target engine suffix (default: sb)")
    parser.add_argument("--sides", default="0,1", help="Comma-separated filter sides (default: 0,1)")
    parser.add_argument("--control", default="cutoff", help="Motion control name (default: cutoff)")
    parser.add_argument("--dry-control", default="dry", help="Dry carrier control name (default: dry)")
    parser.add_argument("--notes", default="24,36,48,60,72,84", help="Grid MIDI notes")
    parser.add_argument("--active-notes", default="36,48,60,72", help="Motion MIDI notes")
    parser.add_argument("--hop", type=int, default=8, help="Envelope decimation hop (default: 8)")
    parser.add_argument(
        "--min-sensitivity",
        type=float,
        default=0.5,
        help="Min |d(phase)/dc| rad/unit-cutoff for identifiability (default: 0.5)",
    )
    parser.add_argument(
        "--min-mag",
        type=float,
        default=0.05,
        help="Min normalized model magnitude for identifiability (default: 0.05)",
    )
    parser.add_argument(
        "--max-phase-err",
        type=float,
        default=0.15,
        help="Max phase residual in rad for acceptance (default: 0.15)",
    )
    parser.add_argument(
        "--max-lag-samples",
        type=int,
        default=24,
        help="Max lag sweep in decimated samples (default: 24)",
    )
    parser.add_argument("--json-out", type=Path, default=None, help="Optional JSON output path")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    sides = [int(s.strip()) for s in args.sides.split(",") if s.strip()]
    notes = [int(n.strip()) for n in args.notes.split(",") if n.strip()]
    active_notes = [int(n.strip()) for n in args.active_notes.split(",") if n.strip()]

    report: dict = {"sides": {}}

    for side in sides:
        sr_ref, grid_ref, spline_ref = build_static_splines(
            args.cut_grid, side, args.ref_engine, notes
        )
        sr_sb, grid_sb, spline_sb = build_static_splines(
            args.cut_grid, side, args.sb_engine, notes, expected_sr=sr_ref
        )
        c_min = float(max(grid_ref.min(), grid_sb.min()))
        c_max = float(min(grid_ref.max(), grid_sb.max()))

        sr_w_ref, wet_ref = read_mono(args.motion / f"m-{side}-{args.control}-{args.ref_engine}.wav")
        sr_d_ref, dry_ref = read_mono(
            args.motion / f"m-{side}-{args.dry_control}-{args.ref_engine}.wav"
        )
        sr_w_sb, wet_sb = read_mono(args.motion / f"m-{side}-{args.control}-{args.sb_engine}.wav")
        sr_d_sb, dry_sb = read_mono(
            args.motion / f"m-{side}-{args.dry_control}-{args.sb_engine}.wav"
        )
        for sr_val in (sr_w_ref, sr_d_ref, sr_w_sb, sr_d_sb):
            if sr_val != sr_ref:
                raise ValueError(f"Sample rate mismatch: {sr_val} != {sr_ref}")

        side_res = {"notes": {}}
        for j, note in enumerate(active_notes):
            note_col = notes.index(note)
            t_ref, gain_ref, dmag_ref = demodulate_motion_note(
                wet_ref, dry_ref, sr_ref, j, note, args.hop
            )
            t_sb, gain_sb, dmag_sb = demodulate_motion_note(
                wet_sb, dry_sb, sr_ref, j, note, args.hop
            )

            c_ref, ok_ref, _ = invert_cutoff_with_confidence(
                gain_ref,
                dmag_ref,
                spline_ref,
                note_col,
                c_min,
                c_max,
                args.min_sensitivity,
                args.min_mag,
                args.max_phase_err,
            )
            c_sb, ok_sb, _ = invert_cutoff_with_confidence(
                gain_sb,
                dmag_sb,
                spline_sb,
                note_col,
                c_min,
                c_max,
                args.min_sensitivity,
                args.min_mag,
                args.max_phase_err,
            )

            res = analyze_note_motion(
                t_ref, c_ref, ok_ref, c_sb, ok_sb, args.hop, sr_ref, args.max_lag_samples
            )
            side_res["notes"][str(note)] = res
            if res["status"] == "ok":
                print(
                    f"filter {side} note {note}: accept {res['accepted']}/{res['total']} "
                    f"({res['accept_ratio']:.1%}), q={res['err_quantiles']}, "
                    f"mae0={res['mae_at_zero']:.5f} -> best_lag={res['best_lag_us']}us "
                    f"(mae={res['mae_at_best_lag']:.5f}), "
                    f"R2(amt={res['r2_amount']:.3f}, slope={res['r2_slope']:.3f}, "
                    f"joint={res['r2_joint']:.3f}), tau_joint={res['tau_joint_us']}us"
                )
            else:
                print(
                    f"filter {side} note {note}: REJECTED ({res['status']}, "
                    f"accepted={res['accepted']}/{res['total']})"
                )

        report["sides"][str(side)] = side_res

    if args.json_out is not None:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    return 0


if __name__ == "__main__":
    sys.exit(main())
