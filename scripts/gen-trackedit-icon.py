#!/usr/bin/env python3
# SynthyBoy - generates skin/browser_images/trackedit.png (64x64) for MPC OS 3.11+ Main Mode TRACK EDIT button.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
COLORS_PATH = ROOT / "components" / "colors.json"
OUT_PATH = ROOT / "skin" / "browser_images" / "trackedit.png"


def hex_rgb(value: str):
    value = value.lstrip("#")
    return tuple(int(value[i : i + 2], 16) for i in (0, 2, 4))


def lerp_rgb(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def lerp_stops(stops, t):
    t = max(0.0, min(1.0, t))
    scaled = t * (len(stops) - 1)
    idx = min(int(scaled), len(stops) - 2)
    return lerp_rgb(stops[idx], stops[idx + 1], scaled - idx)


def render_icon(size: int = 64, scale: int = 4) -> Image.Image:
    tokens = json.loads(COLORS_PATH.read_text(encoding="utf-8"))["colors"]
    bg_rgb = hex_rgb(tokens["surface.canvas"])
    panel_rgb = hex_rgb(tokens["theme.neon.panel0"])
    cyan = hex_rgb(tokens["theme.neon.flow.0"])
    blue = hex_rgb(tokens["theme.neon.flow.1"])
    violet = hex_rgb(tokens["theme.neon.flow.2"])
    magenta = hex_rgb(tokens["theme.neon.flow.3"])
    white = hex_rgb(tokens["text.white"])

    s = size * scale
    cx = cy = (s - 1) / 2.0
    outer_r = s * 0.468
    inner_r = s * 0.438

    yy, xx = np.mgrid[0:s, 0:s].astype(np.float32)
    dx = xx - cx
    dy = yy - cy
    dist = np.sqrt(dx * dx + dy * dy)

    # Anti-aliased circular mask.
    outer_alpha = np.clip(outer_r + 0.75 - dist, 0.0, 1.0)
    inner_alpha = np.clip(inner_r + 0.75 - dist, 0.0, 1.0)

    # Background radial gradient inside the medallion.
    norm_r = np.clip(dist / inner_r, 0.0, 1.0)
    inner = np.zeros((s, s, 4), dtype=np.float32)
    for c in range(3):
        inner[..., c] = panel_rgb[c] * (1.0 - norm_r * 0.65) + bg_rgb[c] * (norm_r * 0.65)
    inner[..., 3] = 255.0

    # Gradient rim around the medallion (cyan -> blue -> violet -> magenta).
    t_x = np.clip((xx - (cx - outer_r)) / (2.0 * outer_r), 0.0, 1.0)
    rim_rgb = np.zeros((s, s, 3), dtype=np.float32)
    for x in range(s):
        col = lerp_stops([cyan, blue, violet, magenta], float(t_x[0, x]))
        rim_rgb[:, x, 0] = col[0]
        rim_rgb[:, x, 1] = col[1]
        rim_rgb[:, x, 2] = col[2]

    canvas = np.zeros((s, s, 4), dtype=np.float32)
    # Dark edge outside inner_r blended with subtle rim tint.
    rim_strength = 0.72
    rim_mix = np.zeros((s, s, 3), dtype=np.float32)
    for c in range(3):
        rim_mix[..., c] = bg_rgb[c] * (1.0 - rim_strength) + rim_rgb[..., c] * rim_strength

    edge_blend = np.clip((dist - (inner_r - 0.5)) / 1.5, 0.0, 1.0)[..., None]
    rgb = inner[..., :3] * (1.0 - edge_blend) + rim_mix * edge_blend
    canvas[..., :3] = np.clip(rgb, 0.0, 255.0)
    canvas[..., 3] = outer_alpha * 255.0

    base = Image.fromarray(canvas.astype(np.uint8), "RGBA")

    # Draw three overlapping modulated synth waves clipped to the medallion interior.
    wave_layer = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    glow_layer = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    wd = ImageDraw.Draw(wave_layer)
    gd = ImageDraw.Draw(glow_layer)

    def draw_wave(amp_ratio, freq, phase, color, width_px, glow_alpha):
        pts = []
        n_pts = s
        for i in range(n_pts):
            u = i / float(n_pts - 1)
            x = cx - inner_r + u * (2.0 * inner_r)
            env = math.sin(math.pi * u) ** 1.35
            y = cy + math.sin(u * math.tau * freq + phase) * (inner_r * amp_ratio) * env
            pts.append((x, y))
        gd.line(pts, fill=(color[0], color[1], color[2], glow_alpha), width=width_px * 3, joint="curve")
        wd.line(pts, fill=(color[0], color[1], color[2], 245), width=width_px, joint="curve")

    draw_wave(0.36, 2.2, 0.35, cyan, int(round(1.6 * scale)), 115)
    draw_wave(0.50, 2.8, 1.45, violet, int(round(1.7 * scale)), 115)
    draw_wave(0.62, 3.4, 2.40, magenta, int(round(1.9 * scale)), 135)

    # Fine white highlight along the primary wave peak.
    glow_layer = glow_layer.filter(ImageFilter.GaussianBlur(radius=2.6 * scale))
    waves = Image.alpha_composite(glow_layer, wave_layer)

    # Clip waves cleanly inside inner circle.
    clip_mask = Image.fromarray((inner_alpha * 255.0).astype(np.uint8), "L")
    empty = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    base = Image.composite(Image.alpha_composite(base, waves), base, clip_mask)

    # Subtle white right-pointing arrow cue (SDK browser-images.md: 64x64 circle + white arrow right).
    arrow_layer = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    ad = ImageDraw.Draw(arrow_layer)
    ax0 = s * 0.56
    ax1 = s * 0.77
    ay_mid = s * 0.50
    ay_half = s * 0.145
    halo_pad = 2.0 * scale
    halo_pts = [
        (ax0 - halo_pad * 0.65, ay_mid - ay_half - halo_pad * 0.75),
        (ax1 + halo_pad * 0.95, ay_mid),
        (ax0 - halo_pad * 0.65, ay_mid + ay_half + halo_pad * 0.75),
    ]
    ad.polygon(halo_pts, fill=(bg_rgb[0], bg_rgb[1], bg_rgb[2], 195))
    arrow_pts = [
        (ax0, ay_mid - ay_half),
        (ax1, ay_mid),
        (ax0, ay_mid + ay_half),
    ]
    ad.polygon(arrow_pts, fill=(white[0], white[1], white[2], 245))
    base = Image.composite(Image.alpha_composite(base, arrow_layer), base, clip_mask)

    # Final subtle rim ring crisp pass on top of clipped waves.
    rim_top = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim_top)
    pad = (s - outer_r * 2.0) / 2.0
    rd.ellipse((pad, pad, s - 1 - pad, s - 1 - pad), outline=(cyan[0], cyan[1], cyan[2], 80), width=int(round(0.9 * scale)))
    out = Image.alpha_composite(empty, Image.alpha_composite(base, rim_top))
    out = out.resize((size, size), Image.Resampling.LANCZOS)
    return out


def main():
    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    img = render_icon(64, 4)
    img.save(OUT_PATH, "PNG")
    print(f"wrote {OUT_PATH} ({img.size[0]}x{img.size[1]} {img.mode})")


if __name__ == "__main__":
    main()
