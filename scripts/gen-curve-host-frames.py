#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate static host-plane curve frames, titles, and axis labels for.

Renders crisp dark-canvas frames into skin/ and inserts passive Image entries
at index 0 of the corresponding curve tabs in skin/TUI.json so curve screens
retain a clean frame, title, and axis scale even when the GPU overlay is off.
"""
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SKIN_DIR = ROOT / "skin"
COLORS_PATH = ROOT / "components" / "colors.json"
FONT_PATH = ROOT / "shell-mpc" / "overlay" / "fonts" / "TitilliumWeb-SemiBold.ttf"
TUI_PATH = SKIN_DIR / "TUI.json"


def hex_rgba(hex_str, alpha=255):
    h = hex_str.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), alpha)


def render_curve_frame(out_path, width, height, title, y_labels, x_labels, palette):
    bg = hex_rgba(palette["surface.canvas"], 255)
    border = hex_rgba(palette["panel.border"], 255)
    grid = hex_rgba(palette["panel.border"], 140)
    muted = hex_rgba(palette["text.muted"], 210)
    ann = hex_rgba(palette["preview.annotation"], 220)

    img = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    draw.rounded_rectangle([0, 0, width - 1, height - 1], radius=8, fill=bg, outline=border, width=2)

    font_title = ImageFont.truetype(str(FONT_PATH), 15)
    font_axis = ImageFont.truetype(str(FONT_PATH), 12)

    # Inner plot box
    px0, py0 = 56, 30
    px1, py1 = width - 18, height - 26
    for i in range(1, 4):
        gx = px0 + (px1 - px0) * i // 4
        draw.line([(gx, py0), (gx, py1)], fill=grid, width=1)
    for i in range(1, 4):
        gy = py0 + (py1 - py0) * i // 4
        draw.line([(px0, gy), (px1, gy)], fill=grid, width=1)
    draw.rectangle([px0, py0, px1, py1], outline=grid, width=1)

    # Title (top-left)
    draw.text((14, 7), title, font=font_title, fill=muted)

    # Y-axis labels (left margin)
    if len(y_labels) >= 2:
        for idx, lbl in enumerate(y_labels):
            ly = py0 + (py1 - py0) * idx // (len(y_labels) - 1) - 7
            draw.text((10, max(py0 - 4, min(py1 - 12, ly))), lbl, font=font_axis, fill=ann)

    # X-axis labels (bottom margin)
    if len(x_labels) >= 2:
        for idx, lbl in enumerate(x_labels):
            tw = draw.textlength(lbl, font=font_axis)
            if idx == 0:
                lx = px0
            elif idx == len(x_labels) - 1:
                lx = px1 - tw
            else:
                lx = px0 + (px1 - px0) * idx // (len(x_labels) - 1) - tw / 2
            draw.text((lx, py1 + 5), lbl, font=font_axis, fill=ann)

    img.save(out_path)


def make_image_entry(name, image_filename, rect_str):
    return {
        "version": 2,
        "componentData": {
            "version": 1,
            "name": name,
            "type": "Image",
            "data": {
                "version": 2,
                "imageType": "Regular",
                "colour": "0",
                "image": image_filename,
            },
        },
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "No",
            "showWhenDataModelInvalid": "Show",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": rect_str,
        },
    }


def main():
    palette = json.loads(COLORS_PATH.read_text(encoding="utf-8"))["colors"]

    specs = {
        "curve_host_env.png": (1264, 368, "ENVELOPE", ["100%", "50%", "0%"], ["0 ms", "TIME"], "8 68 1264 368"),
        "curve_host_lfo.png": (1264, 250, "LFO SHAPE", ["+1", "0", "-1"], ["0°", "180°", "360°"], "8 72 1264 250"),
        "curve_host_rnd.png": (1264, 344, "RANDOM LFO", ["+1", "0", "-1"], ["0°", "180°", "360°"], "8 72 1264 344"),
        "curve_host_filter.png": (1264, 334, "FILTER RESPONSE", ["+24", "0 dB", "-24", "-48"], ["20 Hz", "100", "1 kHz", "10k", "20 kHz"], "8 68 1264 334"),
        "curve_host_note.png": (856, 356, "NOTE CURVE", ["100%", "50%", "0%"], ["C-2", "C3", "G8"], "8 80 856 356"),
        "curve_host_velo.png": (856, 356, "VELOCITY CURVE", ["100%", "50%", "0%"], ["0", "64", "127"], "8 80 856 356"),
    }

    for fname, (w, h, title, yl, xl, _) in specs.items():
        render_curve_frame(SKIN_DIR / fname, w, h, title, yl, xl, palette)

    tui = json.loads(TUI_PATH.read_text(encoding="utf-8"))
    updated = 0
    for tab in tui["pageData"]["tabs"]:
        tname = tab.get("tabName", "")
        fname = None
        if tname.startswith("Env "):
            fname = "curve_host_env.png"
        elif tname.startswith("LFO "):
            fname = "curve_host_lfo.png"
        elif tname.startswith("RND "):
            fname = "curve_host_rnd.png"
        elif tname in ("Filter 1", "Filter 2"):
            fname = "curve_host_filter.png"
        elif tname == "Note":
            fname = "curve_host_note.png"
        elif tname == "Velo":
            fname = "curve_host_velo.png"
        if fname is None:
            continue

        rect_str = specs[fname][5]
        tab.pop("componentsData", None)
        cd = tab["componentDefinition"]
        comps = [c for c in cd.get("componentsData", []) if not c.get("componentData", {}).get("name", "").startswith("Host Curve Frame")]
        comps.insert(0, make_image_entry(f"Host Curve Frame {tname}", fname, rect_str))
        cd["componentsData"] = comps
        updated += 1

    TUI_PATH.write_text(json.dumps(tui, indent=1) + "\n", encoding="utf-8")
    print(f"Generated {len(specs)} host-plane curve PNGs and updated {updated} tabs in skin/TUI.json")


if __name__ == "__main__":
    main()
