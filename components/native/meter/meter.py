# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Shared MPC Meter artwork and data model component.

Also carries the integrated metering block built on the native Meter:
- Independent native L/R peak meters (segmented SDK images); no RMS alias
- Floating Peak Hold indicator (peakHoldSize and peakHoldColour)
- Calibrated audio dBFS scale markings (-60, -24, -12, -6, 0 dBFS)
- Honest CLIP state: only if an actual engine clip readout is available and calibrated;
  never invents clip latch or red flags from fader gain position.
"""
import struct
import zlib
from typing import Any, Dict, List, Optional, Sequence, Tuple, Union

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

METER_ASSETS = ("mixer_meter_idle.png", "mixer_meter_peak.png")


def meter_data(direction="Up", hold=True, assets=METER_ASSETS):
    return {
        "version": 3,
        "direction": direction,
        "invert": False,
        "inactiveImage": assets[0],
        "peakImage": assets[1],
        "rmsImage": "",
        "peakHandle": "Peak",
        "rmsHandle": "",
        "peakHoldHandle": "Hold" if hold else "",
        "peakHoldSize": _style_size('meter.peak_hold.height'),
        "peakHoldColour": _style_argb("text.icon"),
    }


def labelled_horizontal_meter(bar_rect, value_rect):
    from components.native.button.button import entry
    from components.native.level.level import value_label
    from components.native.selector.selector import passive_layer

    bar = entry("Meter", "Meter", meter_data("Right", hold=False), bar_rect, focus="No")
    return passive_layer([bar, value_label("value", value_rect)])


def write_meter_assets(directory):
    from pathlib import Path
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    for filename, colour in zip(METER_ASSETS, (_style_rgb("meter.idle"), _style_rgb("meter.peak"))):
        width, height = _style_size('meter.width'), _style_size('meter.height')
        rows = (b"\0" + bytes(colour) * width) * height
        png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        (directory / filename).write_bytes(png + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def stereo_meter_images(height, clip=False):
    """SDK Meter full-size images. Peak reveals these pixels; this is not a filmstrip.

    -60..0 dBFS, green below -6, amber -6..-1, red only -1..0. No RMS is supplied.
    """
    from PIL import Image, ImageDraw
    width = _style_size('meter.stereo.channel_width')
    if clip:
        return (Image.new('RGBA', (width, height), _style_rgb('meter.idle')),
                Image.new('RGBA', (width, height), _style_rgb('accent.red')))
    idle = Image.new('RGBA', (width, height), _style_rgb('surface.control'))
    peak = idle.copy()
    off, on = ImageDraw.Draw(idle), ImageDraw.Draw(peak)
    segment = _style_size('meter.stereo.segment_height')
    gap = _style_size('meter.stereo.segment_gap')
    for bottom in range(height - 1, -1, -(segment + gap)):
        top = bottom - segment + 1
        if top < 0:
            break
        db = -60.0 + 60.0 * (height - 1 - (top + bottom) / 2) / max(1, height - 1)
        colour = 'accent.red' if db >= -1.0 else 'meter.warning' if db >= -6.0 else 'meter.peak'
        off.rectangle((0, top, width - 1, bottom), fill=_style_rgb('meter.idle'))
        on.rectangle((0, top, width - 1, bottom), fill=_style_rgb(colour))
    return idle, peak


def stereo_meter_assets(height):
    return (f'mixer_meter_{height}_idle.png', f'mixer_meter_{height}_peak.png')


def write_stereo_meter_assets(directory, height):
    from pathlib import Path
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    cap = _style_size('meter.stereo.clip_height')
    signal_height = height - cap - _style_size('meter.stereo.clip_gap')
    for filename, image in zip(stereo_meter_assets(signal_height), stereo_meter_images(signal_height)):
        image.save(directory / filename)
    for filename, image in zip(('mixer_meter_clip_idle.png', 'mixer_meter_clip_peak.png'), stereo_meter_images(cap, clip=True)):
        image.save(directory / filename)


def write_peak_scale(directory, size, filename="master_peak_scale.png"):
    """Static scale furniture owned by the native meter component."""
    from pathlib import Path
    from PIL import Image, ImageDraw
    from components.native.button.button import semibold
    from components.style import color

    geometry = _style_size("master.meter.scale")
    image = Image.new("RGB", tuple(size), color("button.surface"))
    pen = ImageDraw.Draw(image)
    font = semibold(geometry["font"])
    if font is None:
        raise FileNotFoundError("Shared Titillium Web SemiBold font file not found")
    target_dir = Path(directory)
    target_dir.mkdir(parents=True, exist_ok=True)
    for caption, y in geometry["captions"]:
        pen.text((geometry["caption_x"], y), caption, fill=color("master.meter.scale.text"), font=font, anchor="mm")
    for channel, x in geometry["channels"]:
        pen.text((x, geometry["channel_y"]), channel, fill=color("text.icon"), font=font, anchor="mm")
    image.save(Path(directory) / filename)


TYPE_METER_BLOCK_SOURCE = "mixerMeterBlockSource"
TYPE_METER_BLOCK_BUS = "mixerMeterBlockBus"


def dbfs_to_normalized(db: float) -> float:
    """Maps dBFS onto [0, 1] matching OwnEngine::writeReadout (1 + db / 60 for -60..0 dBFS)."""
    return max(0.0, min(1.0, 1.0 + float(db) / 60.0))


def calibrated_dbfs_marks() -> List[Tuple[float, str, bool]]:
    """Returns calibrated engine-matched meter tick marks (norm, label, is_zero)."""
    return [
        (dbfs_to_normalized(0.0), "0", True),
        (dbfs_to_normalized(-6.0), "-6", False),
        (dbfs_to_normalized(-12.0), "-12", False),
        (dbfs_to_normalized(-24.0), "-24", False),
        (dbfs_to_normalized(-48.0), "-48", False),
        (dbfs_to_normalized(-60.0), "-60", False),
    ]


def build_meter_block_definition(
    def_name: str,
    width: Optional[int] = None,
    height: Optional[int] = None,
    hold: bool = True,
    with_clip: bool = True,
    *,
    stereo_rects=None,
    scale_image="",
) -> Dict[str, Any]:
    """Build the mono Peak/Hold block or the Mixer's calibrated stereo block with clip."""
    w = _style_size("mixer_strip.meter.width") if width is None else width
    h = _style_size("mixer_strip.fader.height_source") if height is None else height
    clear = {"version": 1, "colour": _style_native_color("transparent"), "image": ""}
    components = []

    def add_meter(name, rect, assets, peak, peak_hold=""):
        data = meter_data(direction="Up", hold=bool(peak_hold), assets=assets)
        data.update(peakHandle=peak, peakHoldHandle=peak_hold)
        components.append({
            "version": 2,
            "componentData": {"version": 1, "name": name, "type": "Meter", "data": data},
            "handle remapping": {"version": 1, "map": [{"key": key, "value": key} for key in (peak, peak_hold) if key]},
            "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Hide",
                       "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(rect)},
        })

    if stereo_rects is not None:
        if with_clip or len(stereo_rects) != 2:
            raise ValueError("A scaled stereo meter requires two channel slots and a separate clip control")
        clear["image"] = scale_image
        for channel, rect in zip(("L", "R"), stereo_rects):
            add_meter("Meter " + channel, rect, stereo_meter_assets(rect[3]), "Peak" + channel, "Hold" + channel if hold else "")
    elif with_clip:
        channel_w = _style_size("meter.stereo.channel_width")
        gap = _style_size("meter.stereo.channel_gap")
        clip_h = _style_size("meter.stereo.clip_height")
        meter_y = clip_h + _style_size("meter.stereo.clip_gap")
        signal_h = h - meter_y
        for channel, x in (("L", 0), ("R", channel_w + gap)):
            add_meter("Meter " + channel, (x, meter_y, channel_w, signal_h), stereo_meter_assets(signal_h),
                      "Peak" + channel, "Hold" + channel if hold else "")
            add_meter("Clip " + channel, (x, 0, channel_w, clip_h),
                      ("mixer_meter_clip_idle.png", "mixer_meter_clip_peak.png"), "Clip" + channel)
    else:
        add_meter("Meter", (0, 0, w, h), METER_ASSETS, "Peak", "Hold" if hold else "")
    return {"version": 2, "actions": [],
            "backgroundData": {"version": 1, "focussed": clear.copy(), "unfocussed": clear.copy()},
            "ignoreMousePresses": True, "disableCoarseDataWheel": False, "componentsData": components}


