#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the standalone HTML manual as an illustrated, bookmarked A4 reference."""
import base64
import io
import subprocess
from html import escape
from pathlib import Path
from urllib.parse import quote

from lxml import html
from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import Image, LongTable, PageBreak, Paragraph, SimpleDocTemplate, Table

ROOT = Path(__file__).resolve().parents[2] / 'docs/usermanual'
PRESETS = 'https://github.com/Safian/SynthyBoyVST/raw/develop/docs/usermanual/cookbook/assets/'
W, H = A4
MARGIN = 40
WIDTH = W - 2 * MARGIN - 12
INK, TEAL, MUTED = '#172639', '#006c69', '#536882'


def fonts():
    families = {'Book': 'Book', 'Heavy': 'Bold', 'Slant': 'Oblique', 'HeavySlant': 'Bold Oblique'}
    for name, face in families.items():
        path = subprocess.check_output(['fc-match', '-f', '%{file}', 'DejaVu Sans:style=' + face], text=True)
        pdfmetrics.registerFont(TTFont(name, path))
    pdfmetrics.registerFontFamily('Book', normal='Book', bold='Heavy', italic='Slant', boldItalic='HeavySlant')


def style(size, leading, bold=False, colour=INK, **options):
    return ParagraphStyle('Manual', fontName='Heavy' if bold else 'Book', fontSize=size,
                          leading=leading, textColor=HexColor(colour), **options)


BODY = style(9.4, 13.4, spaceAfter=5)
HEADING = style(21, 25, True, spaceAfter=10, keepWithNext=True)
SUB = style(13, 16, True, TEAL, spaceBefore=8, spaceAfter=5, keepWithNext=True)
MINOR = style(10.5, 13, True, spaceBefore=5, spaceAfter=3, keepWithNext=True)
CELL = style(8.3, 11.2)
TH = style(8.5, 11.5, True, '#ffffff')


def inline(node):
    """Preserve text on either side of inline markup and route links within the PDF."""
    parts = [escape(node.text or '')]
    for el in node:
        tag = el.tag
        if tag in ('strong', 'em', 'code'):
            face = {'strong': 'b', 'em': 'i', 'code': 'b'}[tag]
            parts.append(f'<{face}>{inline(el)}</{face}>')
        elif tag == 'br':
            parts.append('<br/>')
        elif tag == 'a':
            if el.get('id'):
                parts.append(f'<a name="{escape(el.get("id"))}"/>')
            label = inline(el)
            if label:
                target = PRESETS + quote(el.get('download')) if el.get('download') else el.get('href')
                parts.append(f'<a href="{escape(target)}" color="{TEAL}">{label}</a>' if target else label)
        elif tag == 'p':
            parts.append(inline(el))
        parts.append(escape(el.tail or ''))
    return ''.join(parts).strip().removesuffix('<br/>')


class Title(Paragraph):
    def draw(self):
        canvas = self.canv
        chapter, key, title = self.info
        canvas.bookmarkHorizontal(key, 0, self.height)
        if chapter != getattr(canvas, 'chapter', None):
            canvas.chapter = chapter
            canvas.bookmarkHorizontal('section-'+key, 0, self.height)
            canvas.addOutlineEntry(chapter, 'section-'+key, level=0, closed=True)
        if key != 'README':
            canvas.addOutlineEntry(title, key, level=1)
        super().draw()


class Picture(Image):
    def draw(self):
        if self.node.get('src', '').startswith('data:image/png'):
            self.canv.setFillColor(HexColor(INK))
            self.canv.roundRect(-3, -2, self.drawWidth+6, self.drawHeight+4, 3, fill=1, stroke=0)
        super().draw()
        if self.node.tag == 'svg':
            self.canv.bookmarkHorizontal(self.node.get('id'), 0, self.drawHeight)
            sx = self.drawWidth / float(self.node.get('width'))
            sy = self.drawHeight / float(self.node.get('height'))
            for rect in self.node.xpath('.//a[@href]/rect'):
                x, y, w, h = (float(rect.get(k)) for k in ('x', 'y', 'width', 'height'))
                link = rect.getparent().get('href')
                if link.startswith('#'):
                    self.canv.linkRect('', link[1:], (x*sx, self.drawHeight-(y+h)*sy,
                                                     (x+w)*sx, self.drawHeight-y*sy), relative=1)
        if self.target:
            self.canv.linkRect('', self.target, (0, 0, self.drawWidth, self.drawHeight), relative=1)


def picture(node, max_height=245, width=WIDTH, target=None):
    if node.tag == 'svg':
        path = ROOT / 'diagrams' / (node.get('id').removeprefix('diagram-') + '.svg')
        raw = path.read_bytes()
        max_height = 515
    else:
        raw = base64.b64decode(node.get('src').split(',', 1)[1])
        if node.get('width'):
            width = min(width, float(node.get('width')))
    if node.tag == 'svg' or node.get('src').startswith('data:image/svg'):
        raw = subprocess.check_output(['inkscape', '--pipe', '--export-type=png', '--export-width=1400',
                                       '--export-filename=-'], input=raw, stderr=subprocess.PIPE)
    im = Picture(io.BytesIO(raw), mask='auto')
    factor = min(width / im.imageWidth, max_height / im.imageHeight, 1)
    im.drawWidth, im.drawHeight = im.imageWidth * factor, im.imageHeight * factor
    im.spaceAfter = 7
    im.node, im.target = node, target
    return im


