#!/usr/bin/env python3
# SynthyBoy - host-only preset import and render comparison.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Run the importer, both renderers and the parity metrics from a JSON manifest.

Cases contain id, preset, duration, and either midi or notes. Optional reference
uses an existing reference WAV. Paths in the manifest are relative to the manifest.
Use --help for the local executables and asset paths.
"""

import argparse
import hashlib
import json
import math
import os
import re
import shutil
import struct
import subprocess
from collections import defaultdict, deque
from fractions import Fraction
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.ndimage import uniform_filter1d
from scipy.signal import correlate, find_peaks, stft


BAND_EDGES = (0, 125, 250, 450, 750, 1200, 1850, 2850, 4500, 7200, 11700, np.inf)


def midi_tracks(data):
    offset = 0
    while offset < len(data):
        if len(data) - offset < 8:
            raise ValueError("truncated MIDI chunk header")
        tag, size = struct.unpack_from(">4sI", data, offset)
        offset += 8
        if offset + size > len(data):
            raise ValueError("truncated MIDI chunk")
        yield tag, data[offset:offset + size]
        offset += size


def midi_events(track):
    offset, tick, running = 0, 0, None

    def take(count):
        nonlocal offset
        if offset + count > len(track):
            raise ValueError("truncated MIDI event")
        result = track[offset:offset + count]
        offset += count
        return result

    def variable():
        value = 0
        for _ in range(4):
            byte = take(1)[0]
            value = (value << 7) | (byte & 127)
            if byte < 128:
                return value
        raise ValueError("invalid MIDI variable length value")

    while offset < len(track):
        tick += variable()
        status = take(1)[0]
        if status < 128:
            if running is None:
                raise ValueError("MIDI running status without a channel event")
            offset -= 1
            status = running
        if status == 0xff:
            running = None
            kind = take(1)[0]
            payload = take(variable())
            if kind == 0x51:
                if len(payload) != 3 or not int.from_bytes(payload, "big"):
                    raise ValueError("invalid MIDI tempo")
                yield tick, "tempo", int.from_bytes(payload, "big"), 0
            if kind == 0x2f:
                return
        elif status in (0xf0, 0xf7):
            raise ValueError("system-exclusive MIDI is not representable by the reference renderer")
        elif 0x80 <= status <= 0x9f and status & 15 == 0:
            running = status
            key, velocity = take(2)
            if max(key, velocity) > 127:
                raise ValueError("invalid MIDI note")
            if status < 0x90 and velocity:
                raise ValueError("MIDI release velocity is not representable by the reference renderer")
            yield tick, "on" if status >= 0x90 and velocity else "off", key, velocity
        else:
            raise ValueError("reference renderer requires channel-1 MIDI note events")
    raise ValueError("missing MIDI end-of-track")


def read_midi(path, sample_rate, constant_bpm=None, allow_tempo_changes=False, return_bpm=False):
    stream = iter(midi_tracks(path.read_bytes()))
    tag, header = next(stream, (None, b""))
    if tag != b"MThd" or len(header) < 6:
        raise ValueError("missing MIDI header")
    fmt, count, division = struct.unpack_from(">HHH", header)
    if fmt not in (0, 1) or count == 0 or division == 0 or division & 0x8000:
        raise ValueError("expected format 0 or 1 MIDI with PPQ timing")
    tracks = [payload for kind, payload in stream if kind == b"MTrk"]
    if len(tracks) != count:
        raise ValueError("MIDI track count differs from header")
    events = sorted((tick, t, i, kind, a, b) for t, track in enumerate(tracks)
                    for i, (tick, kind, a, b) in enumerate(midi_events(track)))
    tempo = 500000
    for tick, _, _, kind, value, _ in events:
        if tick != 0:
            break
        if kind == "tempo":
            tempo = value
    initial_tempo = tempo
    changes = any(tick > 0 and kind == "tempo" and value != initial_tempo
                  for tick, _, _, kind, value, _ in events)
    if changes and not allow_tempo_changes:
        raise ValueError("changing MIDI tempo requires allow_tempo_changes for note-only replay")
    if constant_bpm is not None:
        requested = 60_000_000 / constant_bpm
        if any(kind == "tempo" and abs(value - requested) > 0.5
               for _, _, _, kind, value, _ in events) and not allow_tempo_changes:
            raise ValueError("MIDI tempo conflicts with explicit BPM")
        if not any(kind == "tempo" for _, _, _, kind, _, _ in events):
            tempo = initial_tempo = Fraction(60_000_000) / Fraction(str(constant_bpm))
    previous, clock = 0, Fraction(0)
    active, notes, original = defaultdict(deque), [], []
    for tick, _, _, kind, a, b in events:
        clock += Fraction((tick - previous) * tempo * sample_rate, division * 1000000)
        frame = int(clock + Fraction(1, 2))
        previous = tick
        if kind == "tempo":
            tempo = a
        else:
            original.append((frame, kind, a))
            if kind == "on":
                active[a].append(len(notes))
                notes.append([a, b, frame, None])
            else:
                if not active[a]:
                    raise ValueError("MIDI note-off without a note-on")
                start = active[a].popleft()
                notes[start][3] = frame
    if not notes or any(end is None or end <= start for _, _, start, end in notes):
        raise ValueError("MIDI contains empty or unfinished notes")
    replay = sorted([(frame, kind, key) for key, _, start, end in notes
                     for frame, kind in ((start, "on"), (end, "off"))], key=lambda event: event[0])
    if replay != original:
        raise ValueError("simultaneous MIDI note order cannot be preserved by the reference renderer")
    return (notes, constant_bpm or 60_000_000 / initial_tempo) if return_bpm else notes


def literal_notes(spec, sample_rate):
    notes = []
    for entry in spec.split(","):
        key, velocity, start, duration = entry.split(":")
        key, velocity = int(key), int(velocity)
        start, duration = Fraction(start), Fraction(duration)
        first = int(start * sample_rate + Fraction(1, 2))
        end = int((start + duration) * sample_rate + Fraction(1, 2))
        if not (0 <= key <= 127 and 1 <= velocity <= 127 and start >= 0 and end > first):
            raise ValueError("invalid note")
        notes.append([key, velocity, first, end])
    return notes


def wav(path, sample_rate, frames):
    rate, data = wavfile.read(path)
    if rate != sample_rate or data.shape != (frames, 2):
        raise ValueError(f"{path} does not match the manifest sample rate, duration and stereo layout")
    if np.issubdtype(data.dtype, np.integer):
        if not np.issubdtype(data.dtype, np.signedinteger):
            raise ValueError(f"unsupported unsigned PCM in {path}")
        data = data.astype(float) / (1 << (data.dtype.itemsize * 8 - 1))
    if not np.isfinite(data).all():
        raise ValueError(f"non-finite samples in {path}")
    return data.astype(float)


def rms_db(value):
    return float(20 * np.log10(max(np.sqrt(np.mean(value ** 2)), 1e-12)))


def _corr(a, b):
    da = a - np.mean(a)
    db = b - np.mean(b)
    denom = float(np.sqrt(np.sum(da ** 2) * np.sum(db ** 2)))
    if denom <= 1e-12:
        return 0.0
    return float(np.sum(da * db) / denom)


def channel_metrics(reference, native):
    pairs = ((reference[:, 0], native[:, 0]), (reference[:, 1], native[:, 1]),
             (reference.mean(axis=1), native.mean(axis=1)),
             ((reference[:, 0] - reference[:, 1]) / 2, (native[:, 0] - native[:, 1]) / 2))
    out = {name: {"reference_rms_dbfs": rms_db(before), "native_rms_dbfs": rms_db(after),
                  "residual_rms_dbfs": rms_db(after - before)}
           for name, (before, after) in zip(("left", "right", "mid", "side"), pairs)}
    lr_corr = 0.5 * (_corr(reference[:, 0], native[:, 0]) + _corr(reference[:, 1], native[:, 1]))
    swapped_corr = 0.5 * (_corr(reference[:, 0], native[:, 1]) + _corr(reference[:, 1], native[:, 0]))
    side_active = out["side"]["reference_rms_dbfs"] > -60.0 or out["side"]["native_rms_dbfs"] > -60.0
    side, mid = out["side"], out["mid"]
    ref_side_mid = side["reference_rms_dbfs"] - mid["reference_rms_dbfs"]
    native_side_mid = side["native_rms_dbfs"] - mid["native_rms_dbfs"]
    out["side_mid_delta_db"] = native_side_mid - ref_side_mid if side_active else 0.0
    out["lr_correlation"] = lr_corr
    out["swapped_lr_correlation"] = swapped_corr
    out["lr_swap_detected"] = bool(side_active and swapped_corr > lr_corr + 0.1 and swapped_corr > 0.5)
    return out


def estimate_pitch_hz(signal, sample_rate, expected_hz=None):
    mono = np.mean(signal, axis=1)
    if not np.any(mono):
        return None
    # Focus on the steady portion if long enough
    n = len(mono)
    if n > sample_rate // 10:
        start = min(n // 10, int(0.05 * sample_rate))
        mono = mono[start:]
    mono = mono - np.mean(mono)
    if np.sqrt(np.mean(mono ** 2)) < 1e-6:
        return None
    min_hz = max(7.0, expected_hz / 4) if expected_hz else 20.0
    max_hz = min(sample_rate / 4, expected_hz * 4) if expected_hz else 4000.0
    min_lag = max(2, int(sample_rate / max_hz))
    max_lag = min(len(mono) // 2, int(sample_rate / min_hz))
    if max_lag <= min_lag:
        return None
    acf = correlate(mono, mono, mode="full", method="fft")[len(mono) - 1:]
    acf /= acf[0]
    peaks = find_peaks(acf[:max_lag + 2])[0]
    peaks = peaks[(peaks >= min_lag) & (peaks <= max_lag)]
    if not len(peaks):
        return None
    best = np.max(acf[peaks])
    candidates = peaks[acf[peaks] >= max(0.55, best * 0.92)]
    if not len(candidates):
        return None
    lag = int(candidates[0])
    if 0 < lag < len(acf) - 1:
        y0, y1, y2 = acf[lag - 1], acf[lag], acf[lag + 1]
        denom = 2.0 * (y0 - 2.0 * y1 + y2)
        if abs(denom) > 1e-12:
            lag = lag + (y0 - y2) / denom
    return float(sample_rate / lag) if lag > 0 else None


def pitch_metrics(reference, native, sample_rate, key):
    expected_hz = 440.0 * (2.0 ** ((key - 69) / 12.0))
    ref_hz = estimate_pitch_hz(reference, sample_rate, expected_hz)
    nat_hz = estimate_pitch_hz(native, sample_rate, expected_hz)
    if ref_hz is None or nat_hz is None or ref_hz <= 0 or nat_hz <= 0:
        return {"expected_hz": expected_hz, "reference_hz": ref_hz, "native_hz": nat_hz,
                "error_cents": None, "abs_error_cents": None}
    error_cents = float(1200.0 * math.log2(nat_hz / ref_hz))
    return {"expected_hz": expected_hz, "reference_hz": ref_hz, "native_hz": nat_hz,
            "error_cents": error_cents, "abs_error_cents": abs(error_cents)}


def metrics(reference, native, sample_rate, notes=None):
    if not np.any(reference):
        raise ValueError("silent reference audio")
    normalized = [a / max(np.sqrt(np.mean(a ** 2)), 1e-12) for a in (reference, native)]
    block = round(sample_rate * .05)
    env = [10 * np.log10(np.maximum(np.mean(a[:len(a) // block * block].reshape(-1, block, 2) ** 2,
                                            axis=(1, 2)), 1e-12)) for a in normalized]
    nfft = round(sample_rate * .064)
    spectra = []
    for a in normalized:
        f, _, transform = stft(a.T, fs=sample_rate, nperseg=nfft, noverlap=round(nfft * .8125))
        power = np.mean(abs(transform) ** 2, axis=0)
        bands = np.array([power[(f >= lo) & (f < hi)].sum(axis=0) for lo, hi in zip(BAND_EDGES, BAND_EDGES[1:])])
        spectra.append(10 * np.log10(np.maximum(uniform_filter1d(bands, 5, axis=1), 1e-9)))
    active = env[0] > -37
    if not np.any(active):
        raise ValueError("no active reference windows")
    window = max(1, round(sample_rate * .02))

    def window_db(signal):
        return np.array([rms_db(signal[start:start + window]) for start in range(0, len(signal), window)])

    raw_ref, raw_native = map(window_db, (reference, native))
    present_ref, present_native = raw_ref > -50.0, raw_native > -50.0
    dropout_ratio = float(np.sum(present_ref & (raw_native < -70.0)) / max(1, np.sum(present_ref)))
    spurious_ratio = float(np.sum(present_native & (raw_ref < -70.0)) / max(1, np.sum(present_native)))
    weight = np.clip((spectra[0] + 55) / 38, 0, 1) ** 1.5
    weight_sum = float(np.sum(weight))
    if weight_sum == 0:
        raise ValueError("no measurable reference bands")
    error = np.minimum(abs(spectra[1] - spectra[0]), 38)
    level_delta_db = rms_db(native) - rms_db(reference)
    out = {
        "spectrum_db": float(np.sum(error * weight) / weight_sum),
        "envelope_db": float(np.mean(abs(env[1] - env[0])[active])),
        "envelope_p95_db": float(np.quantile(abs(env[1] - env[0])[active], .95)),
        "level_delta_db": level_delta_db,
        "abs_level_delta_db": abs(level_delta_db),
        "relative_rms_percent": float(100 * np.linalg.norm(native - reference) / np.linalg.norm(reference)),
        "dropout_ratio": dropout_ratio,
        "spurious_ratio": spurious_ratio,
        "stereo": channel_metrics(reference, native),
    }
    if notes:
        held = np.zeros(len(raw_ref), dtype=bool)
        for _, _, start, end in notes:
            held[start // window:(end + window - 1) // window] = True
        missing = present_ref & (raw_native < -70.0)
        out["dropout_windows"] = {name: {"reference_active": int(np.sum(present_ref & mask)),
                                         "missing": int(np.sum(missing & mask))}
                                  for name, mask in (("held", held), ("released", ~held))}
        last_off = max(end for _, _, _, end in notes)
        if last_off < len(reference):
            rel_ref_env, rel_nat_env = (window_db(signal[last_off:]) for signal in (reference, native))
            rel_active = (rel_ref_env > -60.0) | (rel_nat_env > -60.0)
            out["release_envelope_db"] = float(np.mean(abs(rel_nat_env - rel_ref_env)[rel_active])) if np.any(rel_active) else 0.0
            out["release_level_delta_db"] = rms_db(native[last_off:]) - rms_db(reference[last_off:])
    return out


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, log, env=None):
    with log.open("wb") as stream:
        result = subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT, timeout=120, env=env)
    if result.returncode:
        raise ValueError(f"{command[0]} exited with {result.returncode}. See {log}")


def case_format(case, preset):
    fmt = case.get("format")
    if fmt is not None:
        if fmt not in ("serum", "vital", "native"):
            raise ValueError(f"unsupported preset format {fmt!r}")
        return fmt
    suffix = preset.suffix.lower()
    if suffix in (".fxp", ".serumpreset", ".serumfxpreset", ".serumlfo", ".serumwavetable"):
        return "serum"
    if suffix == ".vital":
        return "vital"
    if suffix == ".sbpreset":
        return "native"
    raise ValueError(f"cannot infer preset format from {preset.name}")


def load_import_report(imported_presets, preset_stem, log_path):
    for candidate in (imported_presets / f"{preset_stem}.report.json",
                      imported_presets / f"{preset_stem}.json",
                      imported_presets / "report.json"):
        if candidate.is_file():
            return json.loads(candidate.read_text())
    if log_path.is_file():
        text = log_path.read_text(errors="replace").strip()
        if text.startswith("{") and text.endswith("}"):
            try:
                return json.loads(text)
            except json.JSONDecodeError:
                pass
    return None


def evaluate_thresholds(scores, thresholds):
    failures = []
    checks = (
        ("max_spectrum_db", scores.get("spectrum_db")),
        ("max_envelope_db", scores.get("envelope_db")),
        ("max_envelope_p95_db", scores.get("envelope_p95_db")),
        ("max_abs_level_delta_db", scores.get("abs_level_delta_db")),
        ("max_relative_rms_percent", scores.get("relative_rms_percent")),
        ("max_aligned_rms_percent", scores.get("aligned_waveform", {}).get("relative_rms_percent")),
        ("max_dropout_ratio", scores.get("dropout_ratio")),
        ("max_spurious_ratio", scores.get("spurious_ratio")),
        ("max_release_envelope_db", scores.get("release_envelope_db")),
        ("max_abs_side_mid_delta_db", abs(scores["stereo"]["side_mid_delta_db"]) if "stereo" in scores else None),
    )
    unknown = set(thresholds) - {key for key, _ in checks} - {"max_pitch_error_cents", "forbid_lr_swap"}
    if unknown:
        raise ValueError(f"unknown threshold: {', '.join(sorted(unknown))}")
    for key, limit in thresholds.items():
        valid = isinstance(limit, bool) if key == "forbid_lr_swap" else (
            type(limit) in (float, int) and math.isfinite(limit) and limit >= 0)
        if not valid:
            raise ValueError(f"invalid threshold {key}: {limit!r}")
    for key, value in checks:
        if key in thresholds:
            if value is None:
                failures.append(f"{key}: metric unavailable")
            elif value > thresholds[key]:
                failures.append(f"{key}: {value:.4f} > {thresholds[key]:.4f}")
    if "max_pitch_error_cents" in thresholds:
        pitch = scores.get("pitch") or {}
        err = pitch.get("abs_error_cents")
        if err is None:
            failures.append("max_pitch_error_cents: pitch unavailable")
        elif err > thresholds["max_pitch_error_cents"]:
            failures.append(f"max_pitch_error_cents: {err:.4f} > {thresholds['max_pitch_error_cents']:.4f}")
    if thresholds.get("forbid_lr_swap") and scores.get("stereo", {}).get("lr_swap_detected"):
        failures.append("forbid_lr_swap: L/R swap detected")
    return not failures, failures


def aligned_waveform(reference, native, rate):
    """Report one shared integer lag for stereo. Positive means native is late."""
    limit = min(round(rate * .005), (len(reference) - 1) // 2)
    center = len(reference) - 1
    corr = sum(correlate(native[:, ch], reference[:, ch], method="fft")[center - limit:center + limit + 1]
               for ch in range(2))
    lag = int(np.argmax(corr)) - limit if np.any(native) else 0
    before = reference[max(0, -lag):len(reference) - max(0, lag)]
    after = native[max(0, lag):len(native) - max(0, -lag)]
    norm = np.linalg.norm(before)
    return {"lag_samples": lag, "relative_rms_percent": float(100 * np.linalg.norm(after - before) / norm)
            if norm else None}


def capture_features(signal, rate):
    """Raw (unmatched gain) level, spectrum, envelope and stereo width per capture."""
    block = round(rate * .05)
    env = signal[:len(signal) // block * block].reshape(-1, block, 2)
    envelope = 10 * np.log10(np.maximum(np.mean(env ** 2, axis=(1, 2)), 1e-12))
    size = round(rate * .064)
    f, _, transform = stft(signal.T, fs=rate, nperseg=size, noverlap=size // 2)
    power = np.mean(abs(transform) ** 2, axis=(0, 2))
    band_db = [float(10 * np.log10(max(power[(f >= lo) & (f < hi)].sum(), 1e-12)))
               for lo, hi in zip(BAND_EDGES, BAND_EDGES[1:]) if lo < rate / 2]
    return {"level_dbfs": rms_db(signal), "envelope_dbfs": envelope.tolist(), "band_power_db": band_db,
            "side_mid_db": rms_db((signal[:, 0] - signal[:, 1]) / 2) - rms_db(signal.mean(axis=1))}


def prepare_patch(case, preset, fmt, root, args):
    if fmt == "native":
        if case.get("embedded_midi"):
            raise ValueError("embedded_midi requires an imported source preset")
        # A standalone package has its content next to the preset. The desktop
        # import layout keeps presets/ and content/ under the same directory.
        user_dir = preset.parent
        if not (user_dir / "content").is_dir() and user_dir.name == "presets":
            user_dir = user_dir.parent
        return preset, user_dir, None
    importer = args.vital_importer if fmt == "vital" else args.importer
    if importer is None:
        raise ValueError(f"{fmt} case requires " + ("--vital-importer" if fmt == "vital" else "--importer"))
    folder = root / "presets"
    folder.mkdir(parents=True, exist_ok=True)
    command = [importer, "--in", preset, "--out", folder, "--content-dir", root / "content", "--report"]
    if fmt == "serum" and args.serum_root:
        command += ["--serum-root", args.serum_root]
    log = root / "import.log"
    run(command, log)
    return folder / f"{preset.stem}.sbpreset", root, load_import_report(folder, preset.stem, log)


def drop_import_content(fmt, root, args):
    """Delete the content copy an import wrote (samples, tables) once every render of the case is done; the import
    log and the imported preset stay. A probe series otherwise keeps one copy of the source samples per case."""
    if fmt != "native" and not args.keep_content:
        shutil.rmtree(root / "content", ignore_errors=True)


def compare(case, base, out, args, default_thresholds=None, prepared=None, tier=None):
    tier = tier or args.tier
    stem = case["id"]
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]*", stem):
        raise ValueError(f"invalid case id {stem!r}")
    root = out / stem
    root.mkdir(parents=True, exist_ok=False)
    preset = ((args.preset_root or base) / case["preset"]).resolve()
    fmt = case_format(case, preset)
    sr = args.rate
    if not math.isfinite(case["duration"]) or not .1 <= case["duration"] <= 600:
        raise ValueError("duration must be from 0.1 to 600 seconds")
    frames = int(case["duration"] * sr + .5)
    if ("midi" in case) == ("notes" in case):
        raise ValueError("specify exactly one of midi and notes")
    midi = (base / case["midi"]).resolve() if "midi" in case else None
    bpm = case.get("bpm")
    if bpm is not None and (type(bpm) not in (int, float) or not math.isfinite(bpm) or bpm <= 0):
        raise ValueError("BPM must be finite and positive")
    if midi:
        notes, bpm = read_midi(midi, sr, constant_bpm=bpm,
                               allow_tempo_changes=bool(case.get("allow_tempo_changes", False)), return_bpm=True)
    else:
        notes = literal_notes(case["notes"], sr)
        bpm = bpm or 120.0
    if max(end for _, _, _, end in notes) > frames:
        raise ValueError(f"note-off beyond duration for {stem}")
    render_notes = notes
    preroll = 0
    if "lead_in" in case:
        duration, script = case["lead_in"]
        preroll = round(duration * sr)
        history = literal_notes(script, sr) if script else []
        if any(end > preroll for _, _, _, end in history):
            raise ValueError(f"{stem}: lead-in exceeds preroll duration")
        render_notes = history + [[key, velocity, start + preroll, end + preroll]
                                  for key, velocity, start, end in notes]
    render_frames = frames + preroll
    if render_frames > 600 * sr:
        raise ValueError(f"{stem}: rendered duration including preroll exceeds 600 seconds")
    note_spec = ",".join(f"{key}:{velocity}:{start / sr:.15g}:{(end - start) / sr:.15g}"
                         for key, velocity, start, end in render_notes)

    own_import = prepared is None
    if own_import:
        prepared = prepare_patch(case, preset, fmt, root, args)
    native_preset, user_dir, import_report = prepared
    if case.get("embedded_midi"):
        extracted = native_preset.parent / f"{preset.stem}.clip-1.mid"
        if not midi or not extracted.is_file() or digest(midi) != digest(extracted):
            raise ValueError(f"imported embedded MIDI differs from manifest MIDI for {stem}")

    native_path = root / "native.wav"
    row = [stem, native_preset, note_spec, render_frames / sr, native_path]
    if case.get("native_overrides"):
        row.append(case["native_overrides"])
    if any("\t" in str(field) or "\n" in str(field) for field in row):
        raise ValueError("tab/newline in render manifest field")
    native_manifest = root / "native.tsv"
    native_manifest.write_text("\t".join(map(str, row)) + "\n")
    native_cmd = [args.native, "--manifest", native_manifest, "--user-dir", user_dir, "--tier", tier,
                  "--sr", str(sr)]
    if args.compensate_latency:
        native_cmd.append("--compensate-latency")
    if bpm != 120 or "bpm" in case:
        native_cmd += ["--bpm", str(bpm)]
    if case.get("transport_playing"):
        native_cmd.append("--playing")
    run(native_cmd, root / "native.log")

    reference_path = (base / case["reference"]).resolve() if "reference" in case else root / "reference.wav"
    if "reference" not in case:
        if not args.reference_runner:
            raise ValueError("provide --reference-runner or a reference WAV for each case")
        run([args.reference_runner, "--preset", preset, "--out", reference_path, "--id", stem,
             "--notes", note_spec, "--length", str(render_frames / sr), "--timeout", "45"], root / "reference.log",
            env={**os.environ, "AB_SAMPLE_RATE": str(sr), "AB_FORMAT": fmt, "AB_BPM": str(bpm),
                 "AB_TRANSPORT_PLAYING": "1" if case.get("transport_playing") else "0"})
    reference = wav(reference_path, sr, render_frames)[preroll:]
    native = wav(native_path, sr, render_frames)[preroll:]
    scores = metrics(reference, native, sr, notes=notes)
    if case.get("phase") == "fixed":
        scores["aligned_waveform"] = aligned_waveform(reference, native, sr)
    if case.get("single_note_probe") or case.get("pitch_check"):
        if len(notes) != 1:
            raise ValueError(f"single_note_probe requires exactly one note for {stem}")
        key, _, first, end = notes[0]
        scores["pitch"] = pitch_metrics(reference[first:end], native[first:end], sr, key)
    thresholds = {**(default_thresholds or {}), **(case.get("thresholds") or {})}
    passed, failures = evaluate_thresholds(scores, thresholds)
    result = {"id": stem, "format": fmt, "preset_sha256": digest(preset), "midi_sha256": digest(midi) if midi else None,
              "reference_sha256": digest(reference_path), "native_sha256": digest(native_path),
              "sample_rate": sr, "tier": tier, "frames": frames, "notes": notes,
              "bpm": bpm, "transport_playing": bool(case.get("transport_playing")),
              "import_report": import_report, "scores": scores,
              "thresholds": thresholds, "passed": passed if thresholds else None,
              "failures": failures, "per_note": []}
    if not np.any(native):
        result["passed"] = False
        result["failures"].append("silent native audio")
    if "lead_in" in case:
        result.update(preroll_frames=preroll, render_notes=render_notes)
    if "phase" in case:
        result["reference_file"] = os.path.relpath(reference_path, root)
        result["captures"] = {name: {"features": capture_features(audio, sr),
                                     "pcm_sha256": hashlib.sha256(audio.astype("<f8", copy=False)).hexdigest()}
                              for name, audio in (("reference", reference), ("native", native))}
    for key, _, first, end in notes:
        note_scores = channel_metrics(reference[first:end], native[first:end])
        result["per_note"].append({"key": key, "start": first, "end": end, "stereo": note_scores})
    if case.get("ab"):
        gap = np.zeros((sr, 2))
        wavfile.write(root / "ab.wav", sr, np.concatenate((reference, gap, native)).astype(np.float32))
    (root / "result.json").write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")
    if own_import:
        drop_import_content(fmt, root, args)
    return result


def validate_experiment(cases, repeats, preset_base, defaults, manifest_base=None):
    if type(repeats) is not int or not 2 <= repeats <= 32:
        raise ValueError("experiment repeats must be an integer in 2..32")
    cohorts = {}
    manifest_base = manifest_base or preset_base
    for case in cases:
        if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]*", case["id"]):
            raise ValueError(f"invalid case id {case['id']!r}")
        cohort, phase = case.get("cohort"), case.get("phase")
        if cohort not in ("calibration", "holdout", "survey") or phase not in ("fixed", "stochastic"):
            raise ValueError("each experiment case needs a calibration/holdout/survey cohort and fixed/stochastic phase")
        sha = digest(preset_base / case["preset"])
        if "preset_sha256" in case and sha != case["preset_sha256"]:
            raise ValueError(f"{case['id']}: preset differs from the frozen source hash")
        if cohorts.setdefault(sha, cohort) != cohort:
            raise ValueError(f"{case['id']}: identical preset content in calibration and holdout")
        references = case.get("references")
        if "reference" in case or (references is not None and
                (not isinstance(references, list) or len(references) != repeats)):
            raise ValueError("provide one separate reference capture per take in references, or use a runner")
        if references is not None:
            files = [(manifest_base / ref).stat() for ref in references]
            if len({(stat.st_dev, stat.st_ino) for stat in files}) != repeats:
                raise ValueError(f"{case['id']}: reference paths reuse the same capture")
        thresholds = {**defaults, **case.get("thresholds", {})}
        if phase == "stochastic" and ({"max_relative_rms_percent", "max_aligned_rms_percent"} & thresholds.keys() or
                                      thresholds.get("forbid_lr_swap")):
            raise ValueError("sample-wise thresholds require fixed phase")
    if set(cohorts.values()) not in ({"calibration", "holdout"}, {"survey"}):
        raise ValueError("experiment requires independent calibration and holdout cohorts")


def ensemble_fidelity(takes, targets):
    """Gate the empirical 90th percentile of each matched take's phase-independent error."""
    values = {"spectrum": [], "envelope": [], "level": [], "side_mid": []}
    for take in takes:
        s = take["scores"]
        values["spectrum"].append(s["spectrum_db"])
        values["envelope"].append(s["envelope_db"])
        values["level"].append(s["abs_level_delta_db"])
        values["side_mid"].append(abs(s["stereo"]["side_mid_delta_db"]))
    p90 = {name: float(np.quantile(samples, .90)) for name, samples in values.items()}
    failed = [name for name in p90 if p90[name] > targets[name]]
    return {"p90_error_db": p90, "targets_db": targets, "failed_metrics": failed, "passed": not failed}