def create_meter_block_instance(
    name: str,
    def_name: str,
    rect: Tuple[int, int, int, int],
    peak_handle: Union[int, str],
    hold_handle: Optional[Union[int, str]],
    clip_handle: Optional[Union[int, str]] = None,
    gates: Sequence[str] = (),
    focus: str = "No",
    *,
    peak_right_handle: Optional[Union[int, str]] = None,
    hold_right_handle: Optional[Union[int, str]] = None,
    clip_right_handle: Optional[Union[int, str]] = None,
) -> Dict[str, Any]:
    """Instantiates a native MeterBlock with remapped Peak/Hold handles."""
    if peak_right_handle is None:
        if any(handle is not None for handle in (clip_handle, clip_right_handle, hold_right_handle)):
            raise ValueError("Stereo clip/hold bindings require a right peak readout")
        values = {"Peak": peak_handle, "Hold": hold_handle}
    else:
        values = {"PeakL": peak_handle, "PeakR": peak_right_handle,
                  "HoldL": hold_handle, "HoldR": hold_right_handle,
                  "ClipL": clip_handle, "ClipR": clip_right_handle}
    remaps = [{"key": key, "value": f"Parameter {value}" if isinstance(value, int) else str(value)}
              for key, value in values.items() if value is not None]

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
        "handle remapping": {"version": 1, "map": remaps},
        "bounds": bounds,
    }


