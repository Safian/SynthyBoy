#!/usr/bin/env python3
# SynthyBoy - factory content generator: wavetables, samples, instruments and impulse responses, synthesised from nothing (CC0-1.0, no third-party material).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
#   gen-content-pack.py [--out-root content] [--check] [--list] [--only <category>]...
#
# Writes two content packs (docs/ARCHITECTURE.md section 5) below the output root:
#   factory-wavetables/   pack com.safian.synthyboy.factory-wavetables, kind "wavetables": <Category>/<slug>.flac (the tables of the six categories Analog, Digital, Spectral, Vocal, Metallic, Noise; 16 bit
#                 mono FLAC, block size 2048, 2048 samples per frame, up to 256 frames: what core/engine/osc/content_set.cpp reads via parseWavetableWav: N * 2048 samples is a table of N frames;
#                 ContentStore also reconstructs canonical 44-byte WAV bytes when a preset asks for <slug>.wav). Every table is a RECIPE
#                 (script/src/wavetables/<Category>/<slug>/recipe.json, scripts/wavetable_lib.py); the manifest lists "category" and "title" per file. Add-on packs: script/src/addons/<dir>/ -> content-addons/<dir>/.
#   factory-samples/      synthesis source in script/src/factory_samples.py. The pack com.safian.synthyboy.factory-samples, kind "samples": samples/*.wav (12 one-shots, loops and textures, 44.1 kHz, peak -1 dBFS, a 'smpl' chunk with the
#                 root note and the loop where there is one), instruments/<name>/<name>.sfz + instruments/<name>/samples/*.wav (3 key-mapped instruments for the Multisample
#                 type), impulses/*.wav (3 stereo impulse responses for Convolve, each under 1.5 s)
# plus a contentpack.json in each (the format of tools/contentpack/contentpack.py: SHA-256 and size of every file).
#
# Deterministic: every random number comes from numpy's PCG64 generator with a fixed seed per file, the files are written in a fixed order and nothing depends on the clock. The bytes are
# reproducible with the same numpy; --check writes nothing and exits 1 when the files below the output root differ from what this script makes (the tolerance of a different numpy
# release is one least-significant bit of the 16 bit samples, which --check reports as a difference: regenerate then). Only numpy and the standard library.
#
# How a preset refers to the files (core/include/synthyboy/content_state.h): content.wavetables / samples / impulses / instruments entries with the pack id, the
# file path inside the pack and the SHA-256 of the file. The MPC package (scripts/build-mpc.sh) installs the packs as Content/packs/<pack id>/ next to Content/presets, where
# UserContentStore finds them. A missing file is skipped on load: a wavetable falls back to the built-in saw, Sample / Granular / Spectral / Multisample oscillators and Convolve are
# silent / absent.

import argparse
from functools import lru_cache
import hashlib
from itertools import combinations
import json
import math
import os
from pathlib import Path
import re
import sys

import numpy as np


HERE = os.path.dirname(os.path.realpath(__file__))
REPO_ROOT = os.path.dirname(HERE)
SOURCE_ROOT = os.path.join(HERE, "src")
sys.path[:0] = [SOURCE_ROOT, os.path.join(REPO_ROOT, "scripts")]
import flac_enc  # noqa: E402
import wavetable_lib as wl  # noqa: E402
from content_audio import SR, formant_gain, smooth_step, vowel_formants, vowel_mix  # noqa: E402
from content_audio import wav_bytes as wav_bytes  # noqa: E402 - exported for wavetable-lab.py
from factory_samples import samples_files  # noqa: E402

N = 2048  # samples per wavetable frame
PACKS = {
    "factory-wavetables": {"id": "com.safian.synthyboy.factory-wavetables", "name": "Factory Wavetables", "kind": "wavetables",
                   "version": "0.1.0", "description": "(set from the recipes by factory_wavetable_meta)"},
    "factory-samples": {"id": "com.safian.synthyboy.factory-samples", "name": "Factory Samples", "kind": "samples",
                "description": "12 synthesised samples, 3 key-mapped instruments and 3 impulse responses made by scripts/gen-content-pack.py under CC0-1.0; 44.1 kHz, 16 bit."},
}
VERSION = "0.1.0"


