# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Native piano keys for editing the twelve pitch classes of a note mask."""

from PIL import Image, ImageDraw

from components.native.button.button import TRANSPARENT_HIT, button as native_button, gradient_face, bold, write_transparent_hit
from components.native.selector.selector import passive_layer
from components.style import color as _style_color, dim_artwork, rgb, size as _style_size


NOTES = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
STATES = ("enabled", "disabled")
SAMPLE_KEYS = {"id", "file", "alt", "caption", "mask", "width", "state"}


def is_black(note):
    return note % 12 in (1, 3, 6, 8, 10)


def white_index(note):
    """The place of a white note among the seven (C D E F G A B = 0 .. 6), -1 for a black one."""
    return (0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6)[note % 12]


def height():
    return _style_size("note_mask")["height"]


def layout(width):
    """White keys tile the octave. Shorter black keys are centered on their boundaries."""
    tokens = _style_size("note_mask")
    whites = tokens["whites"]
    sharp = round(width // whites * tokens["sharp_width_ratio"])
    cells = []
    for note in range(tokens["notes"]):
        index = white_index(note)
        if index >= 0:
            x = index * width // whites
            cells.append((x, 0, (index + 1) * width // whites - x, height()))
        else:
            border = (white_index(note - 1) + 1) * width // whites
            cells.append((border - sharp // 2, 0, sharp, tokens["sharp_height"]))
    return cells


def paint_order():
    """Place black keys above the neighbouring white keys for paint and touch."""
    return sorted(range(len(NOTES)), key=is_black)


def cell_art(note, lit, rect, enabled=True):
    """Keep naturals light and accidentals dark. Cyan marks a selected key."""
    tokens = _style_size("note_mask")
    _, _, w, h = rect
    if is_black(note):
        top, bottom, border, ink = (
            ("radio.active.bottom", "surface.control", "radio.active.border", "accent.cyan") if lit
            else ("button.surface", "ink.black", "button.border", "text.value"))
    else:
        top, bottom, border, ink = (
            ("text.white", "accent.cyan", "radio.active.border", "radio.active.text") if lit
            else ("text.white", "text.caption", "text.value", "surface.canvas"))
    from components.style import light_hardware
    if light_hardware():
        if is_black(note):
            top, bottom, border, ink = (
                ("radio.active.bottom", "ink.black", "radio.active.border", "text.white") if lit
                else ("fader.thumb.line", "ink.black", "button.border", "text.white"))
        elif not lit:
            top, bottom, border, ink = "text.white", "fader.thumb.edge", "button.border", "text.value"
    scale = _style_size("sampling.standard")
    image, pen = gradient_face((w * scale, h * scale), inset=tokens["key_gap"] * scale,
                               radius=tokens["radius"] * scale, frame=scale,
                               fill=(rgb(top), rgb(bottom)), line=(rgb(border), rgb(border)),
                               span=_style_size("control.gradient"))
    pen.text((w * scale / 2, (h - tokens["label_bottom"]) * scale), NOTES[note],
             fill=_style_color(ink), font=bold(tokens["label_size"] * scale), anchor="mm")
    image = image.resize((w, h), Image.Resampling.LANCZOS)
    return image if enabled else dim_artwork(image)


def render_sample(sample):
    width = sample["width"]
    rects = layout(width)
    image = Image.new("RGBA", (width, height()))
    for note in paint_order():
        rect = rects[note]
        image.alpha_composite(cell_art(note, bool(sample["mask"] >> note & 1), rect, sample["state"] == "enabled"), rect[:2])
    return image


def sample_size(sample):
    return (sample["width"], height())


def build_definition(skins_dir, width):
    """Build the same native Button binding in the face and the touch stack."""
    from pathlib import Path
    directory = Path(skins_dir)
    directory.mkdir(parents=True, exist_ok=True)
    rects = layout(width)
    cells = []
    for note in paint_order():
        rect = rects[note]
        names = []
        for lit in (True, False):
            name = f"note_mask_{NOTES[note].replace('#', 's').lower()}_{'on' if lit else 'off'}_{rect[2]}x{rect[3]}.png"
            cell_art(note, lit, rect).save(directory / name)
            names.append(name)
        cells.append(native_button(f"Note {NOTES[note]}", rect, *names, remaps=(("Data", f"Note{note}"),)))
    return passive_layer(cells)


# ---- The piano of the Tuning page: the key faces are tab images gated by the notes of the scale; one radio Button per key sets the root and, lit, writes ROOT on it.
TUNING_NAMES = ("C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B")


def tuning_layout():
    """The rectangles of the twelve keys inside the piano (x, y, w, h): seven whites in a row, the blacks over their borders (`tuning_piano`, components/sizes.json)."""
    t = _style_size("tuning_piano")
    (white_w, white_h), (black_w, black_h) = t["white"], t["black"]
    return [(white_index(n) * t["pitch"], 0, white_w, white_h) if white_index(n) >= 0
            else ((white_index(n - 1) + 1) * t["pitch"] - t["black_offset"], 0, black_w, black_h) for n in range(len(TUNING_NAMES))]


def tuning_key_picture(note, lit):
    return f"tuning_key_{TUNING_NAMES[note].replace('#', 's').lower()}_{'on' if lit else 'off'}.png"


def _tuning_art(note, word, y, font, ink, fill=None, line=None):
    """One key sized picture: a flat face (`fill`: an RGBA; none: clear) with `word` centred at the height `y`."""
    t, scale = _style_size("tuning_piano"), _style_size("sampling.standard")
    w, h = tuning_layout()[note][2:]
    image = Image.new("RGBA", (w * scale, h * scale))
    pen = ImageDraw.Draw(image)
    if fill:
        pen.rounded_rectangle((0, 0, w * scale - 1, h * scale - 1), radius=t["radius"] * scale, fill=fill, outline=line, width=scale)
    pen.text((w * scale / 2, y * scale), word, fill=_style_color(ink), font=bold(font * scale), anchor="mm")
    return image.resize((w, h), Image.Resampling.LANCZOS)


def tuning_key_art(note, lit):
    """The face of a key: in the scale (`lit`) the accent; else a muted natural or a dark accidental."""
    from components.style import light_hardware
    t, black = _style_size("tuning_piano"), is_black(note)
    if lit:
        fill, ink = rgb("accent.cyan") + (255,), "radio.active.text"
    elif light_hardware():
        fill, ink = (rgb("ink.black") + (255,), "text.white") if black else (rgb("text.white") + (255,), "text.value")
    else:
        fill, ink = (rgb("surface.control") + (255,), "text.caption") if black else (rgb("text.value") + (t["plain_alpha"],), "radio.active.text")
    kind = "black" if black else "white"
    return _tuning_art(note, TUNING_NAMES[note], t[f"{kind}_name_y"], t[f"{kind}_font"], ink, fill, rgb("panel.border") + (255,) if black else None)


def tuning_piano(skins_dir):
    """The twelve radio Buttons of the root (one host choice) over the key faces, and the pictures of both."""
    from pathlib import Path
    directory = Path(skins_dir)
    directory.mkdir(parents=True, exist_ok=True)
    t = _style_size("tuning_piano")
    write_transparent_hit(directory)
    cells = []
    for note in paint_order():
        for lit in (False, True):
            tuning_key_art(note, lit).save(directory / tuning_key_picture(note, lit))
        kind = "black" if is_black(note) else "white"
        root = f"tuning_root_{kind}.png"
        _tuning_art(note, "ROOT", t[f"{kind}_root_y"], t["root_font"], "radio.active.text").save(directory / root)
        cells.append(native_button(f"Note {TUNING_NAMES[note]}", tuning_layout()[note], root, TRANSPARENT_HIT, index=note, count=len(TUNING_NAMES)))
    return {"tuningRootPiano": passive_layer(cells)}


def osc_piano(skins_dir):
    return {"oscNoteMask": build_definition(skins_dir, _style_size("note_mask")["width"])}


def mask_samples(entry):
    """The samples of a catalogue "note_mask" entry, validated; a new example is one more entry."""
    if not isinstance(entry, dict) or set(entry) != {"samples"} or not entry["samples"]:
        raise ValueError("note_mask entry needs a nonempty samples list")
    for item in entry["samples"]:
        if (set(item) != SAMPLE_KEYS or item["state"] not in STATES or type(item["mask"]) is not int or not 0 <= item["mask"] < 4096
                or type(item["width"]) is not int or item["width"] < 7 * 70):
            raise ValueError(f"note mask sample needs exactly {sorted(SAMPLE_KEYS)}, state in {STATES}, a 12 bit mask and a width of at least 7 x 70 px (the black key touch target is at least 40 px wide)")
    if len({i["id"] for i in entry["samples"]}) != len(entry["samples"]):
        raise ValueError("note mask sample ids must be unique")
    return entry["samples"]


def catalog_sections(entry):
    samples = mask_samples(entry)
    sections = [{"heading": "Note set", "images": [
        {"presentation": "sample", "file": i["file"], "alt": i["alt"], "caption": i["caption"]} for i in samples if i["state"] == "enabled"]}]
    disabled = [{"presentation": "sample", "file": i["file"], "alt": i["alt"], "caption": i["caption"]} for i in samples if i["state"] == "disabled"]
    if disabled:
        sections.append({"heading": "Disabled", "images": disabled})
    sections.append({"heading": "Space needed", "table": {"head": ["Example", "Size (px)"], "rows": [
        [i["caption"], "{} × {}".format(*sample_size(i))] for i in samples]}})
    return sections


def write_catalog_images(entry, directory):
    """Write the catalogue pictures of the entry's samples into `directory` (the component's own img folder): the pictures are the renderer's output, nothing else."""
    from pathlib import Path
    out = Path(directory)
    out.mkdir(parents=True, exist_ok=True)
    for sample in mask_samples(entry):
        render_sample(sample).save(out / sample["file"])


__all__ = [
    "NOTES",
    "STATES",
    "SAMPLE_KEYS",
    "is_black",
    "white_index",
    "height",
    "layout",
    "cell_art",
    "render_sample",
    "sample_size",
    "build_definition",
    "mask_samples",
    "catalog_sections",
    "write_catalog_images",
]


if __name__ == "__main__":
    import json
    from pathlib import Path
    _dir = Path(__file__).resolve().parent
    write_catalog_images(json.loads((_dir / "catalog.json").read_text(encoding="utf-8"))["note_mask"], _dir / "img")
