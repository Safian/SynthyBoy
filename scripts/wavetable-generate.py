#!/usr/bin/env python3
# Copyright (c) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Generate a single factory wavetable FLAC from its wave folder's recipe.json.

Invoked via the per-wave relative symlink:
  content-src/wavetables/<Category>/<slug>/scripts/generate.py --out FILE
"""

import argparse
import json
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import flac_enc  # noqa: E402
import numpy as np  # noqa: E402
import wavetable_lib as wl  # noqa: E402

SR = 44100
N = wl.N


def main(argv=None):
    ap = argparse.ArgumentParser(description="Render a single wavetable recipe to a 16-bit mono FLAC file.")
    ap.add_argument("--out", required=True, metavar="FILE", help="Output FLAC file path")
    args = ap.parse_args(argv)

    # Resolve symlink location (not realpath) to find the wave folder's recipe.json
    invoked_dir = os.path.dirname(os.path.abspath(sys.argv[0]))
    wave_dir = os.path.dirname(invoked_dir)
    slug = os.path.basename(wave_dir)
    recipe_path = os.path.join(wave_dir, "recipe.json")

    if not os.path.isfile(recipe_path):
        sys.exit(f"recipe not found: {recipe_path}")

    with open(recipe_path, "r", encoding="utf-8") as f:
        raw = json.load(f)

    r, errors, _warnings = wl.clean_recipe(raw)
    if errors or r is None:
        sys.exit("recipe errors:\n  " + "\n  ".join(errors))

    data = wl.table_samples(r, slug)
    assert len(data) % N == 0 and 1 <= len(data) // N <= 256, slug
    pcm = np.clip(np.rint(np.asarray(data, dtype=np.float64) * 32767.0), -32768, 32767).astype(np.int16)
    flac_bytes = flac_enc.encode_flac(pcm, sample_rate=SR, block_size=N)

    out_path = os.path.abspath(args.out)
    out_dir = os.path.dirname(out_path)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(flac_bytes)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
