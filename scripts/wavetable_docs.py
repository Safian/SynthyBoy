#!/usr/bin/env python3
# Copyright (c) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Shared helpers to populate per-wavetable folder files (symlink, USAGE.md, KNOWLEDGE.md)."""

import os

GENERATE_SYMLINK_TARGET = os.path.join("..", "..", "..", "..", "scripts", "wavetable-generate.py")


def ensure_generate_symlink(wave_dir):
    scripts_dir = os.path.join(wave_dir, "scripts")
    os.makedirs(scripts_dir, exist_ok=True)
    link_path = os.path.join(scripts_dir, "generate.py")
    if os.path.islink(link_path):
        if os.readlink(link_path) == GENERATE_SYMLINK_TARGET:
            return
        os.unlink(link_path)
    elif os.path.exists(link_path):
        os.unlink(link_path)
    os.symlink(GENERATE_SYMLINK_TARGET, link_path)


def render_usage_md(category, slug, title):
    rel_gen = f"content-src/wavetables/{category}/{slug}/scripts/generate.py"
    return (
        f"# {title} — Usage\n\n"
        f"Render this wavetable alone to a 16-bit mono FLAC (from the repository root):\n\n"
        f"```sh\n"
        f"python3 {rel_gen} --out /tmp/{slug}.flac\n"
        f"```\n\n"
        f"Or from inside this wavetable folder:\n\n"
        f"```sh\n"
        f"python3 scripts/generate.py --out /tmp/{slug}.flac\n"
        f"```\n\n"
        f"Regenerate the `{category}` factory pack and manifest:\n\n"
        f"```sh\n"
        f"python3 scripts/gen-content-pack.py --only {category}\n"
        f"```\n\n"
        f"Validate all recipes:\n\n"
        f"```sh\n"
        f"python3 scripts/wavetable-lab.py check\n"
        f"```\n"
    )


def _describe_law(val):
    if not isinstance(val, dict) or "law" not in val:
        return None
    law = val["law"]
    if law == "const":
        return f"const({val.get('v')})"
    if law == "linear":
        return f"{val.get('from')} -> {val.get('to')}"
    if law == "curve":
        return f"{val.get('from')} -> {val.get('to')} (curve p={val.get('power')})"
    if law == "steps":
        return f"{val.get('from')} -> {val.get('to')} ({val.get('n')} steps)"
    if law == "lfo":
        return f"lfo({val.get('shape', 'sine')} {val.get('cycles', 1)}x around {val.get('center')}±{val.get('depth')})"
    if law == "keys":
        pts = val.get("points", [])
        return f"keys({len(pts)} pts, {val.get('ease', 'linear')})"
    return law


def _collect_nodes(node, out_types, out_moves):
    if not isinstance(node, dict):
        return
    ntype = node.get("type", "unknown")
    params = node.get("params", {}) or {}
    if ntype == "legacy":
        fn = params.get("fn", "?")
        out_types.append(f"legacy(`{fn}`)")
    else:
        out_types.append(f"`{ntype}`")
    for k, v in params.items():
        mv = _describe_law(v)
        if mv is not None:
            out_moves.append(f"`{ntype}.{k}`: {mv}")
    if "input" in node:
        _collect_nodes(node["input"], out_types, out_moves)
    for ch in node.get("inputs", []) or []:
        _collect_nodes(ch, out_types, out_moves)


def _practical_implication(node, recipe):
    types = []
    _collect_nodes(node, types, [])
    raw_types = [t.strip("`") for t in types]
    notes = []
    if any(t.startswith("legacy(") for t in raw_types):
        notes.append("Hand-written legacy generator; kept bit-identical to the original factory table.")
    if "formant" in raw_types:
        f0 = _find_param(node, "formant", "f0", 130)
        voice = _find_param(node, "formant", "voice", "men")
        notes.append(f"Formant peaks are tuned around `f0={f0}` Hz (`{voice}`); playing far from that pitch shifts vowel character.")
    if "partials" in raw_types or "ring" in raw_types:
        notes.append("Inharmonic partials or non-integer carrier ratios create bell/metallic beating; higher notes benefit from the post harmonic limit.")
    if "clicks" in raw_types or "burst" in raw_types or "noise" in raw_types:
        notes.append("Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.")
    if "fm" in raw_types or "pd" in raw_types or "sync" in raw_types:
        notes.append("High modulation index or sync ratio expands upper harmonics; `post.limit` caps aliasing near Nyquist.")
    if not notes:
        notes.append("Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.")
    return " ".join(notes)


def _find_param(node, target_type, key, default):
    if not isinstance(node, dict):
        return default
    if node.get("type") == target_type:
        v = (node.get("params") or {}).get(key, default)
        if not isinstance(v, dict):
            return v
    if "input" in node:
        res = _find_param(node["input"], target_type, key, None)
        if res is not None:
            return res
    for ch in node.get("inputs", []) or []:
        res = _find_param(ch, target_type, key, None)
        if res is not None:
            return res
    return default


def render_knowledge_md(category, slug, recipe):
    title = recipe.get("title", slug)
    desc = recipe.get("description", "").strip()
    frames = recipe.get("frames", 64)
    post = recipe.get("post") or {}
    limit = post.get("limit", 400)
    level = post.get("level", "rms")

    node_types, moves = [], []
    _collect_nodes(recipe.get("source", {}), node_types, moves)
    chain = " -> ".join(node_types) if node_types else "unknown"
    moves_line = "; ".join(moves) if moves else "fixed or legacy-internal scan progression"
    implication = _practical_implication(recipe.get("source", {}), recipe)

    return (
        f"# {title}\n\n"
        f"- **Pack path**: `{category}/{slug}` ({frames} frames)\n"
        f"- **Scan**: {desc}\n"
        f"- **Method**: {chain}; moving parameters: {moves_line}; post: `limit={limit}`, `level={level}`.\n"
        f"- **Practical note**: {implication}\n\n"
        f"See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.\n"
    )


def populate_wave_folder(wave_dir, category, slug, recipe, preserve_knowledge=True):
    os.makedirs(wave_dir, exist_ok=True)
    ensure_generate_symlink(wave_dir)
    usage_path = os.path.join(wave_dir, "scripts", "USAGE.md")
    with open(usage_path, "w", encoding="utf-8") as f:
        f.write(render_usage_md(category, slug, recipe.get("title", slug)))
    knowledge_path = os.path.join(wave_dir, "KNOWLEDGE.md")
    if not (preserve_knowledge and os.path.exists(knowledge_path)):
        with open(knowledge_path, "w", encoding="utf-8") as f:
            f.write(render_knowledge_md(category, slug, recipe))
