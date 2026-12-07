#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Reusable CLI analysis of source vs target oscillator dry stems.

Measures per-note/segment phase, gain, envelope, and spectral errors on the
original timeline using consistent gain and no per-case optimal time alignment
as the headline metric (with optional diagnostic lag/gain fit).

Supports explicit --pair arguments, --manifest TSV, or --source-dir / --target-dir
auto-matching, and ranks A/B, 1/16 voices, and warp vs no-warp comparisons.
"""

import argparse
import cmath
import csv
import json
import math
import os
import re
import struct
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple


def read_wav_stereo(path: Path) -> Tuple[int, List[float], List[float]]:
    """Read a WAV file (PCM 16/24/32-bit or IEEE float32/64) into (sr, L, R)."""
    with open(path, "rb") as f:
        riff, _, wave_id = struct.unpack("<4sI4s", f.read(12))
        if riff != b"RIFF" or wave_id != b"WAVE":
            raise ValueError(f"Not a valid RIFF/WAVE file: {path}")
        fmt_tag = None
        channels = 0
        sr = 0
        bps = 0
        data_bytes = b""
        while True:
            hdr = f.read(8)
            if len(hdr) < 8:
                break
            cid, csize = struct.unpack("<4sI", hdr)
            if cid == b"fmt ":
                fmt_data = f.read(csize)
                fmt_tag, channels, sr, _, _, bps = struct.unpack("<HHIIHH", fmt_data[:16])
                if fmt_tag == 0xFFFE and len(fmt_data) >= 26:
                    fmt_tag = struct.unpack("<H", fmt_data[24:26])[0]
            elif cid == b"data":
                data_bytes = f.read(csize)
            else:
                f.seek(csize, 1)
            if csize & 1:
                f.seek(1, 1)

    if fmt_tag is None or not data_bytes:
        raise ValueError(f"Missing fmt or data chunk in {path}")

    if fmt_tag == 3 and bps == 32:
        n = len(data_bytes) // 4
        samples = struct.unpack("<" + "f" * n, data_bytes)
    elif fmt_tag == 3 and bps == 64:
        n = len(data_bytes) // 8
        samples = struct.unpack("<" + "d" * n, data_bytes)
    elif fmt_tag == 1 and bps == 16:
        n = len(data_bytes) // 2
        raw = struct.unpack("<" + "h" * n, data_bytes)
        samples = [x / 32768.0 for x in raw]
    elif fmt_tag == 1 and bps == 32:
        n = len(data_bytes) // 4
        raw = struct.unpack("<" + "i" * n, data_bytes)
        samples = [x / 2147483648.0 for x in raw]
    else:
        raise ValueError(f"Unsupported WAV format tag={fmt_tag} bps={bps} in {path}")

    if channels == 1:
        left = list(samples)
        right = list(samples)
    elif channels >= 2:
        left = list(samples[0::channels])
        right = list(samples[1::channels])
    else:
        raise ValueError(f"Invalid channel count {channels} in {path}")

    return sr, left, right


def fft_radix2(x: List[complex]) -> List[complex]:
    """Cooley-Tukey radix-2 FFT (length must be a power of 2)."""
    n = len(x)
    if n <= 1:
        return x
    even = fft_radix2(x[0::2])
    odd = fft_radix2(x[1::2])
    factor = [cmath.exp(-2j * math.pi * k / n) * odd[k] for k in range(n // 2)]
    return [even[k] + factor[k] for k in range(n // 2)] + [
        even[k] - factor[k] for k in range(n // 2)
    ]


def hann_window(n: int) -> List[float]:
    return [0.5 * (1.0 - math.cos(2.0 * math.pi * i / (n - 1))) for i in range(n)]


def compute_segment_metrics(
    src_l: List[float],
    src_r: List[float],
    tgt_l: List[float],
    tgt_r: List[float],
    sr: int,
    gain: float = 1.0,
    fft_size: int = 2048,
) -> Dict[str, float]:
    """Compute phase, gain, envelope, and spectral errors on a segment."""
    n = min(len(src_l), len(tgt_l))
    if n == 0:
        return {
            "rms_src_db": -120.0,
            "rms_tgt_db": -120.0,
            "gain_err_db": 0.0,
            "env_err_db": 0.0,
            "phase_corr": 1.0,
            "spec_err_db": 0.0,
            "waveform_nrmse": 0.0,
        }

    # Mono sum for phase/spectral/envelope stability, plus stereo energy
    s_mono = [0.5 * (src_l[i] + src_r[i]) for i in range(n)]
    t_mono = [0.5 * (tgt_l[i] + tgt_r[i]) * gain for i in range(n)]

    s_sq = sum(x * x for x in s_mono) / n
    t_sq = sum(x * x for x in t_mono) / n
    rms_s = math.sqrt(s_sq)
    rms_t = math.sqrt(t_sq)

    eps = 1e-12
    rms_s_db = 20.0 * math.log10(rms_s + eps)
    rms_t_db = 20.0 * math.log10(rms_t + eps)
    gain_err_db = rms_t_db - rms_s_db

    # Envelope error: 10 ms sub-frames
    hop_env = max(1, int(0.010 * sr))
    env_diffs = []
    for start in range(0, n - hop_env + 1, hop_env):
        es = math.sqrt(sum(s_mono[i] * s_mono[i] for i in range(start, start + hop_env)) / hop_env)
        et = math.sqrt(sum(t_mono[i] * t_mono[i] for i in range(start, start + hop_env)) / hop_env)
        if es > 1e-5 or et > 1e-5:
            env_diffs.append(abs(20.0 * math.log10(et + eps) - 20.0 * math.log10(es + eps)))
    env_err_db = sum(env_diffs) / len(env_diffs) if env_diffs else 0.0

    # Phase / waveform correlation (at exact timeline alignment)
    denom = math.sqrt(s_sq * t_sq) * n
    if denom > eps:
        dot = sum(s_mono[i] * t_mono[i] for i in range(n))
        phase_corr = dot / denom
    else:
        phase_corr = 1.0

    # Waveform NRMSE
    mse = sum((t_mono[i] - s_mono[i]) ** 2 for i in range(n)) / n
    waveform_nrmse = math.sqrt(mse) / (rms_s + eps)

    # Spectral error (averaged magnitude spectrum in dB over 50 Hz .. 16 kHz)
    win = hann_window(fft_size)
    hop_fft = fft_size // 2
    n_bins = fft_size // 2 + 1
    min_bin = max(1, int(50.0 * fft_size / sr))
    max_bin = min(n_bins - 1, int(16000.0 * fft_size / sr))

    s_mag_acc = [0.0] * n_bins
    t_mag_acc = [0.0] * n_bins
    frames = 0
    for start in range(0, n - fft_size + 1, hop_fft):
        s_in = [complex(s_mono[start + i] * win[i], 0.0) for i in range(fft_size)]
        t_in = [complex(t_mono[start + i] * win[i], 0.0) for i in range(fft_size)]
        s_spec = fft_radix2(s_in)
        t_spec = fft_radix2(t_in)
        for b in range(min_bin, max_bin + 1):
            s_mag_acc[b] += abs(s_spec[b])
            t_mag_acc[b] += abs(t_spec[b])
        frames += 1

    if frames > 0:
        spec_diffs = []
        for b in range(min_bin, max_bin + 1):
            sm = s_mag_acc[b] / frames
            tm = t_mag_acc[b] / frames
            if sm > 1e-6 or tm > 1e-6:
                spec_diffs.append(abs(20.0 * math.log10(tm + eps) - 20.0 * math.log10(sm + eps)))
        spec_err_db = sum(spec_diffs) / len(spec_diffs) if spec_diffs else 0.0
    else:
        spec_err_db = 0.0

    return {
        "rms_src_db": rms_s_db,
        "rms_tgt_db": rms_t_db,
        "gain_err_db": gain_err_db,
        "env_err_db": env_err_db,
        "phase_corr": phase_corr,
        "spec_err_db": spec_err_db,
        "waveform_nrmse": waveform_nrmse,
    }


def diagnostic_lag_fit(
    src_l: List[float],
    src_r: List[float],
    tgt_l: List[float],
    tgt_r: List[float],
    max_lag: int = 128,
) -> Tuple[int, float, float]:
    """Optional diagnostic: find optimal integer lag (samples) and gain."""
    n = min(len(src_l), len(tgt_l))
    s_mono = [0.5 * (src_l[i] + src_r[i]) for i in range(n)]
    t_mono = [0.5 * (tgt_l[i] + tgt_r[i]) for i in range(n)]

    best_lag = 0
    best_corr = -2.0
    best_gain = 1.0
    for lag in range(-max_lag, max_lag + 1):
        i0 = max(0, -lag)
        i1 = min(n, n - lag)
        if i1 - i0 < 64:
            continue
        s_sq = sum(s_mono[i] * s_mono[i] for i in range(i0, i1))
        t_sq = sum(t_mono[i + lag] * t_mono[i + lag] for i in range(i0, i1))
        denom = math.sqrt(s_sq * t_sq)
        if denom < 1e-12:
            continue
        dot = sum(s_mono[i] * t_mono[i + lag] for i in range(i0, i1))
        corr = dot / denom
        if corr > best_corr:
            best_corr = corr
            best_lag = lag
            best_gain = dot / (t_sq + 1e-12)
    return best_lag, best_corr, best_gain


def analyze_pair(
    track_id: str,
    src_path: Path,
    tgt_path: Path,
    segment_sec: float = 0.5,
    gain: float = 1.0,
    diagnostic_fit: bool = False,
    meta: Optional[Dict[str, str]] = None,
) -> Dict[str, object]:
    """Analyze a single source vs target WAV pair across timeline segments."""
    sr_s, s_l, s_r = read_wav_stereo(src_path)
    sr_t, t_l, t_r = read_wav_stereo(tgt_path)
    if sr_s != sr_t:
        raise ValueError(f"Sample rate mismatch for {track_id}: {sr_s} vs {sr_t}")

    n = min(len(s_l), len(t_l))
    seg_len = max(1, int(segment_sec * sr_s))
    active_segments = []

    for idx, start in enumerate(range(0, n, seg_len)):
        end = min(n, start + seg_len)
        if end - start < seg_len // 2:
            continue
        m = compute_segment_metrics(
            s_l[start:end],
            s_r[start:end],
            t_l[start:end],
            t_r[start:end],
            sr_s,
            gain=gain,
        )
        if m["rms_src_db"] > -60.0 or m["rms_tgt_db"] > -60.0:
            m["segment"] = idx
            m["start_s"] = start / sr_s
            active_segments.append(m)

    if not active_segments:
        active_segments.append(
            compute_segment_metrics(s_l[:n], s_r[:n], t_l[:n], t_r[:n], sr_s, gain=gain)
        )

    mean_gain_err = sum(abs(x["gain_err_db"]) for x in active_segments) / len(active_segments)
    mean_env_err = sum(x["env_err_db"] for x in active_segments) / len(active_segments)
    mean_phase_corr = sum(x["phase_corr"] for x in active_segments) / len(active_segments)
    mean_spec_err = sum(x["spec_err_db"] for x in active_segments) / len(active_segments)
    mean_nrmse = sum(x["waveform_nrmse"] for x in active_segments) / len(active_segments)

    # Composite parity error score (lower is better)
    composite_score = (
        0.35 * mean_spec_err
        + 0.25 * mean_env_err
        + 0.20 * mean_gain_err
        + 0.20 * (1.0 - max(-1.0, min(1.0, mean_phase_corr))) * 10.0
    )

    result: Dict[str, object] = {
        "track_id": track_id,
        "source_wav": str(src_path),
        "target_wav": str(tgt_path),
        "active_segments": len(active_segments),
        "mean_abs_gain_err_db": round(mean_gain_err, 4),
        "mean_env_err_db": round(mean_env_err, 4),
        "mean_phase_corr": round(mean_phase_corr, 4),
        "mean_spec_err_db": round(mean_spec_err, 4),
        "mean_waveform_nrmse": round(mean_nrmse, 4),
        "composite_score": round(composite_score, 4),
    }
    if meta:
        result.update(meta)

    if diagnostic_fit:
        # Run diagnostic fit on the first active segment
        first_start = int(active_segments[0].get("start_s", 0.0) * sr_s)
        first_end = min(n, first_start + seg_len)
        lag, corr, opt_gain = diagnostic_lag_fit(
            s_l[first_start:first_end],
            s_r[first_start:first_end],
            t_l[first_start:first_end],
            t_r[first_start:first_end],
        )
        result["diag_opt_lag_samples"] = lag
        result["diag_opt_corr"] = round(corr, 4)
        result["diag_opt_gain"] = round(opt_gain, 4)

    return result


def infer_metadata(track_id: str) -> Dict[str, str]:
    """Infer osc (A/B), voices (1/16), and warp (warp/nowarp) from track_id."""
    tid = track_id.lower()
    osc = "A" if ("osc-a" in tid or "source-0" in tid or "osc_a" in tid) else (
        "B" if ("osc-b" in tid or "source-1" in tid or "osc_b" in tid) else "unknown"
    )
    if re.search(r"(?:^|[-_])16v(?:$|[-_])", tid):
        voices = "16"
    elif re.search(r"(?:^|[-_])(?:1v|unison-1)(?:$|[-_])", tid):
        voices = "1"
    else:
        voices = "unknown"
    warp = "nowarp" if ("nowarp" in tid or "no-warp" in tid or "no_warp" in tid) else (
        "warp" if ("warp" in tid) else "unknown"
    )
    return {"osc": osc, "voices": voices, "warp": warp}


def load_pairs_from_args(args: argparse.Namespace) -> List[Tuple[str, Path, Path, Dict[str, str]]]:
    pairs: List[Tuple[str, Path, Path, Dict[str, str]]] = []

    if args.manifest:
        with open(args.manifest, "r", newline="") as f:
            reader = csv.DictReader(f, delimiter="\t")
            for row in reader:
                tid = row["track_id"]
                src = Path(row["source_wav"])
                tgt = Path(row["target_wav"])
                meta = {
                    k: v
                    for k, v in row.items()
                    if k not in ("track_id", "source_wav", "target_wav") and v
                }
                if not meta:
                    meta = infer_metadata(tid)
                pairs.append((tid, src, tgt, meta))

    for spec in args.pair or []:
        parts = spec.split(":", 2)
        if len(parts) != 3:
            raise ValueError(f"--pair must be TRACK_ID:SOURCE_WAV:TARGET_WAV, got: {spec}")
        tid, src, tgt = parts
        pairs.append((tid, Path(src), Path(tgt), infer_metadata(tid)))

    if args.source_dir and args.target_dir:
        src_dir = Path(args.source_dir)
        tgt_dir = Path(args.target_dir)
        tgt_files = {p.name: p for p in sorted(tgt_dir.glob("*.wav"))}
        for src_p in sorted(src_dir.glob("*.wav")):
            stem = src_p.name
            # Match serum-prefx-X.wav -> prefx-X.wav or exact filename
            cand_names = [stem]
            if stem.startswith("serum-"):
                cand_names.append(stem[len("serum-"):])
            matched = None
            for cname in cand_names:
                if cname in tgt_files:
                    matched = tgt_files[cname]
                    break
            if matched is not None:
                tid = matched.stem
                pairs.append((tid, src_p, matched, infer_metadata(tid)))

    return pairs


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Analyze source vs target oscillator dry stems on the original timeline."
    )
    parser.add_argument("--manifest", help="TSV manifest with track_id, source_wav, target_wav")
    parser.add_argument(
        "--pair",
        action="append",
        help="Explicit pair TRACK_ID:SOURCE_WAV:TARGET_WAV (repeatable)",
    )
    parser.add_argument("--source-dir", help="Directory of source WAVs for auto-matching")
    parser.add_argument("--target-dir", help="Directory of target WAVs for auto-matching")
    parser.add_argument(
        "--segment-sec",
        type=float,
        default=0.5,
        help="Segment duration in seconds on the original timeline (default: 0.5)",
    )
    parser.add_argument(
        "--gain",
        type=float,
        default=1.0,
        help="Consistent gain multiplier applied to target (default: 1.0)",
    )
    parser.add_argument(
        "--diagnostic-fit",
        action="store_true",
        help="Include optional per-case lag/gain diagnostic fit (not used in headline score)",
    )
    parser.add_argument("--json-out", help="Optional path to write full JSON results")
    args = parser.parse_args()

    pairs = load_pairs_from_args(args)
    if not pairs:
        parser.error("No WAV pairs provided. Use --manifest, --pair, or --source-dir/--target-dir.")

    results = []
    for tid, src, tgt, meta in pairs:
        res = analyze_pair(
            tid,
            src,
            tgt,
            segment_sec=args.segment_sec,
            gain=args.gain,
            diagnostic_fit=args.diagnostic_fit,
            meta=meta,
        )
        results.append(res)

    # Rank by composite_score descending (worst parity first)
    ranked = sorted(results, key=lambda r: float(r["composite_score"]), reverse=True)

    print(
        f"{'RANK':<4} {'TRACK_ID':<28} {'OSC':<7} {'VOX':<7} {'WARP':<7} "
        f"{'SCORE':>7} {'SPEC_dB':>8} {'ENV_dB':>7} {'GAIN_dB':>8} {'PH_CORR':>8}"
    )
    print("-" * 102)
    for idx, r in enumerate(ranked, 1):
        print(
            f"{idx:<4} {str(r['track_id']):<28} {str(r.get('osc', '-')):<7} "
            f"{str(r.get('voices', '-')):<7} {str(r.get('warp', '-')):<7} "
            f"{r['composite_score']:>7.4f} {r['mean_spec_err_db']:>8.4f} "
            f"{r['mean_env_err_db']:>7.4f} {r['mean_abs_gain_err_db']:>8.4f} "
            f"{r['mean_phase_corr']:>8.4f}"
        )

    if args.json_out:
        with open(args.json_out, "w") as f:
            json.dump(ranked, f, indent=2)

    return 0


if __name__ == "__main__":
    sys.exit(main())