def summarize_takes(takes):
    first = takes[0]
    summary = {"id": first["id"], "cohort": first["cohort"], "phase": first["phase"],
               "tier": first["tier"], "takes": len(takes)}
    for side in ("reference", "native"):
        captures = [take["captures"][side] for take in takes]
        quantiles = {}
        for name in captures[0]["features"]:
            values = [capture["features"][name] for capture in captures]
            quantiles[name] = dict(zip(("min", "median", "max"),
                                       (v.tolist() for v in np.quantile(values, [0, .5, 1], axis=0))))
        summary[side] = {"distinct_pcm": len({c["pcm_sha256"] for c in captures}), "features": quantiles}
    names = ("spectrum_db", "envelope_db", "abs_level_delta_db", "dropout_ratio", "spurious_ratio")
    summary["median_errors"] = {k: float(np.median([r["scores"][k] for r in takes])) for k in names}
    return summary


def compare_experiment(cases, base, args, repeats, defaults, lead_ins=None, fidelity_targets=None):
    validate_experiment(cases, repeats, args.preset_root or base, defaults, base)
    if fidelity_targets is not None:
        required = {"spectrum", "envelope", "level", "side_mid"}
        if not isinstance(fidelity_targets, dict) or set(fidelity_targets) != required or any(
                type(v) not in (int, float) or not math.isfinite(v) or v < 0 for v in fidelity_targets.values()):
            raise ValueError("fidelity_targets_db needs nonnegative spectrum, envelope, level and side_mid limits")
    if lead_ins is not None:
        duration, scripts = lead_ins["duration"], lead_ins["notes"]
        if (type(duration) not in (float, int) or not math.isfinite(duration) or not 0 < duration <= 60 or
                not isinstance(scripts, list) or len(scripts) != repeats or any(not isinstance(s, str) for s in scripts)):
            raise ValueError("lead_ins needs a positive duration up to 60s and one note script per take")
    tiers = ("high", "low") if args.tier == "both" else (args.tier,)
    results, summaries = [], []
    for case in cases:
        if args.cohort and args.cohort != case["cohort"]:
            continue
        preset = ((args.preset_root or base) / case["preset"]).resolve()
        import_root = args.out.resolve() / "imports" / case["id"]
        prepared = prepare_patch(case, preset, case_format(case, preset), import_root, args)
        by_tier = {tier: [] for tier in tiers}
        for take in range(1, repeats + 1):
            entry = dict(case)
            if lead_ins is not None and case["phase"] == "stochastic":
                entry["lead_in"] = (duration, scripts[take - 1])
            if "references" in case:
                entry["reference"] = case["references"][take - 1]
            for tier in tiers:
                root = args.out.resolve() / tier / f"take-{take}"
                result = compare(entry, base, root, args, defaults, prepared, tier)
                # Reuse this exact source take for the other quality profile.
                entry.setdefault("reference", str(root / case["id"] / "reference.wav"))
                result.update(cohort=case["cohort"], phase=case["phase"], take=take)
                by_tier[tier].append(result)
                results.append(result)
        drop_import_content(case_format(case, preset), import_root, args)
        for tier, takes in by_tier.items():
            summary = summarize_takes(takes)
            if fidelity_targets is not None:
                summary["fidelity"] = ensemble_fidelity(takes, fidelity_targets)
            if case["phase"] == "fixed":
                for side in ("reference", "native"):
                    if summary[side]["distinct_pcm"] > 1:
                        for result in takes:
                            result["passed"] = False
                            result["failures"].append(f"fixed-phase {side} PCM changed between takes")
            summaries.append(summary)
            for result in takes:
                path = args.out / tier / f"take-{result['take']}" / case["id"] / "result.json"
                path.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")
    groups = []
    for tier in tiers:
        for cohort in ("calibration", "holdout", "survey"):
            group = [s for s in summaries if (s["tier"], s["cohort"]) == (tier, cohort)]
            if group:
                rows = [r for r in results if (r["tier"], r["cohort"]) == (tier, cohort)]
                groups.append({
                    "tier": tier, "cohort": cohort, "presets": len(group), "renders": len(rows),
                    "passed": sum(r["passed"] is True for r in rows),
                    "failed": sum(r["passed"] is False for r in rows),
                    "baseline_only": sum(r["passed"] is None for r in rows),
                    "fidelity_passed_cases": (sum(case["fidelity"]["passed"] for case in group)
                                               if fidelity_targets is not None else None),
                    "dropout_windows": {period: {name: sum(r["scores"]["dropout_windows"][period][name] for r in rows)
                                                 for name in ("reference_active", "missing")}
                                        for period in ("held", "released")},
                    "median_case_errors": {name: float(np.median([s["median_errors"][name] for s in group]))
                                           for name in group[0]["median_errors"]},
                })
    binaries = {"native": args.native, "importer": args.importer, "vital_importer": args.vital_importer,
                "reference_runner": args.reference_runner}
    stamps = {name: digest(Path(shutil.which(str(path)) or path)) for name, path in binaries.items() if path}
    report = {"manifest_sha256": digest(args.manifest), "executables_sha256": stamps,
              "groups": groups, "cases": summaries}
    (args.out / "ensemble.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    return results, report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--importer", type=Path, help="Serum importer, required for Serum cases")
    parser.add_argument("--native", required=True, type=Path)
    parser.add_argument("--reference-runner", type=Path, help="Local reference renderer using the common note-list CLI")
    parser.add_argument("--serum-root", type=Path)
    parser.add_argument("--cohort", choices=("calibration", "holdout", "survey"), help="Render one frozen experiment cohort")
    parser.add_argument("--preset-root", type=Path, help="Base directory for relative preset paths")
    parser.add_argument("--vital-importer", type=Path, help="External Vital import adapter (same CLI flags without --serum-root)")
    parser.add_argument("--compensate-latency", action="store_true",
                        help="Remove the latency reported by the native engine for comparison with a compensated source capture.")
    parser.add_argument("--tier", choices=("low", "medium", "high", "both"), default="high")
    parser.add_argument("--rate", type=int, default=48000, help="The reference runner/WAV must use the same rate")
    parser.add_argument("--keep-content", action="store_true",
                        help="Keep the content copy (samples, tables) of each import; by default it is deleted after the case's renders")
    args = parser.parse_args()
    base = args.manifest.resolve().parent
    try:
        manifest_data = json.loads(args.manifest.read_text())
        cases = manifest_data["cases"]
        default_thresholds = manifest_data.get("default_thresholds") or {}
        if not cases or len({case["id"] for case in cases}) != len(cases):
            raise ValueError("manifest must contain cases with distinct ids")
        if not 8000 <= args.rate <= 192000:
            raise ValueError("sample rate must be in 8000..192000 Hz")
        args.out.mkdir(parents=True, exist_ok=True)
        if any(args.out.iterdir()):
            raise ValueError(f"refusing to reuse non-empty output directory {args.out}")
        report = None
        if "repeats" in manifest_data:
            results, report = compare_experiment(cases, base, args, manifest_data["repeats"], default_thresholds,
                                                 manifest_data.get("lead_ins"), manifest_data.get("fidelity_targets_db"))
        elif args.tier == "both" or args.cohort:
            raise ValueError("--tier both and --cohort require an experiment manifest with repeats and cohorts")
        else:
            results = [compare(case, base, args.out.resolve(), args, default_thresholds) for case in cases]
        (args.out / "results.json").write_text(json.dumps(results, indent=2, allow_nan=False) + "\n")
        failed = False
        for result in results:
            m = result["scores"]
            status = {True: "PASS", False: "FAIL", None: "BASELINE"}[result["passed"]]
            if report and result["thresholds"] and set(result["thresholds"]) <= {"max_dropout_ratio", "max_spurious_ratio"}:
                status = "CONTINUITY " + status
            label = (f"{result['cohort']} {result['tier']} take {result['take']} " if "take" in result else "")
            print(f"{status} {label}{result['id']}  spectrum {m['spectrum_db']:.4f} dB  envelope {m['envelope_db']:.4f} dB  level {m['level_delta_db']:+.4f} dB")
            if result["passed"] is False:
                failed = True
                for failure in result["failures"]:
                    print(f"  threshold failed: {failure}")
        for case in report["cases"] if report else ():
            fidelity = case.get("fidelity")
            if fidelity is not None:
                status = "PASS" if fidelity["passed"] else "FAIL"
                values = "  ".join(f"{key} {value:.3f}" for key, value in fidelity["p90_error_db"].items())
                print(f"FIDELITY {status} {case['cohort']} {case['tier']} {case['id']}  p90 dB  {values}")
                failed |= not fidelity["passed"]
        if failed:
            parser.exit(1)
    except (ValueError, KeyError, TypeError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, f"preset parity: {error}\n")


if __name__ == "__main__":
    main()