# ----------------------------------------------------------------------------------------------------------------------------------- wavetables
def frame_from_harmonics(amps, phases=None):
    """One 2048 sample cycle from harmonic amplitudes amps[k-1] (k = 1 ..), phases in radians (sine phase), DC removed."""
    spec = np.zeros(N // 2 + 1, dtype=np.complex128)
    k = np.arange(1, len(amps) + 1)
    ph = np.zeros(len(amps)) if phases is None else np.asarray(phases)
    spec[k] = np.asarray(amps) * (N / 2.0) * np.exp(1j * (ph - np.pi / 2))
    return np.fft.irfft(spec, N)


def finish_frame(x, limit=600):
    """Band limit (no energy above harmonic `limit`), no DC, peak 0.9."""
    s = np.fft.rfft(x)
    s[0] = 0
    s[limit + 1:] = 0
    y = np.fft.irfft(s, N)
    m = np.max(np.abs(y))
    return y * (0.9 / m) if m > 1e-12 else y


def table_formant_sweep(name):
    frames = []
    seq = ["a", "e", "i", "o", "u"]
    n = 64
    for i in range(n):
        pos = i / (n - 1) * (len(seq) - 1)
        s = min(int(pos), len(seq) - 2)
        t = smooth_step(pos - s)
        fm = vowel_mix(seq[s], seq[s + 1], t)
        # the formants are in Hz for a voice at 220 Hz (A3): harmonic k stands at 220 k Hz (the cycle is the pitch the vowel was made for: the best range of the table is A2 .. A4)
        k = np.arange(1, 200)
        f = 220.0 * k
        amps = formant_gain(f, fm) / k ** 0.85
        frames.append(finish_frame(frame_from_harmonics(amps)))
    return np.concatenate(frames)


def table_choir_shift(name):
    """The same vowel A, O, U set through a male, a female and a child's vocal tract (formants x 1, x 1.18, x 1.4) and back: a choir whose singers change."""
    frames = []
    n = 48
    for i in range(n):
        u = i / (n - 1)
        shift = 1.0 + 0.4 * (1 - abs(2 * u - 1))
        v = ["a", "o", "u"][min(int(u * 3), 2)]
        k = np.arange(1, 400)
        amps = formant_gain(130.0 * k, vowel_formants(v, shift)) / k ** 0.95
        # a little second voice a hair off: odd harmonics only, 10 % level (the beat of a section)
        amps = amps * (1.0 + 0.1 * np.where(k % 2 == 1, 1.0, -1.0))
        frames.append(finish_frame(frame_from_harmonics(amps)))
    return np.concatenate(frames)


def table_overtone_throat(name):
    """Overtone singing: a narrow resonance that walks up the harmonic series from the 4th to the 20th partial and back, the drone under it fixed."""
    frames = []
    n = 64
    k = np.arange(1, 200)
    for i in range(n):
        c = 4 + 16 * (0.5 - 0.5 * math.cos(2 * math.pi * i / n))
        amps = 1.0 / k ** 1.3 + 3.2 * np.exp(-0.5 * ((k - c) / 0.55) ** 2) / np.sqrt(c)
        frames.append(finish_frame(frame_from_harmonics(amps)))
    return np.concatenate(frames)


def pulse_frame(width, limit=700):
    k = np.arange(1, limit + 1)
    amps = 2.0 * np.abs(np.sin(np.pi * k * width)) / (np.pi * k)
    ph = np.where(np.sin(np.pi * k * width) >= 0, 0.0, np.pi) + np.pi * k * width - np.pi / 2
    return frame_from_harmonics(amps, ph)


def table_pwm_stack(name):
    """Three pulse waves stacked, their widths walking apart: 50 % centre, the outer two from 50 % to 6 % and from 50 % to 94 % ... the sound of a PWM unison in one table."""
    frames = []
    n = 64
    for i in range(n):
        u = i / (n - 1)
        w1, w2, w3 = 0.5 - 0.44 * u, 0.5, 0.5 + 0.43 * u * 0.9
        x = pulse_frame(w1) + 0.8 * np.roll(pulse_frame(w2 * 0.6 + 0.2), 97) + pulse_frame(w3)
        frames.append(finish_frame(x))
    return np.concatenate(frames)


def table_pwm_saw_blend(name):
    """A pulse whose width sweeps 50 % -> 4 % while a saw fades in under it: the width-modulated saw of string machines."""
    frames = []
    n = 64
    k = np.arange(1, 700)
    for i in range(n):
        u = i / (n - 1)
        saw = frame_from_harmonics(1.0 / k, np.full(len(k), 0.0))
        x = (1 - 0.7 * u) * pulse_frame(0.5 - 0.46 * u) + 0.7 * u * saw
        frames.append(finish_frame(x))
    return np.concatenate(frames)


def table_pwm_dual_phase(name):
    """Two saws of opposite direction, the second one a variable distance behind: their sum is a pulse, their difference a thin comb. Frames 0 .. 63: the distance 8 % -> 50 % -> 8 %."""
    frames = []
    n = 64
    k = np.arange(1, 700)
    saw = 1.0 / k
    for i in range(n):
        d = 0.08 + 0.42 * (0.5 - 0.5 * math.cos(2 * math.pi * i / n))
        ph = -2 * np.pi * k * d
        a = frame_from_harmonics(saw, np.zeros(len(k)))
        b = frame_from_harmonics(saw, ph)
        frames.append(finish_frame(a - b + 0.15 * a))
    return np.concatenate(frames)


def table_bell_strike(name):
    """Additive bell: the partials of a struck bar, harmonic here (a cycle is harmonic): a hum, a prime, a tierce and a nominal-like cluster; the high ones fade as the frames go on."""
    frames = []
    n = 64
    partials = [(1, 1.0), (2, 0.8), (3, 0.62), (4, 0.7), (5, 0.35), (6, 0.5), (7, 0.2), (8, 0.28), (9, 0.16), (10, 0.22), (12, 0.14), (13, 0.09), (16, 0.12), (19, 0.07), (24, 0.06)]
    for i in range(n):
        u = i / (n - 1)
        amps = np.zeros(32)
        for h, a in partials:
            amps[h - 1] = a * math.exp(-u * (0.15 + 0.35 * h))
        amps[0] += 0.3 * u
        frames.append(finish_frame(frame_from_harmonics(amps, np.array([0.7 * h * h for h in range(1, 33)]))))
    return np.concatenate(frames)


def table_glass_harmonica(name):
    """Glass harmonica: a sparse set of partials that opens one by one (1, 3, 5, 7 ...) and closes again, each in its own phase so that the cycle keeps a soft shape."""
    frames = []
    n = 48
    for i in range(n):
        u = i / (n - 1)
        amps = np.zeros(40)
        for j, h in enumerate((1, 2, 3, 5, 7, 9, 11, 14, 17, 21)):
            on = smooth_step((u * 1.6 - j * 0.1) / 0.3) * (1.0 - 0.75 * smooth_step((u - 0.7) * 3 - j * 0.1))
            amps[h - 1] = on / h ** 0.7
        amps[0] = max(amps[0], 0.2)
        frames.append(finish_frame(frame_from_harmonics(amps, np.arange(1, 41) * 0.9)))
    return np.concatenate(frames)


def table_fm_index_sweep(name):
    """2:1 FM, the index from 0 to 9: sine -> brass -> metal."""
    frames = []
    n = 64
    t = np.arange(N) / N * 2 * np.pi
    for i in range(n):
        idx = 9.0 * (i / (n - 1)) ** 1.4
        frames.append(finish_frame(np.sin(t + idx * np.sin(2 * t))))
    return np.concatenate(frames)


def table_fm_ratio_ladder(name):
    """Modulator ratios 1, 2, 3, 4, 5, 6, 7, 8 (eight frames each, the index rising in each step 1 -> 5): the character jumps at every step and sweeps inside it."""
    frames = []
    t = np.arange(N) / N * 2 * np.pi
    for r in range(1, 9):
        for j in range(8):
            idx = 1.0 + 4.0 * j / 7
            frames.append(finish_frame(np.sin(t + idx * np.sin(r * t))))
    return np.concatenate(frames)


def table_fm_feedback(name):
    """One operator with feedback, beta 0 -> 1.9: sine -> saw -> noisy saw (the Yamaha way to a sawtooth)."""
    frames = []
    n = 64
    for i in range(n):
        beta = 1.9 * (i / (n - 1))
        y = 0.0
        out = np.zeros(N)
        for rep in range(4):   # the steady state: a few cycles of the recursion, the last one is stored
            for j in range(N):
                y = math.sin(2 * math.pi * j / N + beta * y)
                out[j] = y
        frames.append(finish_frame(out))
    return np.concatenate(frames)


def table_organ_drawbars(name):
    """Sixteen registrations of a tonewheel organ. The cycle holds the 16' fundamental: the drawbars 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' are the harmonics 1 3 2 4 6 8 10 12 16, so
    the written pitch sounds an octave above the table's: transpose the oscillator by +12."""
    regs = ["888000000", "888800000", "008800000", "800000008", "808000008", "006800000", "888888888", "000008880", "000800000",
            "008000800", "868000000", "588800000", "888600000", "008888000", "008080008", "800800000"]
    harm = (1, 3, 2, 4, 6, 8, 10, 12, 16)
    frames = []
    for reg in regs:
        amps = np.zeros(16)
        for d, h in zip(reg, harm):
            amps[h - 1] += (10 ** (-(8 - int(d)) * 3.0 / 20.0)) if int(d) > 0 else 0.0
        frames.append(finish_frame(frame_from_harmonics(amps)))
    out = []
    for i in range(len(frames) - 1):         # two interpolated frames between registrations: 16 -> 31 frames
        out += [frames[i], finish_frame(0.5 * frames[i] + 0.5 * frames[i + 1])]
    out.append(frames[-1])
    return np.concatenate(out)


def table_metal_comb(name):
    """A comb that sweeps through a saw's spectrum: the harmonics are multiplied by 0.5 + 0.5 cos(2 pi k / s) with the spacing s from 3 to 16 harmonics: ringing metal."""
    frames = []
    n = 64
    k = np.arange(1, 400)
    for i in range(n):
        s = 3.0 + 13.0 * i / (n - 1)
        amps = (1.0 / k ** 0.8) * (0.08 + 0.92 * (0.5 + 0.5 * np.cos(2 * np.pi * k / s)) ** 2)
        frames.append(finish_frame(frame_from_harmonics(amps, 0.37 * k * k)))
    return np.concatenate(frames)


def table_ring_ladder(name):
    """Ring modulation of two sines, the second at the integer ratios 2, 3 .. 17 (4 frames each, the depth rising inside a step)."""
    frames = []
    t = np.arange(N) / N * 2 * np.pi
    for r in range(2, 18):
        for j in range(4):
            d = 0.4 + 0.6 * j / 3
            frames.append(finish_frame((1 - d) * np.sin(t) + d * np.sin(t) * np.sin(r * t + 0.4)))
    return np.concatenate(frames)


def table_sine_fold(name):
    """A sine through a wave folder, the gain from 0.4 to 14: sine -> triangle -> dense folded metal."""
    frames = []
    n = 64
    t = np.arange(N) / N * 2 * np.pi
    for i in range(n):
        g = 0.4 + 13.6 * (i / (n - 1)) ** 1.6
        frames.append(finish_frame(np.sin(g * np.sin(t))))
    return np.concatenate(frames)


def table_harmonic_sieve(name):
    """A saw with only every n-th harmonic kept (n = 1 .. 16, two frames each, the others at 1 %): the octaves, the fifths, the ghost chords of a saw."""
    frames = []
    k = np.arange(1, 300)
    for step in range(1, 17):
        for j in range(2):
            keep = (k % step == 0)
            fade = 0.012 + (1 - 0.012) * keep
            if j == 1:
                fade = np.where(keep, 1.0, 0.012) * (0.8 + 0.2 * np.cos(k * 0.7))
            frames.append(finish_frame(frame_from_harmonics(fade / k ** 0.9)))
    return np.concatenate(frames)


def table_shape_collection(name):
    """Sixteen single cycles one after the other (a stepped table, read with the frame position): sine, triangle, saw down / up, square, pulse 25 %, pulse 12 %, half rectified sine, full rectified,
    staircase, sine squared, sine cubed, sine + 3rd, sine + 5th, parabola, bat wing."""
    t = np.arange(N) / N
    s = np.sin(2 * np.pi * t)
    shapes = [s, 2 * np.abs(2 * t - 1) - 1, 1 - 2 * t, 2 * t - 1, np.sign(s + 1e-9), np.where(t < 0.25, 1.0, -1.0), np.where(t < 0.125, 1.0, -1.0), np.maximum(s, 0) * 2 - 0.6,
              np.abs(s) * 2 - 1, np.floor(t * 8) / 3.5 - 1, s * np.abs(s), s ** 3, s + 0.5 * np.sin(6 * np.pi * t), s + 0.4 * np.sin(10 * np.pi * t + 1), 1 - 8 * (t - 0.5) ** 2 * 2, np.abs(np.sin(np.pi * t * 2)) ** 0.5 * np.sign(s)]
    # a band limit of 120 harmonics keeps the hard edges from aliasing at the top of the keyboard
    return np.concatenate([finish_frame(x, limit=120) for x in shapes])


LEGACY_TABLES = {   # the first 16 tables, hand written: their recipes (script/src/wavetables/*/*/recipe.json) are `legacy` nodes naming a function here, so the files stay byte for byte what they were
    "formant_sweep_aeiou": table_formant_sweep, "choir_singers_shift": table_choir_shift, "overtone_throat_sweep": table_overtone_throat,
    "pwm_triple_stack": table_pwm_stack, "pwm_saw_blend": table_pwm_saw_blend, "pwm_dual_phase": table_pwm_dual_phase,
    "additive_bell_strike": table_bell_strike, "additive_glass_harmonica": table_glass_harmonica,
    "fm_index_sweep": table_fm_index_sweep, "fm_ratio_ladder": table_fm_ratio_ladder, "fm_feedback_saw": table_fm_feedback,
    "organ_drawbars_16": table_organ_drawbars, "metal_comb_sweep": table_metal_comb, "ring_mod_ladder": table_ring_ladder,
    "sine_fold_sweep": table_sine_fold, "harmonic_sieve": table_harmonic_sieve,
}


# ------------------------------------------------------------------------------------------------------------------------------------- the packs
# A wavetable is a RECIPE (JSON, format "synthyboy-wavetable-recipe/1", scripts/wavetable_lib.py): script/src/wavetables/<Category>/<slug>/recipe.json for the factory pack, and
# script/src/addons/<dir>/pack.json + <Category>/<slug>.json for every add-on pack (written to content-addons/<dir>/ with its own contentpack.json). The file of a recipe is
# <Category>/<slug>.flac in its pack; the manifest lists "category" and "title" of every wavetable. Adding a table = adding a recipe file. The category folders are the six of wavetable_lib.CATEGORIES.
RECIPES_ROOT = os.path.join(SOURCE_ROOT, "wavetables")
ADDON_RECIPES = os.path.join(SOURCE_ROOT, "addons")


def recipe_paths(root, *, factory=False):
    """Yield the category, slug and path for each recipe in this pack."""
    if not os.path.isdir(root):
        return
    for cat in sorted(os.listdir(root)):
        directory = os.path.join(root, cat)
        if not os.path.isdir(directory):
            continue
        if cat not in wl.CATEGORIES:
            sys.exit(f"{directory}: not a category folder ({', '.join(wl.CATEGORIES)})")
        for name in sorted(os.listdir(directory)):
            path = os.path.join(directory, name)
            if factory and os.path.isdir(path):
                recipe = os.path.join(path, "recipe.json")
                if not os.path.isfile(recipe):
                    sys.exit(f"missing factory wavetable recipe: {recipe}")
                yield cat, name, recipe
            elif not factory and name.endswith(".json") and os.path.isfile(path):
                yield cat, name[:-5], path


def load_recipes(root, *, factory=False):
    """Load and validate every recipe in a pack."""
    out, bad = [], []
    for cat, slug, path in recipe_paths(root, factory=factory):
        with open(path, encoding="utf-8") as f:
            recipe, errors, _warnings = wl.clean_recipe(json.load(f))
        if recipe is not None and recipe["category"] != cat:
            errors.append(f"category {recipe['category']!r} differs from the folder {cat}")
        if errors:
            bad.extend(f"{cat}/{slug}: {error}" for error in errors)
        else:
            out.append({"category": cat, "slug": slug, "recipe": recipe})
    if bad:
        sys.exit("recipe errors:\n  " + "\n  ".join(bad))
    return out


@lru_cache(maxsize=1)
def stack_criteria():
    header = (Path(REPO_ROOT) / "shell-mpc/ui/display.h").read_text(encoding="utf-8")
    probes = re.search(r"kStackProbeFrames = ([0-9]+);", header)
    threshold = re.search(r"kStackMeanSquareThreshold = ([0-9.]+);", header)
    if not probes or not threshold:
        raise ValueError("could not read STACK criteria from shell-mpc/ui/display.h")
    return int(probes[1]), float(threshold[1])


class StackFramesTooSimilar(ValueError):
    """A factory table has insufficient variation for STACK."""


def wavetable_pcm(data, label, *, factory=False):
    if len(data) % N or not 1 <= len(data) // N <= 256 or not np.all(np.isfinite(data)):
        raise ValueError(f"{label}: invalid wavetable samples")
    pcm = np.clip(np.rint(np.asarray(data, dtype=np.float64) * 32767.0), -32768, 32767).astype(np.int16)
    if factory:
        # Check the shipped PCM at neutral settings. The live display applies its own
        # oscillator processing before testing the same fixed positions.
        count, threshold = stack_criteria()
        frames = pcm.reshape(-1, N).astype(np.float64) / 32768.0
        frames -= frames.mean(axis=1, keepdims=True)
        pos = np.linspace(0, len(frames) - 1, count)
        lo = pos.astype(int)
        blend = (pos - lo)[:, None]
        probes = frames[lo] * (1 - blend) + frames[np.minimum(lo + 1, len(frames) - 1)] * blend
        if not any(np.mean((a - b) ** 2) > threshold for a, b in combinations(probes, 2)):
            raise StackFramesTooSimilar(f"{label}: factory wavetable has no sufficiently different STACK frames")
    return pcm


def render_entry(e, *, factory=False):
    data = wl.table_samples(e["recipe"], e["slug"])
    pcm = wavetable_pcm(data, f"{e['category']}/{e['slug']}", factory=factory)
    return flac_enc.encode_flac(pcm, sample_rate=SR, block_size=N)


def wavetable_files(entries, only, disk_dir, *, factory=False):
    """Return packaged bytes, metadata and the paths rebuilt or omitted by this run."""
    files, meta, selected = {}, {}, set()
    existing_manifest = Path(disk_dir) / "contentpack.json"
    previous_paths = None
    if only and existing_manifest.is_file():
        manifest = json.loads(existing_manifest.read_text(encoding="utf-8"))
        previous_paths = {entry["path"] for entry in manifest["files"]}
    for e in entries:
        path = f"{e['category']}/{e['slug']}.flac"
        if only and e["category"] not in only:
            if previous_paths is not None and path not in previous_paths:
                continue
            with open(os.path.join(disk_dir, path), "rb") as f:
                files[path] = f.read()
        else:
            selected.add(path)
            try:
                files[path] = render_entry(e, factory=factory)
            except StackFramesTooSimilar as error:
                print(f"Skipping {error}", file=sys.stderr)
                continue
        meta[path] = (e["category"], e["recipe"]["title"])
    return files, meta, selected


def unlisted_files(directory, files, selected):
    for folder, _, filenames in os.walk(directory):
        for name in filenames:
            if name == ".DS_Store":
                continue
            path = Path(folder) / name
            relative = path.relative_to(directory).as_posix()
            if relative not in files and (selected is None or relative in selected):
                yield path


def manifest_text(meta, files, extra=None):
    entries = []
    for p in sorted(files):
        e = {"path": p}
        if extra and p in extra:
            e["category"], e["title"] = extra[p]
        e["sha256"] = hashlib.sha256(files[p]).hexdigest()
        e["size"] = len(files[p])
        entries.append(e)
    doc = {"schemaVersion": 1, "id": meta["id"], "name": meta["name"], "version": meta.get("version", VERSION), "license": "CC0-1.0", "attribution": "Safian Szabolcs", "kind": meta["kind"],
           "requires_plugin": ">=0.1.0", "description": meta["description"], "files": entries}
    return json.dumps(doc, indent=2, ensure_ascii=False) + "\n"   # byte for byte what tools/contentpack/contentpack.py manifest writes


def factory_wavetable_meta(meta):
    cats = sorted({category for category, _ in meta.values()}, key=wl.CATEGORIES.index)
    m = dict(PACKS["factory-wavetables"])
    m["description"] = (f"{len(meta)} wavetables in {len(cats)} categories ({', '.join(cats)}) made by script/gen-content-pack.py from the recipes in script/src/wavetables under CC0-1.0; "
                        "2048 samples per frame, up to 256 frames.")
    return m


def addon_packs():
    """[(dir name, meta, recipe entries)] of script/src/addons/*/pack.json."""
    out = []
    if os.path.isdir(ADDON_RECIPES):
        for d in sorted(os.listdir(ADDON_RECIPES)):
            pj = os.path.join(ADDON_RECIPES, d, "pack.json")
            if os.path.isfile(pj):
                with open(pj, "r", encoding="utf-8") as f:
                    meta = json.load(f)
                meta = {"id": meta["id"], "name": meta["name"], "kind": "wavetables", "version": meta.get("version", "0.1.0"), "description": meta.get("description", "")}
                out.append((d, meta, load_recipes(os.path.join(ADDON_RECIPES, d))))
    return out


def _flac_frames(b):
    if len(b) >= 42 and b[:4] == b"fLaC":
        total_samples = int.from_bytes(b[18:26], "big") & 0xFFFFFFFFF
        return total_samples // N
    return (len(b) - 44) // (N * 2)


def print_catalogue(entries, files):
    print(f"{'category':9s} {'file':32s} {'frames':>6s} {'bytes':>8s}  title")
    for e in entries:
        path = f"{e['category']}/{e['slug']}.flac"
        if path not in files:
            continue
        b = files[path]
        print(f"{e['category']:9s} {e['slug']:32s} {_flac_frames(b):6d} {len(b):8d}  {e['recipe']['title']}")
    print(f"{len(files)} wavetables, {sum(len(b) for b in files.values())} bytes")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-root", default=os.path.join(REPO_ROOT, "content"))
    ap.add_argument("--addons-root", default=os.path.join(REPO_ROOT, "content-addons"))
    ap.add_argument("--check", action="store_true", help="write nothing; exit 1 when a file differs from what the recipes make")
    ap.add_argument("--list", action="store_true", help="print the wavetable catalogue (category, file, frames, bytes, title)")
    ap.add_argument("--addon", action="append", help="process only this add-on pack (a folder name below script/src/addons); the factory packs are left alone (repeatable)")
    ap.add_argument("--only", action="append", choices=wl.CATEGORIES, help="regenerate (or check) only this wavetable category; samples are left alone (repeatable)")
    a = ap.parse_args()
    root = os.path.abspath(a.out_root)
    entries = load_recipes(RECIPES_ROOT, factory=True)
    targets = []      # (directory, {relative path: bytes}, selected paths or None)
    wt_dir = os.path.join(root, "factory-wavetables")
    files, meta, selected = wavetable_files(entries, a.only, wt_dir, factory=True) if not a.addon else ({}, {}, set())
    if a.list:
        print_catalogue(entries, files)
        for d, m, ents in addon_packs():
            f2, _, _ = wavetable_files(ents, None, "")
            print(f"\nadd-on pack {m['id']} ({d})")
            print_catalogue(ents, f2)
        return 0
    sel = selected | {"contentpack.json"}
    pack_meta = factory_wavetable_meta(meta)
    if not a.addon:
        targets.append((wt_dir, dict(files, **{"contentpack.json": manifest_text(pack_meta, files, meta).encode("utf-8")}), sel if a.only else None))
    if not a.only:
        if not a.addon:
            sm = samples_files()
            targets.append((os.path.join(root, "factory-samples"), dict(sm, **{"contentpack.json": manifest_text(PACKS["factory-samples"], sm).encode("utf-8")}), None))
        for d, m, ents in addon_packs():
            if a.addon and d not in a.addon:
                continue
            f2, m2, _ = wavetable_files(ents, None, "")
            targets.append((os.path.join(os.path.abspath(a.addons_root), d), dict(f2, **{"contentpack.json": manifest_text(m, f2, m2).encode("utf-8")}), None))
    total = sum(len(b) for _, fs, _ in targets for b in fs.values())
    nfiles = sum(len(fs) for _, fs, _ in targets)
    if a.check:
        bad = []
        for d, fs, selpaths in targets:
            for rel, b in fs.items():
                if selpaths is not None and rel not in selpaths:
                    continue
                path = os.path.join(d, rel)
                if not os.path.isfile(path):
                    bad.append(os.path.relpath(path, os.path.dirname(root)))
                    continue
                disk_bytes = open(path, "rb").read()
                if disk_bytes != b:
                    bad.append(os.path.relpath(path, os.path.dirname(root)))
                    continue
                if rel.endswith(".flac"):
                    try:
                        flac_enc.decode_flac(disk_bytes)
                    except Exception as exc:
                        bad.append(f"{os.path.relpath(path, os.path.dirname(root))} (FLAC check failed: {exc})")
            for path in unlisted_files(d, fs, selpaths):
                bad.append(os.path.relpath(path, os.path.dirname(root)) + " (not generated)")
        if bad:
            print("content differs from the generator:", *sorted(bad), sep="\n  ")
            return 1
        print(f"content pack up to date ({nfiles} files, {total} bytes)")
        return 0
    for d, fs, selpaths in targets:
        for rel, b in fs.items():
            if selpaths is not None and rel not in selpaths:
                continue
            path = os.path.join(d, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(b)
        for path in unlisted_files(d, fs, selpaths):
            path.unlink()
    print(f"wrote {nfiles} files, {total} bytes below {root}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ValueError as error:
        sys.exit(str(error))