def render_meter_scale(
    draw: Any,
    x: int,
    y: int,
    width: int,
    height: int,
    font: Optional[Any] = None,
) -> None:
    """Draws engine-calibrated dBFS ticks and labels beside meter track."""
    pad = _style_size("mixer_strip.meter.scale_pad")
    for norm, label, is_zero in calibrated_dbfs_marks():
        my = int(round(y + height - pad - norm * (height - 2 * pad)))
        col = _style_rgb("accent.red") if is_zero else _style_rgb("button.border")
        draw.line([(x, my), (x + width - 1, my)], fill=col, width=1)
        if font and label:
            tcol = _style_rgb("text.value") if is_zero else _style_rgb("preview.annotation")
            draw.text((x + width + 2, my), label, font=font, fill=tcol, anchor="lm")


def render_stereo_meter(height, values):
    """Offline composition of the same full-size SDK Meter images and read-only fields."""
    if Image is None:
        raise RuntimeError("Pillow is required for Meter")
    width = _style_size('mixer_strip.meter.width')
    channel_w = _style_size('meter.stereo.channel_width')
    gap = _style_size('meter.stereo.channel_gap')
    clip_h = _style_size('meter.stereo.clip_height')
    offset_y = clip_h + _style_size('meter.stereo.clip_gap')
    signal_h = height - offset_y
    out = Image.new('RGBA', (width, height), _style_rgb('surface.control'))
    for channel, x in (('L', 0), ('R', channel_w + gap)):
        off, on = stereo_meter_images(signal_h)
        peak = max(0.0, min(1.0, float(values.get('Peak' + channel, 0))))
        hold = max(0.0, min(1.0, float(values.get('Hold' + channel, 0))))
        visible = round(peak * signal_h)
        if visible: off.paste(on.crop((0, signal_h - visible, channel_w, signal_h)), (0, signal_h - visible))
        d = ImageDraw.Draw(off)
        if hold > 0:
            line_y = max(0, min(signal_h - 1, round((1.0 - hold) * signal_h)))
            d.rectangle((0, line_y, channel_w - 1, min(signal_h - 1, line_y + _style_size('meter.peak_hold.height') - 1)), fill=_style_rgb('text.icon'))
        out.alpha_composite(off, (x, offset_y))
        clip = float(values.get('Clip' + channel, 0)) > 0
        out.alpha_composite(stereo_meter_images(clip_h, clip=True)[int(clip)], (x, 0))
    return out


def render_catalog(output_dir=None):
    """Write meter assets, stereo strips, and catalog-active.png into meter/img/."""
    if Image is None:
        raise RuntimeError("Pillow is required for Meter")
    from pathlib import Path
    out = Path(output_dir) if output_dir is not None else Path(__file__).resolve().parent / "img"
    out.mkdir(parents=True, exist_ok=True)
    write_meter_assets(out)
    for height in (_style_size("mixer_strip.fader.height_source"), _style_size("mixer_strip.fader.height_bus")):
        write_stereo_meter_assets(out, height)
    with Image.open(out / "mixer_meter_idle.png") as idle, Image.open(out / "mixer_meter_peak.png") as peak:
        card = idle.convert("RGBA")
        start = card.height // 2
        card.paste(peak.crop((0, start, card.width, card.height)), (0, start))
    card.save(out / "catalog-active.png")
    return out / "catalog-active.png"


__all__ = [
    "TYPE_METER_BLOCK_SOURCE",
    "TYPE_METER_BLOCK_BUS",
    "METER_ASSETS",
    "dbfs_to_normalized",
    "calibrated_dbfs_marks",
    "build_meter_block_definition",
    "create_meter_block_instance",
    "render_meter_scale",
    "render_stereo_meter",
    "meter_data",
    "labelled_horizontal_meter",
    "write_meter_assets",
    "stereo_meter_images",
    "stereo_meter_assets",
    "write_stereo_meter_assets",
    "write_peak_scale",
    "render_catalog",
]


if __name__ == "__main__":
    render_catalog()
