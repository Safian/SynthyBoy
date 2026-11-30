# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""FX PANEL: shared effect-panel shell, cyan title accent bar, 3-tab switcher, and shaded dropdown faces.

Composes `components/native/panel/panel.py` (flat keylines, zero large panel PNG), `components/native/button/button.py`
(`action_art` for the 112x36 sub-tabs), `components/native/selector/selector.py` (`render_dropdown_face` /
`render_dropdown_variant` for the 204x44 left choices and 176x40 rack dropdown), and `components/native/fx_dial_pill`
for the catalogue preview. All colours and geometry come from `components/colors.json` and `components/sizes.json`.
"""
import json
import math
from pathlib import Path

from components.native.button.button import action_art, semibold
from components.native.fx_dial_pill.fx_dial_pill import render_dial_pill_cell
from components.native.panel.panel import render_panel_preview
from components.native.selector.selector import (
    render_dropdown_face,
    render_dropdown_variant,
    save_png_filter0,
)
from components.style import (
    color as _color,
    rgb as _rgb,
    size as _size,
)

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

COMPONENT_DIR = Path(__file__).resolve().parent
IMG_DIR = COMPONENT_DIR / "img"

SAMPLE_KEYS = {"id", "file", "alt", "caption", "kind"}


def render_accent_bar():
    """Render the 4x32 vertical cyan title accent bar (`accent.cyan`, `fx_panel.accent_radius`)."""
    if Image is None:
        raise RuntimeError("Pillow is required for FxPanel")
    _, _, w, h = _size("fx_panel.accent_rect")
    scale = _size("sampling.standard")
    radius = _size("fx_panel.accent_radius") * scale
    img = Image.new("RGBA", (w * scale, h * scale))
    ImageDraw.Draw(img).rounded_rectangle(
        (0, 0, w * scale - 1, h * scale - 1),
        radius=radius,
        fill=_color("accent.cyan"),
    )
    return img.resize((w, h), Image.Resampling.LANCZOS)


def render_subtab_face(active):
    """Render one 112x36 sub-tab button face via `button.action_art` ('active' or 'shaded')."""
    w, h = _size("fx_panel.subtab")
    look = "active" if active else "shaded"
    colour = _color("radio.active.text" if active else "text.icon")
    return action_art(text=" ", width=w, height=h, look=look, colour=colour)


def render_choice_dropdown_face():
    """Render the 204x44 shaded dropdown face for left panel choices."""
    _, _, w, h = _size("fx_panel.choice_box")
    return render_dropdown_face(w, h, look="shaded", size="selector.dropdown.size.44")


def render_rack_dropdown_face():
    """Render the 176x40 shaded dropdown face for the panel header rack switcher."""
    _, _, w, h = _size("fx_panel.rack_rect")
    return render_dropdown_face(w, h, look="shaded", size="selector.dropdown.size.40")


def emit_skin_assets(skins_dir):
    """Write all fx_panel PNGs used by skin/defs_fx.json into `skins_dir`."""
    out = Path(skins_dir)
    out.mkdir(parents=True, exist_ok=True)
    save_png_filter0(render_accent_bar(), out / "fx_panel_accent_4x32.png")
    save_png_filter0(render_subtab_face(True), out / "fx_subtab_on_112x36.png")
    save_png_filter0(render_subtab_face(False), out / "fx_subtab_off_112x36.png")
    save_png_filter0(render_choice_dropdown_face(), out / "fx_dropdown_204x44.png")
    save_png_filter0(render_rack_dropdown_face(), out / "fx_dropdown_176x40.png")
    return {
        "accent": "fx_panel_accent_4x32.png",
        "subtab_on": "fx_subtab_on_112x36.png",
        "subtab_off": "fx_subtab_off_112x36.png",
        "choice_dropdown": "fx_dropdown_204x44.png",
        "rack_dropdown": "fx_dropdown_176x40.png",
    }


def _draw_reverb_display_mock(w, h):
    """Schematic dark inset window with decaying cyan bars for the catalogue preview only."""
    img = Image.new("RGBA", (w, h))
    pen = ImageDraw.Draw(img)
    r = _size("radius.menu")
    pen.rounded_rectangle((0, 0, w - 1, h - 1), radius=r, fill=_color("surface.control"), outline=_color("panel.border"))
    bars = 26
    pad_x, pad_y = 14, 18
    step = (w - 2 * pad_x) / bars
    bw = max(4, int(step * 0.58))
    cyan = _rgb("accent.cyan")
    for i in range(bars):
        x = round(pad_x + i * step)
        amp = (h - 2 * pad_y) * math.exp(-i * 0.12)
        y0 = round(h - pad_y - amp)
        y1 = h - pad_y
        alpha = round(235 * math.exp(-i * 0.04))
        pen.rectangle((x, y0, x + bw, y1), fill=cyan + (alpha,))
    return img


def render_header_strip_preview():
    """Render the 1264x56 panel header strip (accent bar, REVERB title, 3 tabs, MAIN rack dropdown)."""
    _, _, pw, _ = _size("fx_panel.rect")
    hh = _size("fx_panel.header_height")
    canvas = render_panel_preview((pw, hh), title=None).convert("RGBA")
    ax, ay, _, _ = _size("fx_panel.accent_rect")
    canvas.alpha_composite(render_accent_bar(), (ax, ay))
    draw = ImageDraw.Draw(canvas)
    title_font = semibold(_size("fx_panel.title_font"))
    sub_font = semibold(_size("fx_panel.subtab_font"))
    if title_font is None or sub_font is None:
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")
    tx, ty, _, th = _size("fx_panel.title_rect")
    draw.text((tx, ty + th / 2), "REVERB", font=title_font,
              fill=_color("text.value"), anchor="lm")
    sub_w, sub_h = _size("fx_panel.subtab")
    sub_y = _size("fx_panel.subtab_y")
    for i, (sx, label) in enumerate(zip(_size("fx_panel.subtab_xs"), ("MAIN", "TONE", "MOD"))):
        active = i == 0
        canvas.alpha_composite(render_subtab_face(active), (sx, sub_y))
        draw.text((sx + sub_w / 2, sub_y + sub_h / 2), label, font=sub_font,
                  fill=_color("radio.active.text" if active else "text.value"), anchor="mm")
    rx, ry, rw, rh = _size("fx_panel.rack_rect")
    canvas.alpha_composite(render_dropdown_variant(rw, rh, "MAIN"), (rx, ry))
    return canvas


def render_reverb_panel_preview():
    """Render the full 1264x452 Reverb MAIN panel preview matching reverb-target-design.webp."""
    _, _, pw, ph = _size("fx_panel.rect")
    canvas = render_panel_preview((pw, ph), title=None).convert("RGBA")
    header = render_header_strip_preview()
    canvas.alpha_composite(header, (0, 0))
    cx = _size("fx_panel.choice_x")
    cy = _size("fx_panel.choice_ys")[0]
    cw, ch = _size("fx_panel.choice_box")[2:]
    canvas.alpha_composite(render_dropdown_variant(cw, ch, "Hall", label="ALGORITHM", placement="above"), (cx, cy))
    dx, dy, dw, dh = _size("fx_panel.display_rect")
    canvas.alpha_composite(_draw_reverb_display_mock(dw, dh), (dx, dy))
    gx = _size("fx_dial_pill.grid_x")
    pitch = _size("fx_dial_pill.col_pitch")
    ry = _size("fx_dial_pill.row_ys")[0]
    dials = (
        ("Pre-Delay", "12 ms", 0.14),
        ("Decay", "2.8 s", 0.42),
        ("Damp", "45 %", 0.45),
        ("Width", "120 %", 0.72),
        ("Mix", "35 %", 0.35),
    )
    for col, (cap, val, norm) in enumerate(dials):
        canvas.alpha_composite(render_dial_pill_cell(cap, val, norm), (gx + col * pitch, ry))
    return canvas


def render_sample(sample):
    kind = sample["kind"]
    if kind == "reverb_panel":
        return render_reverb_panel_preview()
    if kind == "header_strip":
        return render_header_strip_preview()
    raise ValueError(f"unknown fx_panel sample kind: {kind!r}")


def fx_panel_samples(entry):
    if not isinstance(entry, dict) or set(entry) != {"samples"} or not entry["samples"]:
        raise ValueError("fx_panel entry needs a nonempty samples list")
    for item in entry["samples"]:
        if set(item) != SAMPLE_KEYS or item["kind"] not in ("reverb_panel", "header_strip"):
            raise ValueError(f"fx_panel sample invalid: {item!r}")
    return entry["samples"]


def catalog_sections(entry):
    samples = fx_panel_samples(entry)
    return [{"heading": "FX effektpanel váz és elemek", "images": [
        {"presentation": "sample", "file": s["file"], "alt": s["alt"], "caption": s["caption"]}
        for s in samples]}]


def write_catalog_images(directory=IMG_DIR):
    out = Path(directory)
    out.mkdir(parents=True, exist_ok=True)
    entry = json.loads((COMPONENT_DIR / "catalog.json").read_text(encoding="utf-8"))["fx_panel"]
    for sample in fx_panel_samples(entry):
        render_sample(sample).save(out / sample["file"])


__all__ = [
    "COMPONENT_DIR",
    "IMG_DIR",
    "SAMPLE_KEYS",
    "render_accent_bar",
    "render_subtab_face",
    "render_choice_dropdown_face",
    "render_rack_dropdown_face",
    "emit_skin_assets",
    "render_header_strip_preview",
    "render_reverb_panel_preview",
    "render_sample",
    "fx_panel_samples",
    "catalog_sections",
    "write_catalog_images",
]


if __name__ == "__main__":
    write_catalog_images()
