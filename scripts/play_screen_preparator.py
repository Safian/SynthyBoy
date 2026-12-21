# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build the three numbered Play panels from the complete canonical MPC photo."""

from io import BytesIO
from pathlib import Path

from PIL import Image

from screen_images import MPC_SCREEN_SIZE, draw_corner_numbers, encode_screen


def prepare(screen, photo, font):
    """Return all panel bytes before the capture publisher writes any files."""
    with Image.open(BytesIO(photo)) as source:
        if source.size != MPC_SCREEN_SIZE:
            raise ValueError("Play panels require the complete 1280 × 800 MPC photo")
        frame = source.convert("RGB")

    controls = {number: (x, y) for number, (_, _, _, x, y) in enumerate(screen["controls"], 1) if x is not None}
    outputs = {}
    seen = set()
    for plate in screen["plates"]:
        filename = plate["file"]
        left, top, right, bottom = plate["crop"]
        if not (0 <= left < right <= frame.width and 0 <= top < bottom <= frame.height):
            raise ValueError(f"Play panel {filename}: crop is outside the complete photo")
        if filename in outputs:
            raise ValueError(f"Play panel {filename}: duplicate image")

        markers = []
        for number, dx, dy in plate["marker_offsets"]:
            if number in seen or number not in controls:
                raise ValueError(f"Play panel {filename}: invalid or repeated control {number}")
            target_x, target_y = controls[number]
            if not (left <= target_x < right and top <= target_y < bottom):
                raise ValueError(f"Play panel {filename}: control {number} is outside the crop")
            x, y = target_x + dx, target_y + dy
            if not (left <= x < right and top <= y < bottom):
                raise ValueError(f"Play panel {filename}: marker {number} is outside the crop")
            markers.append((number, x - left, y - top))
            seen.add(number)

        panel = frame.crop((left, top, right, bottom))
        draw_corner_numbers(panel, markers, font)
        outputs[filename] = encode_screen(panel, Path(filename))
    if missing := sorted(controls.keys() - seen):
        raise ValueError(f"Play panels: missing markers for controls {missing}")
    return outputs
