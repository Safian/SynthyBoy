# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""FX DIAL PILL & TOGGLE PILL: 76 px rotary dial + centred caption + rounded value pill, and 112x44 toggle pill.

Composes `components/native/level/level.py` (`render_dial_frame`) for the 76 px unipolar/bipolar knob and
`components/native/button/button.py` (`action_art`) for the toggle pill faces. All colours and geometry come from
`components/colors.json` and `components/sizes.json` (`fx_dial_pill.*`).
"""
import json
from pathlib import Path

from components.native.button.button import action_art, semibold
from components.native.level.level import render_dial_frame
from components.native.selector.selector import save_png_filter0
from components.style import (
    color as _color,
    rgba as _rgba,
    size as _size,
)

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

COMPONENT_DIR = Path(__file__).resolve().parent
IMG_DIR = COMPONENT_DIR / "img"

SAMPLE_KEYS = {"id", "file", "alt", "caption", "kind"}


def render_value_pill():
    """Render the 112x36 rounded value pill (`field.surface` fill, `field.border` border, `radius.field` corners)."""
    if Image is None:
        raise RuntimeError("Pillow is required for FxDialPill")
    w, h = _size("fx_dial_pill.pill")
    scale = _size("sampling.standard")
    radius = _size("fx_dial_pill.pill_radius") * scale
    border = _size("fx_dial_pill.pill_border") * scale
    sw, sh = w * scale, h * scale
    img = Image.new("RGBA", (sw, sh))
    pen = ImageDraw.Draw(img)
    pen.rounded_rectangle(
        (0, 0, sw - 1, sh - 1),
        radius=radius,
        fill=_color("field.surface"),
        outline=_color("field.border"),
        width=border,
    )
    return img.resize((w, h), Image.Resampling.LANCZOS)


def render_toggle_face(on):
    """Render the 112x44 toggle pill face from the shared `button.action_art` recipe ('active' or 'shaded')."""
    w, h = _size("fx_dial_pill.toggle")
    look = "active" if on else "shaded"
    colour = _color("radio.active.text" if on else "text.icon")
    return action_art(text=" ", width=w, height=h, look=look, colour=colour)


def emit_skin_assets(skins_dir):
    """Write the fx_dial_pill / fxTogglePill PNGs used by skin/defs_fx.json into `skins_dir`."""
    out = Path(skins_dir)
    out.mkdir(parents=True, exist_ok=True)
    save_png_filter0(render_value_pill(), out / "fx_value_pill_112x36.png")
    save_png_filter0(render_toggle_face(True), out / "fx_toggle_on_112x44.png")
    save_png_filter0(render_toggle_face(False), out / "fx_toggle_off_112x44.png")
    return {
        "pill": "fx_value_pill_112x36.png",
        "toggle_on": "fx_toggle_on_112x44.png",
        "toggle_off": "fx_toggle_off_112x44.png",
    }


def render_dial_pill_cell(caption, value_text, norm_value, *, bipolar=False):
    """Render one 136x164 dial-pill cell for catalogue previews."""
    cw, ch = _size("fx_dial_pill.cell")
    diameter = _size("fx_dial_pill.knob_diameter")
    kx, ky, _, _ = _size("fx_dial_pill.knob_rect")
    cx, cy, c_w, c_h = _size("fx_dial_pill.caption_rect")
    px, py, _, _ = _size("fx_dial_pill.pill_rect")
    vx, vy, vw, vh = _size("fx_dial_pill.value_rect")
    canvas = Image.new("RGBA", (cw, ch))
    canvas.alpha_composite(render_dial_frame(diameter, norm_value, bipolar=bipolar), (kx, ky))
    canvas.alpha_composite(render_value_pill(), (px, py))
    draw = ImageDraw.Draw(canvas)
    cap_font = semibold(_size("fx_dial_pill.caption_font"))
    val_font = semibold(_size("fx_dial_pill.value_font"))
    if cap_font is None or val_font is None:
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")
    draw.text((cx + c_w / 2, cy + c_h / 2), caption, font=cap_font, fill=_color("text.caption"), anchor="mm")
    draw.text((vx + vw / 2, vy + vh / 2), value_text, font=val_font, fill=_color("text.value"), anchor="mm")
    return canvas


def render_toggle_pill_cell(caption, value_text, on):
    """Render one 136x164 toggle-pill cell for catalogue previews."""
    cw, ch = _size("fx_dial_pill.cell")
    tx, ty, tw, th = _size("fx_dial_pill.toggle_rect")
    cx, cy, c_w, c_h = _size("fx_dial_pill.toggle_caption_rect")
    canvas = Image.new("RGBA", (cw, ch))
    canvas.alpha_composite(render_toggle_face(on), (tx, ty))
    draw = ImageDraw.Draw(canvas)
    cap_font = semibold(_size("fx_dial_pill.caption_font"))
    val_font = semibold(_size("fx_dial_pill.toggle_font"))
    if cap_font is None or val_font is None:
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")
    draw.text((cx + c_w / 2, cy + c_h / 2), caption, font=cap_font, fill=_color("text.caption"), anchor="mm")
    text_colour = _color("radio.active.text" if on else "text.value")
    draw.text((tx + tw / 2, ty + th / 2), value_text, font=val_font, fill=text_colour, anchor="mm")
    return canvas


def render_reverb_row_preview():
    """Render the 5 Reverb MAIN dials matching reverb-target-design.webp."""
    dials = (
        ("Pre-Delay", "12 ms", 0.14, False),
        ("Decay", "2.8 s", 0.42, False),
        ("Damp", "45 %", 0.45, False),
        ("Width", "120 %", 0.72, False),
        ("Mix", "35 %", 0.35, False),
    )
    cw, ch = _size("fx_dial_pill.cell")
    gap = _size("fx_dial_pill.col_pitch") - cw
    pad = 12
    w = pad * 2 + len(dials) * cw + (len(dials) - 1) * gap
    canvas = Image.new("RGBA", (w, ch + pad * 2), _rgba("surface.panel"))
    for i, (cap, val, norm, bip) in enumerate(dials):
        canvas.alpha_composite(render_dial_pill_cell(cap, val, norm, bipolar=bip), (pad + i * (cw + gap), pad))
    return canvas


def render_variants_preview():
    """Render Unipolar, Bipolar, Toggle ON, and Toggle OFF cells side by side."""
    cells = (
        render_dial_pill_cell("MIX", "35 %", 0.35, bipolar=False),
        render_dial_pill_cell("LEVEL", "+2.4 dB", 0.65, bipolar=True),
        render_toggle_pill_cell("FORCE ON", "ON", True),
        render_toggle_pill_cell("MONO IN", "OFF", False),
    )
    cw, ch = _size("fx_dial_pill.cell")
    gap, pad = 12, 12
    canvas = Image.new("RGBA", (pad * 2 + len(cells) * cw + (len(cells) - 1) * gap, ch + pad * 2), _rgba("surface.panel"))
    for i, cell in enumerate(cells):
        canvas.alpha_composite(cell, (pad + i * (cw + gap), pad))
    return canvas


def render_sample(sample):
    kind = sample["kind"]
    if kind == "reverb_row":
        return render_reverb_row_preview()
    if kind == "variants":
        return render_variants_preview()
    raise ValueError(f"unknown fx_dial_pill sample kind: {kind!r}")


def fx_dial_pill_samples(entry):
    if not isinstance(entry, dict) or set(entry) != {"samples"} or not entry["samples"]:
        raise ValueError("fx_dial_pill entry needs a nonempty samples list")
    for item in entry["samples"]:
        if set(item) != SAMPLE_KEYS or item["kind"] not in ("reverb_row", "variants"):
            raise ValueError(f"fx_dial_pill sample invalid: {item!r}")
    return entry["samples"]


def catalog_sections(entry):
    samples = fx_dial_pill_samples(entry)
    return [{"heading": "Forgatógomb érték-kapszulával és kapcsolóval", "images": [
        {"presentation": "sample", "file": s["file"], "alt": s["alt"], "caption": s["caption"]}
        for s in samples]}]


def write_catalog_images(directory=IMG_DIR):
    out = Path(directory)
    out.mkdir(parents=True, exist_ok=True)
    entry = json.loads((COMPONENT_DIR / "catalog.json").read_text(encoding="utf-8"))["fx_dial_pill"]
    for sample in fx_dial_pill_samples(entry):
        render_sample(sample).save(out / sample["file"])


__all__ = [
    "COMPONENT_DIR",
    "IMG_DIR",
    "SAMPLE_KEYS",
    "render_value_pill",
    "render_toggle_face",
    "emit_skin_assets",
    "render_dial_pill_cell",
    "render_toggle_pill_cell",
    "render_reverb_row_preview",
    "render_variants_preview",
    "render_sample",
    "fx_dial_pill_samples",
    "catalog_sections",
    "write_catalog_images",
]


if __name__ == "__main__":
    write_catalog_images()
