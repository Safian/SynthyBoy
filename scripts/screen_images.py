# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The single canonical screenshot location; alternate fixtures are temporary exports."""
import io
import json
import os
from tempfile import NamedTemporaryFile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIRECTORY = ROOT / 'docs/screens'
CATALOG = ROOT / 'scripts/screen-catalog.json'
MPC_SCREEN_SIZE = (1280, 800)


def screen_path(name):
    names = {row['name'] for row in json.loads(CATALOG.read_text())['screens']}
    if name not in names:
        raise ValueError(f'Unknown screen: {name}')
    return DIRECTORY / f'{name}.jpg'


def export_path(path):
    """Inside the repository only the canonical current screen filenames are writable."""
    path = Path(path).resolve()
    if path.is_relative_to(ROOT):
        names = {row['name'] + '.jpg' for row in json.loads(CATALOG.read_text())['screens']}
        if path.parent != DIRECTORY or path.name not in names:
            raise ValueError('Screen exports inside the repository must use docs/screens/<screen>.jpg; '
                             'alternate states and comparisons require an external temporary --out path')
    return path


def encode_screen(image, path):
    """Encode the canonical photo before any files are replaced."""
    encoded = io.BytesIO()
    if path.suffix.lower() in ('.jpg', '.jpeg'):
        image.convert('RGB').save(encoded, format='JPEG', quality=95, subsampling=0, optimize=True)
    else:
        from PIL import Image
        file_format = Image.registered_extensions().get(path.suffix.lower())
        if file_format is None:
            raise ValueError(f'Unsupported screen export format: {path.suffix}')
        image.save(encoded, format=file_format, optimize=True)
    return encoded.getvalue()


def stamp_version(image, text):
    """A copy of the photo with `text` (the product version and the source revision of the package on the device) in the bottom right corner."""
    from PIL import ImageDraw, ImageFont

    stamped = image.convert('RGB')
    draw = ImageDraw.Draw(stamped)
    font = ImageFont.truetype(str(Path(__file__).resolve().parents[1] / 'shell-mpc/overlay/fonts/TitilliumWeb-Bold.ttf'), 13)
    left, top, right, bottom = draw.textbbox((0, 0), text, font=font)
    width, height = stamped.size
    box = (width - (right - left) - 10, height - 18, width, height)
    draw.rectangle(box, fill='#101010')
    draw.text((width - 5, height - 9), text, font=font, anchor='rm', fill='#ffc437')
    return stamped


def draw_corner_numbers(plate, markers, font):
    from PIL import ImageDraw

    draw = ImageDraw.Draw(plate)
    for number, x, y in markers:
        draw.text((x, y), str(number), font=font, anchor="mm", fill="#ffc437",
                  stroke_width=2, stroke_fill="#181300")


def atomic_write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with NamedTemporaryFile(prefix='.' + path.stem + '-', suffix='.tmp', dir=path.parent, delete=False) as output:
            temporary = Path(output.name)
            output.write(data)
        temporary.chmod(0o644)
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)
    return path


def save_screen(image, path):
    path = export_path(path)
    return atomic_write(path, encode_screen(image, path))


def require_external_output(path):
    """Fixture galleries, layer breakdowns and comparisons never live in the checkout."""
    path = Path(path).resolve()
    if path.is_relative_to(ROOT):
        raise ValueError('Fixture variants and comparisons require a temporary output directory outside the repository')
    return path