def table(node):
    rows = node.xpath('./thead/tr | ./tbody/tr')
    columns = len(rows[0])
    sizes = {2: [28, 72], 3: [24, 24, 52], 4: [19, 29, 30, 22], 5: [21, 13, 12, 16, 38]}[columns]
    if rows[0][1].text_content() in ('Frames', 'Length') and columns == 3:
        sizes = [26, 13, 61]
    data = [[Paragraph(inline(cell), TH if cell.tag == 'th' else CELL) for cell in row] for row in rows]
    return LongTable(data, [WIDTH * n / 100 for n in sizes], repeatRows=1, spaceAfter=7,
                     style=[('VALIGN', (0, 0), (-1, -1), 'TOP'),
                            ('BACKGROUND', (0, 0), (-1, 0), HexColor(INK)),
                            ('ROWBACKGROUNDS', (0, 1), (-1, -1), [HexColor('#eef4f7'), HexColor('#fafbfc')]),
                            ('TOPPADDING', (0, 0), (-1, -1), 5),
                            ('BOTTOMPADDING', (0, 0), (-1, -1), 5)])


def gallery(nodes):
    cells = []
    for node in nodes:
        key = node.find('a').get('href')[1:]
        thumb = picture(node.find('.//img'), 91, WIDTH/3 - 12, key)
        cells.append([Paragraph(inline(node), style(8.5, 10.5, True, alignment=1, spaceAfter=4)), thumb])
    cells.extend([''] * (-len(cells) % 3))
    return Table([cells[i:i+3] for i in range(0, len(cells), 3)], [WIDTH/3] * 3,
                 style=[('VALIGN', (0, 0), (-1, -1), 'BOTTOM')])


def listing(block, indent=0):
    for i, li in enumerate(block, int(block.get('start', 1))):
        mark = f'{i}.' if block.tag == 'ol' else '•'
        yield Paragraph(inline(li), style(9.4, 13.4, leftIndent=indent+19, spaceAfter=4,
                                         bulletIndent=indent, bulletFontName='Heavy',
                                         bulletFontSize=9, bulletColor=HexColor(TEAL)), bulletText=mark)
        for child in li.xpath('./table | ./ul | ./ol'):
            if child.tag == 'table':
                yield table(child)
            else:
                yield from listing(child, indent+16)


def article(node):
    key = node.get('id')
    chapter = node.get('data-chapter', 'Tartalom' if node.get('lang') == 'hu' else 'Contents')
    compact = key in ('README', 'en--support')
    thumbs = node.xpath('.//p[.//img]') if key == 'controls--README' else []
    body = style(8.9, 12, spaceAfter=3) if compact or key.startswith('controls--') else BODY
    height = 205 if key.startswith(('effects--', 'cookbook--')) else 245
    if len(node.xpath('.//img')) >= 4:
        height = 200
    if key == 'native-components':
        height = 70
    if key.startswith('controls--') and 24 <= len(node.xpath('p')) <= 37 and not thumbs:
        body = style(8.6, 11.1, spaceAfter=1.8)
        height = 180
    for block in node:
        if block in thumbs:
            if block == thumbs[0]:
                yield gallery(thumbs)
            continue
        if block.tag in ('h1', 'h2', 'h3'):
            label = f'<a name="{escape(block.get("id"))}"/>' + inline(block)
            if block.tag == 'h1':
                h = Title(label, HEADING)
                h.info = chapter, key, block.text_content()
                yield h
            else:
                yield Paragraph(label, MINOR if compact or block.tag == 'h3' else SUB)
        elif block.tag in ('ol', 'ul'):
            yield from listing(block)
        elif block.tag == 'table':
            yield table(block)
        elif block.tag == 'p':
            images = block.xpath('.//img | .//svg')
            content = inline(block)
            if content:
                yield Paragraph(content, body)
            for image in images:
                yield picture(image, height)


def furniture(canvas, doc):
    canvas.saveState()
    canvas.setFillColor(HexColor(TEAL))
    canvas.setFont('Heavy', 10)
    canvas.drawString(MARGIN, H - 35, 'SynthyBoy')
    canvas.setFillColor(HexColor(MUTED))
    canvas.setFont('Book', 9)
    canvas.drawRightString(W - MARGIN, H - 35, canvas.chapter)
    canvas.setStrokeColor(HexColor('#c9d8df'))
    canvas.line(MARGIN, H - 45, W - MARGIN, H - 45)
    canvas.line(MARGIN, 43, W - MARGIN, 43)
    canvas.setFillColor(HexColor(TEAL))
    canvas.drawString(MARGIN, 27, doc.contents_label)
    canvas.linkRect('', 'README', (MARGIN, 22, MARGIN + 52, 39))
    canvas.drawRightString(W - MARGIN, 27, str(doc.page))
    canvas.restoreState()


def print_pdf(output):
    fonts()
    root = html.parse(str(output), parser=html.HTMLParser(encoding='utf-8', huge_tree=True))
    pages = []
    for node in root.xpath('//article'):
        if pages:
            pages.append(PageBreak())
        pages.extend(article(node))
    path = output.with_suffix('.pdf')
    doc = SimpleDocTemplate(str(path), pagesize=A4, title=root.findtext('.//title'), author='SynthyBoy',
                            leftMargin=MARGIN, rightMargin=MARGIN, topMargin=53, bottomMargin=50)
    doc.contents_label = 'Tartalom' if root.getroot().get('lang') == 'hu' else 'Contents'
    doc.afterPage = lambda: furniture(doc.canv, doc)
    doc.build(pages)
    print(doc.page, 'pages', path)
