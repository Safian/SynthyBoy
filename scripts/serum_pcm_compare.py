#!/usr/bin/env python3
# SynthyBoy - bit-exact stereo WAV comparison utility for the Serum Init renderer.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compare two stereo float32 WAVs without gain adjustment, alignment or tolerance."""
import argparse
import json

import numpy as np
from scipy.io import wavfile


def compare_pcm(reference, native):
    """Count stereo frames with unequal PCM bits, including the sign of zero."""
    rate_ref, sig_ref = wavfile.read(str(reference))
    rate_nat, sig_nat = wavfile.read(str(native))

    if rate_ref != rate_nat:
        raise ValueError(
            f"Sample rate mismatch: {rate_ref} vs {rate_nat}"
        )

    if sig_ref.dtype != np.float32 or sig_nat.dtype != np.float32:
        raise ValueError(
            f"Expected float32 WAV, got {sig_ref.dtype} / {sig_nat.dtype}"
        )

    if sig_ref.ndim != 2 or sig_ref.shape[1] != 2:
        raise ValueError(
            f"Expected stereo (2-D, 2 channels), got shape {sig_ref.shape}"
        )
    if sig_nat.shape != sig_ref.shape:
        raise ValueError(
            f"Shape mismatch: {sig_ref.shape} vs {sig_nat.shape}"
        )

    if not np.all(np.isfinite(sig_ref)) or not np.all(np.isfinite(sig_nat)):
        raise ValueError("Nonfinite samples detected in one or both files")

    frames = int(sig_ref.shape[0])

    if frames == 0:
        return {
            "frames": 0,
            "different_frames": 0,
            "first_frame": None,
            "peak_error": 0.0,
        }

    # Widened subtraction to float64 for accurate peak error.
    diff = sig_ref.astype(np.float64) - sig_nat.astype(np.float64)
    peak_error = float(np.max(np.abs(diff)))

    # Bit-exact comparison via view as uint32 (preserves signed zero).
    ref_bits = sig_ref.view(np.uint32)
    nat_bits = sig_nat.view(np.uint32)
    differs = np.any(ref_bits != nat_bits, axis=1)
    different_frames = int(np.count_nonzero(differs))
    first_frame = int(np.argmax(differs)) if different_frames else None

    return {
        "frames": frames,
        "different_frames": different_frames,
        "first_frame": first_frame,
        "peak_error": peak_error,
    }


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("reference", help="Path to the reference WAV file")
    parser.add_argument("native", help="Path to the native WAV file")
    args = parser.parse_args()

    result = compare_pcm(args.reference, args.native)
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
