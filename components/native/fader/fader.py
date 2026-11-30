# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Shared native Calibrated Fader component, definitions, and scale math.

Conforms strictly to Auto MPC SDK Section 6.1 Slider:
- sliderType: 'TrackAndThumb'
- direction: 'Vertical'
- thumbTrackVisible: True
- thumbImage: 'mixer_fader_cap.png'
- Dynamic value label is placed strictly BENEATH the physical slider track travel,
  guaranteeing that the fader thumb never obscures the readout.
- Three Calibrated Scale Contracts:
  1. SCALE_PERCENT: 0% to 100% linear (Sources: SUB, A, B, C, NOISE), unity at 100%.
  2. SCALE_LINEAR_DB: -60 dB to +12 dB linear (Filters: F1, F2), unity at 0 dB (norm ~0.8333).
  3. SCALE_SKEW_DB: -60 dB to +6 dB with exp skew 2.5 (Bus & Master), unity at 0 dB (norm ~0.7880).
"""

import math
from pathlib import Path
from typing import Any, Dict, Optional, Sequence, Tuple, Union

try:
    from PIL import Image, ImageDraw
except ImportError:
    Image = ImageDraw = None

from components.style import (
    argb as _style_argb,
    native_color as _style_native_color,
    rgb as _style_rgb,
    size as _style_size,
)
from components.native.button.button import semibold

COMPONENT_DIR = Path(__file__).resolve().parent
IMG_DIR = COMPONENT_DIR / "img"

SCALE_PERCENT = "percent"
SCALE_LINEAR_DB = "linear_db"
SCALE_SKEW_DB = "skew_db"

FADER_CAP_ASSET = "mixer_fader_cap.png"

# Normalization & Unity reference constants
def unity_normalized(scale_mode: str) -> float:
    """Returns the normalized position (0.0 .. 1.0) of unity / 0dB."""
    if scale_mode == SCALE_PERCENT:
        return 1.0
    elif scale_mode == SCALE_LINEAR_DB:
        # 0 dB in -60 .. +12 dB range
        return (0.0 - (-60.0)) / (12.0 - (-60.0))  # 60 / 72 ≈ 0.8333
    elif scale_mode == SCALE_SKEW_DB:
        # 0 dB in -60 .. +6 dB with skew 2.5:
        # linear fraction = (0 - (-60)) / (6 - (-60)) = 60 / 66 ≈ 0.9091
        # with exp_skew 2.5: norm = 0.9091 ^ 2.5 ≈ 0.7880
        lin = 60.0 / 66.0
        return math.pow(lin, 2.5)
    return 1.0


def format_fader_value(raw: float, scale_mode: str) -> str:
    """Formats raw parameter value for display beneath fader."""
    if scale_mode == SCALE_PERCENT:
        return f"{int(round(raw))}%"
    elif scale_mode in (SCALE_LINEAR_DB, SCALE_SKEW_DB):
        if raw <= -59.5:
            return "-inf"
        if abs(raw) < 0.05:
            return "0.0 dB"
        return f"{raw:+.1f} dB"
    return f"{raw:.1f}"


def _format_param_target(param_handle: Union[int, str]) -> str:
    text = str(param_handle)
    if text.startswith("Parameter ") or "/" in text:
        return text
    return f"Parameter {text}"


def render_fader_cap(
    width: Optional[int] = None,
    height: Optional[int] = None,
) -> Any:
    """Render the bright white/silver fader thumb on the dark theme using `fader.thumb.*` tokens.

    Single rounded shape (`mixer_strip.fader.cap_radius`) with vertical light sheen
    (`fader.thumb.edge` -> `fader.thumb.fill`), crisp edge outline, and dark centre index line.
    """
    if Image is None:
        raise RuntimeError("Pillow is required for render_fader_cap")

    w = _style_size("mixer_strip.fader.cap_width") if width is None else width
    h = _style_size("mixer_strip.fader.cap_height") if height is None else height
    ss = _style_size("knob.supersample")
    radius = min(_style_size("mixer_strip.fader.cap_radius"), h / 2) * ss
    big = Image.new("RGBA", (w * ss, h * ss), (0, 0, 0, 0))
    top, bottom = _style_rgb("fader.thumb.edge"), _style_rgb("fader.thumb.fill")
    gradient = Image.new("RGBA", big.size)
    for y in range(big.height):
        u = y / max(1, big.height - 1)
        gradient.paste(tuple(round(a + (b - a) * u) for a, b in zip(top, bottom)) + (255,), (0, y, big.width, y + 1))
    mask = Image.new("L", big.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, big.width - 1, big.height - 1), radius=radius, fill=255)
    big.paste(gradient, (0, 0), mask)
    pen = ImageDraw.Draw(big)
    pen.rounded_rectangle((0, 0, big.width - 1, big.height - 1), radius=radius, outline=_style_rgb("fader.thumb.edge"),
                          width=max(1, round(_style_size("mixer_strip.fader.cap_outline") * ss)))
    inset = _style_size("mixer_strip.fader.cap_line_inset") * ss
    line = _style_size("mixer_strip.fader.cap_line") * ss
    mid = big.height / 2
    pen.rectangle((inset, mid - line / 2, big.width - inset, mid + line / 2),
                  fill=_style_rgb("fader.thumb.line") + (_style_size("mixer_strip.fader.cap_line_alpha"),))
    return big.resize((w, h), Image.Resampling.LANCZOS)


def write_fader_assets(directory: Path) -> None:
    """Writes the fader cap PNG into directory."""
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    render_fader_cap().save(directory / FADER_CAP_ASSET, format="PNG")


def build_fader_definition(
    def_name: str,
    height: int,
    scale_mode: str = SCALE_PERCENT,
) -> Dict[str, Any]:
    """Produces the SDK Composite definition for a vertical TrackAndThumb fader slider."""
    width = _style_size("mixer_strip.fader.width")
    is_source = height <= _style_size("mixer_strip.fader.height_source")
    track_h = _style_size(
        "mixer_strip.fader.track_height_source" if is_source else "mixer_strip.fader.track_height_bus"
    )
    val_token = (
        "mixer_strip.rect.slider_value_v_source" if is_source else "mixer_strip.rect.slider_value_v_bus"
    )
    value_rect = tuple(_style_size(val_token))

    clear = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}

    slider_data = {
        "version": 3,
        "sliderType": "TrackAndThumb",
        "direction": "Vertical",
        "thumbImage": FADER_CAP_ASSET,
        "thumbTrackVisible": True,
        "revealedImage": "",
        "handleName": "Data",
    }

    slider_entry = {
        "version": 2,
        "componentData": {"version": 1, "name": "Slider", "type": "Slider", "data": slider_data},
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "Yes",
            "showWhenDataModelInvalid": "Hide",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": f"0 0 {width} {track_h}",
        },
    }

    value_data = {
        "version": 1,
        "textStyle": {
            "version": 1,
            "font": {
                "version": 1,
                "name": _style_size("font.family"),
                "style": _style_size("font.style.semibold"),
                "height": float(_style_size("mixer_strip.font.value")),
            },
            "colour": _style_argb("text.value"),
            "justification": "horizontallyCentred verticallyCentred",
            "case": "Original",
        },
        "type": "Value",
        "handleName": "Data",
    }

    value_entry = {
        "version": 2,
        "componentData": {"version": 1, "name": "Value", "type": "Label", "data": value_data},
        "handle remapping": {"version": 1, "map": []},
        "bounds": {
            "version": 1,
            "acceptsHWFocus": "No",
            "showWhenDataModelInvalid": "Hide",
            "whenVisible": "Always",
            "boundsType": "Absolute",
            "bounds": f"{value_rect[0]} {value_rect[1]} {value_rect[2]} {value_rect[3]}",
        },
    }

    return {
        "version": 2,
        "actions": [],
        "backgroundData": {"version": 1, "focussed": clear.copy(), "unfocussed": clear.copy()},
        "ignoreMousePresses": True,
        "disableCoarseDataWheel": False,
        "componentsData": [slider_entry, value_entry],
    }


def create_fader_instance(
    name: str,
    def_name: str,
    rect: Tuple[int, int, int, int],
    param_handle: Union[int, str],
    gates: Sequence[str] = (),
    focus: str = "Children",
) -> Dict[str, Any]:
    """Instantiates a calibrated fader composite with handle remapping."""
    bounds = {
        "version": 2 if gates else 1,
        "acceptsHWFocus": focus,
        "showWhenDataModelInvalid": "Hide",
        "whenVisible": "Always",
        "boundsType": "Absolute",
        "bounds": "%d %d %d %d" % rect,
    }
    if gates:
        bounds["additionalInvalidatingHandles"] = list(gates)

    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": def_name, "data": {"version": 1, "handleName": "Data"}},
        "handle remapping": {
            "version": 1,
            "map": [{"key": "Data", "value": _format_param_target(param_handle)}],
        },
        "bounds": bounds,
    }


def render_fader_scale(
    draw: Any,
    x: int,
    y: int,
    width: int,
    height: int,
    scale_mode: str,
    font: Optional[Any] = None,
) -> None:
    """Draws static scale ticks and dB/percent markings beside fader track."""
    track_top = y + _style_size("mixer_strip.fader.scale_pad_top")
    track_bottom = y + height - _style_size("mixer_strip.fader.scale_pad_bottom")
    travel = track_bottom - track_top

    # Scale definition ticks
    if scale_mode == SCALE_PERCENT:
        marks = [(1.0, "100%", True), (0.75, "75", False), (0.5, "50", False), (0.25, "25", False), (0.0, "0", False)]
    elif scale_mode == SCALE_LINEAR_DB:
        marks = [(1.0, "+12", False), (60.0 / 72.0, "0", True), (48.0 / 72.0, "-12", False), (36.0 / 72.0, "-24", False), (0.0, "-60", False)]
    else:  # SCALE_SKEW_DB
        unity_n = unity_normalized(SCALE_SKEW_DB)
        marks = [(1.0, "+6", False), (unity_n, "0", True),
                 (math.pow((-12 + 60.0) / 66.0, 2.5), "-12", False),
                 (math.pow((-24 + 60.0) / 66.0, 2.5), "-24", False),
                 (0.0, "-60", False)]

    min_gap = _style_size("mixer_strip.scale.min_label_gap")
    tick_pad = _style_size("gap.field")
    tick_x1 = x + width - tick_pad
    tick_x0 = tick_x1 - _style_size("gap.column")
    placed = {}
    drawn_ys = []
    for norm, label, is_unity in sorted(marks, key=lambda item: (not item[2], -item[0])):
        ty = int(round(track_bottom - norm * travel))
        if font and label and all(abs(ty - prev) >= min_gap for prev in drawn_ys):
            placed[norm] = ty
            drawn_ys.append(ty)
    for norm, label, is_unity in marks:
        ty = int(round(track_bottom - norm * travel))
        tick_col = _style_rgb("accent.cyan") if is_unity else _style_rgb("button.border")
        draw.line([(tick_x0, ty), (tick_x1, ty)], fill=tick_col, width=2 if is_unity else 1)
        if norm in placed:
            text_col = _style_rgb("text.value") if is_unity else _style_rgb("preview.annotation")
            draw.text((tick_x0 - tick_pad, ty), label, font=font, fill=text_col, anchor="rm")


def render_catalog(output_path: Optional[Path] = None) -> Path:
    """Render the dark-theme calibrated fader catalogue image with white cap and shared stereo L/R meter."""
    if Image is None:
        raise RuntimeError("Pillow is required for render_catalog")
    from components.native.meter_block.meter_block import render_stereo_meter

    title_font = semibold(_style_size("font.body"))
    header_font = semibold(_style_size("mixer_strip.font.header"))
    value_font = semibold(_style_size("mixer_strip.font.value"))
    scale_font = semibold(_style_size("mixer_strip.font.scale"))
    if any(f is None for f in (title_font, header_font, value_font, scale_font)):
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")

    pad = _style_size("gap.column") * 2
    gap = _style_size("gap.column") * 3
    fader_h = _style_size("mixer_strip.fader.height_source")
    track_h = _style_size("mixer_strip.fader.track_height_source")
    track_w = _style_size("mixer_strip.fader.track_width")
    cap = render_fader_cap()
    meter_w = _style_size("mixer_strip.meter.width")
    scale_w = _style_size("mixer_strip.design.scale_width")
    col_w = scale_w + cap.width + _style_size("gap.column") + meter_w + pad
    header_h = _style_size("header.height")
    footer_h = _style_size("height.small")

    specs = (
        ("Source (0..100%)", SCALE_PERCENT, 0.75, 75.0, {"PeakL": 0.72, "PeakR": 0.68, "HoldL": 0.80, "HoldR": 0.76}),
        ("Filter (-60..+12 dB)", SCALE_LINEAR_DB, unity_normalized(SCALE_LINEAR_DB), 0.0, {"PeakL": 0.80, "PeakR": 0.76, "HoldL": 0.88, "HoldR": 0.84}),
        ("Bus/Master (-60..+6 dB)", SCALE_SKEW_DB, unity_normalized(SCALE_SKEW_DB), 0.0, {"PeakL": 0.86, "PeakR": 0.82, "HoldL": 0.94, "HoldR": 0.90}),
    )

    canvas_w = pad * 2 + len(specs) * col_w + (len(specs) - 1) * gap
    canvas_h = header_h + fader_h + footer_h + pad
    canvas = Image.new("RGBA", (canvas_w, canvas_h), _style_rgb("surface.canvas") + (255,))
    draw = ImageDraw.Draw(canvas)
    draw.text((pad, pad), "Calibrated Native Fader (Dark Theme · White Cap · Stereo L/R Meter)",
              font=title_font, fill=_style_rgb("text.value"), anchor="lt")

    y0 = header_h
    track_top = y0 + _style_size("mixer_strip.fader.scale_pad_top")
    track_bottom = y0 + track_h - _style_size("mixer_strip.fader.scale_pad_bottom")
    travel = track_bottom - track_top

    for idx, (label, mode, norm, raw, meter_vals) in enumerate(specs):
        x0 = pad + idx * (col_w + gap)
        draw.text((x0 + col_w / 2, y0 - _style_size("gap.column")), label,
                  font=header_font, fill=_style_rgb("text.caption"), anchor="mb")
        render_fader_scale(draw, x0, y0, scale_w, track_h, mode, font=scale_font)
        track_cx = x0 + scale_w + cap.width // 2
        draw.rounded_rectangle(
            (track_cx - track_w // 2, track_top, track_cx + track_w // 2, track_bottom),
            radius=track_w // 2, fill=_style_rgb("mod_row.track"), outline=_style_rgb("panel.border"), width=1,
        )
        thumb_y = int(round(track_bottom - norm * travel)) - cap.height // 2
        canvas.alpha_composite(cap, (track_cx - cap.width // 2, thumb_y))
        meter_x = x0 + scale_w + cap.width + _style_size("gap.column")
        canvas.alpha_composite(render_stereo_meter(travel, meter_vals), (meter_x, track_top))
        draw.text((track_cx, y0 + track_h + _style_size("gap.field")), format_fader_value(raw, mode),
                  font=value_font, fill=_style_rgb("text.value"), anchor="mt")

    target = Path(output_path) if output_path is not None else IMG_DIR / "catalog-fader.png"
    target.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(target, format="PNG")
    return target


__all__ = [
    "COMPONENT_DIR",
    "IMG_DIR",
    "SCALE_PERCENT",
    "SCALE_LINEAR_DB",
    "SCALE_SKEW_DB",
    "FADER_CAP_ASSET",
    "unity_normalized",
    "format_fader_value",
    "render_fader_cap",
    "write_fader_assets",
    "build_fader_definition",
    "create_fader_instance",
    "render_fader_scale",
    "render_catalog",
]


if __name__ == "__main__":
    render_catalog()
