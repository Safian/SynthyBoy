#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: gen-sdf-atlas.py [--fonts DIR] [--out FILE]

Builds shell-mpc/overlay/sdf_font_data.h: one signed distance field atlas of Titillium Web per face (the order of FACES is the
order of `sdf::Face` in sdf_font.h), the faces stacked in one array. Each glyph is rendered 8x larger, its exact signed distance
is taken, and the result is sampled at the atlas resolution (kEm atlas pixels = 1 em, the distance range is +- kSpread atlas pixels,
inside > 0.5). The glyph set is GLYPHS.
"""
import argparse
import math
import sys
from pathlib import Path

import numpy as np
from fontTools.pens.boundsPen import BoundsPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt

ROOT = Path(__file__).resolve().parent.parent
EM, SPREAD, SCALE, ATLAS_W = 40, 5, 8, 512
# face name (the enumerator of sdf::Face) -> font file
FACES = [("regular", "TitilliumWeb-Regular.ttf"), ("bold", "TitilliumWeb-Bold.ttf")]
GLYPHS = sorted(list(range(0x20, 0x7f)) + [0xb0, 0xb1, 0xb7, 0xc1, 0xc9, 0xcd, 0xd3, 0xd6, 0xd7, 0xda, 0xdc, 0xe1, 0xe9, 0xed, 0xf3, 0xf6, 0xfa, 0xfc,
                                            0x150, 0x151, 0x170, 0x171, 0x2013, 0x2014, 0x2026, 0x2190, 0x2191, 0x2192, 0x2193, 0x25b2, 0x25b6, 0x25bc, 0x25c0])

# The symbols Titillium Web does not have, drawn as polygons the same in every face (atlas pixels from the pen origin, x right, y up) with their advance in em:
# the four arrows (a 3 pixel shaft, a head 7 long and 9 wide) and the four triangles.
SYMBOLS = {
    0x2190: ([(3, 13.5), (10, 18), (10, 15), (27, 15), (27, 12), (10, 12), (10, 9)], 0.72),
    0x2192: ([(26, 13.5), (19, 18), (19, 15), (2, 15), (2, 12), (19, 12), (19, 9)], 0.72),
    0x2191: ([(14.5, 26), (10, 19), (13, 19), (13, 2), (16, 2), (16, 19), (19, 19)], 0.72),
    0x2193: ([(14.5, 2), (10, 9), (13, 9), (13, 26), (16, 26), (16, 9), (19, 9)], 0.72),
    0x25b2: ([(12, 24), (22, 5), (2, 5)], 0.62),
    0x25bc: ([(12, 4), (22, 22), (2, 22)], 0.62),
    0x25b6: ([(23, 13.5), (3, 24), (3, 3)], 0.62),
    0x25c0: ([(1, 13.5), (21, 24), (21, 3)], 0.62),
}


def render_glyph(font, ttf, cp, upm):
    """(bitmap uint8 h x w, left, top, advance): the atlas bitmap of one code point; left/top in atlas pixels from the pen origin / baseline."""
    ch = chr(cp)
    poly = None
    if cp in SYMBOLS:
        poly, advance = SYMBOLS[cp]
        xs, ys = [p[0] for p in poly], [p[1] for p in poly]
        l, r, t, b = min(xs) * SCALE, max(xs) * SCALE, -max(ys) * SCALE, -min(ys) * SCALE
    else:
        gid = ttf.getBestCmap().get(cp)
        if gid is None:
            sys.exit(f"{ttf.reader.file.name}: no glyph for U+{cp:04X}")
        advance = ttf["hmtx"][gid][0] / upm
        pen = BoundsPen(ttf.getGlyphSet())
        ttf.getGlyphSet()[gid].draw(pen)
        if pen.bounds is None:
            return None, 0.0, 0.0, advance
        k = EM * SCALE / upm
        l, b, r, t = pen.bounds[0] * k, -pen.bounds[1] * k, pen.bounds[2] * k, -pen.bounds[3] * k   # t < 0 above the baseline, b > 0 below it
    left = math.floor(l / SCALE) - SPREAD
    top = math.ceil(-t / SCALE) + SPREAD
    right = math.ceil(r / SCALE) + SPREAD
    bottom = math.ceil(b / SCALE) + SPREAD
    w, h = right - left, top + bottom
    img = Image.new("L", (w * SCALE, h * SCALE), 0)
    if poly:
        ImageDraw.Draw(img).polygon([((x - left) * SCALE, (top - y) * SCALE) for x, y in poly], fill=255)
    else:
        ImageDraw.Draw(img).text((-left * SCALE, top * SCALE), ch, font=font, fill=255, anchor="ls")
    inside = np.asarray(img) > 127
    d_in = distance_transform_edt(inside)
    d_out = distance_transform_edt(~inside)
    signed = np.where(inside, d_in - 0.5, -(d_out - 0.5)) / SCALE
    signed = signed.reshape(h, SCALE, w, SCALE).mean(axis=(1, 3))
    val = np.clip(0.5 + signed / (2.0 * SPREAD), 0.0, 1.0)
    return np.round(val * 255.0).astype(np.uint8), float(left), float(top), advance


def build_face(path):
    ttf = TTFont(str(path))
    upm = ttf["head"].unitsPerEm
    font = ImageFont.truetype(str(path), EM * SCALE, layout_engine=ImageFont.Layout.BASIC)
    items = []
    for cp in GLYPHS:
        bm, left, top, adv = render_glyph(font, ttf, cp, upm)
        items.append((cp, bm, left, top, adv))
    # shelf packing, tallest first, one pixel gap
    order = sorted((i for i in items if i[1] is not None), key=lambda i: (-i[1].shape[0], i[0]))
    pos, x, y, row_h = {}, 0, 0, 0
    for cp, bm, *_ in order:
        h, w = bm.shape
        if x + w > ATLAS_W:
            x, y, row_h = 0, y + row_h + 1, 0
        pos[cp] = (x, y)
        x += w + 1
        row_h = max(row_h, h)
    height = y + row_h
    return items, pos, height


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fonts", default=str(ROOT / "shell-mpc/overlay/fonts"))
    ap.add_argument("--out", default=str(ROOT / "shell-mpc/overlay/sdf_font_data.h"))
    a = ap.parse_args()
    built = [(name, *build_face(Path(a.fonts) / file)) for name, file in FACES]
    atlas_h = max(h for _, _, _, h in built)
    out = ["// SynthyBoy - MPC overlay: the signed distance field atlases of the UI font, one per face of sdf_font.h (" + ", ".join(n for n, *_ in built) + "), stacked in kAtlas. Generated by scripts/gen-sdf-atlas.py from",
           "// Titillium Web (SIL OFL 1.1, shell-mpc/overlay/fonts/OFL.txt); do not edit by hand.",
           "// Copyright (C) 2026 Safian Szabolcs (the generated tables); the font software is (c) 2009-2011 the Accademia di Belle Arti di Urbino and students of MA course of Visual design (OFL 1.1).",
           "// SPDX-License-Identifier: AGPL-3.0-or-later AND OFL-1.1",
           "#pragma once", "#include <cstdint>", "namespace synthyboy_mpc { namespace overlay { namespace sdf {",
           f"constexpr int kAtlasW = {ATLAS_W}, kAtlasH = {atlas_h}, kEm = {EM}, kSpread = {SPREAD}, kNumFaces = {len(built)};   // atlas pixels per face; kEm atlas pixels = 1 em; the distance range is +- kSpread atlas pixels; face f starts at row f * kAtlasH of kAtlas",
           "constexpr float kCapHeight = 0.6850f, kXHeight = 0.5000f, kAscent = 1.1330f, kDescent = 0.3880f;   // em",
           "struct GlyphData { uint32_t cp; uint16_t x, y, w, h; float left, top, advance; };   // x, y, w, h: the bitmap in the face's atlas (w = 0: no outline, a space); left: from the pen origin to the bitmap's left edge, top: from the baseline up to its top edge (atlas pixels); advance in em",
           f"inline constexpr int kNumGlyphs = {len(GLYPHS)};",
           "inline constexpr GlyphData kGlyphs[kNumFaces][kNumGlyphs] = {"]
    for name, items, pos, _ in built:
        out.append(f"  {{   // {name}")
        for cp, bm, left, top, adv in items:
            if bm is None:
                out.append(f"    {{ 0x{cp:x}, 0, 0, 0, 0, 0.000f, 0.000f, {adv:.4f}f }},")
            else:
                x, y = pos[cp]
                out.append(f"    {{ 0x{cp:x}, {x}, {y}, {bm.shape[1]}, {bm.shape[0]}, {left:.3f}f, {top:.3f}f, {adv:.4f}f }},")
        out.append("  },")
    out.append("};")
    out.append("inline const uint8_t kAtlas[kNumFaces * kAtlasW * kAtlasH] = {")
    for name, items, pos, _ in built:
        img = np.zeros((atlas_h, ATLAS_W), np.uint8)
        for cp, bm, *_ in items:
            if bm is not None:
                x, y = pos[cp]
                img[y:y + bm.shape[0], x:x + bm.shape[1]] = bm
        flat = img.reshape(-1)
        out.append(f"  // {name}")
        for i in range(0, len(flat), 32):
            out.append("  " + ",".join(str(v) for v in flat[i:i + 32]) + ",")
    out.append("};")
    out.append("}}} // namespace synthyboy_mpc::overlay::sdf")
    Path(a.out).write_text("\n".join(out) + "\n")
    print(f"wrote {a.out}: {len(built)} faces, {len(GLYPHS)} glyphs, atlas {ATLAS_W}x{atlas_h} each")
    return 0


if __name__ == "__main__":
    sys.exit(main())
