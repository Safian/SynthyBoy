#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build a standalone, searchable manual, a preset pack and an optional printable PDF."""
import argparse
import base64
import json
import mimetypes
import re
import subprocess
import zipfile
from pathlib import Path
from urllib.parse import unquote, urlsplit
from lxml import html

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
ROOT = REPO / 'docs/usermanual'
REMOTE = 'https://github.com/Safian/SynthyBoyVST/blob/develop/'
NAME = 'SynthyBoy-Manual'


def page_id(path):
    return path.relative_to(ROOT).with_suffix('').as_posix().replace('/', '--')


def data_url(path):
    mime = mimetypes.guess_type(path.name)[0] or 'application/octet-stream'
    return 'data:' + mime + ';base64,' + base64.b64encode(path.read_bytes()).decode()


def article(path, language):
    translated = ROOT / 'locales' / language / path.relative_to(ROOT)
    source = translated if translated.is_file() else path
    rendered = subprocess.check_output(['pandoc', '-f', 'gfm', '-t', 'html', '--wrap=none', str(source)])
    node = html.fragment_fromstring(rendered.decode(), create_parent='article')
    prefix = page_id(path)
    node.set('id', prefix)
    node.set('lang', language if source == translated else 'en')
    for el in node.xpath('.//*[@id] | .//a[@name]'):
        el.set('id', prefix + ':' + (el.get('id') or el.attrib.pop('name')))
    for el in node.xpath('.//img'):
        image = (path.parent / unquote(el.get('src'))).resolve()
        image.relative_to(REPO)
        if path.name == 'signal-flow.md' and image.suffix == '.svg':
            el.set('data-diagram', image.stem)
        el.set('src', data_url(image))
    for el in node.xpath('.//a[@href]'):
        url = urlsplit(el.get('href'))
        if url.scheme or url.netloc:
            continue
        dest = (path.parent / unquote(url.path)).resolve() if url.path else path
        suffix = unquote(url.fragment)
        if dest.is_relative_to(ROOT) and dest.suffix == '.md':
            el.set('href', '#' + page_id(dest) + (':' + suffix if suffix else ''))
        elif dest.suffix == '.sbpreset':
            el.set('download', dest.name)
            el.set('href', data_url(dest))
        elif dest.suffix == '.svg' and dest.is_relative_to(ROOT / 'diagrams'):
            el.set('href', '#diagram-' + dest.stem)
        else:
            el.set('href', REMOTE + dest.relative_to(REPO).as_posix() + ('#' + suffix if suffix else ''))
    for el in node.xpath('.//img[contains(@src,"data:image/svg+xml")]'):
        if path.name == 'signal-flow.md':
            # Use local fragment links so the diagrams work offline too.
            svg = base64.b64decode(el.get('src').split(',', 1)[1]).decode()
            stem = el.get('data-diagram')
            svg = svg.replace('xlink:href=', 'href=')
            svg = re.sub(r'href="' + re.escape(REMOTE + 'docs/usermanual/') + r'([^"#]+)\.md(#([^"]+))?"',
                         lambda m: 'href="#' + m[1].replace('/', '--') + (':' + m[3] if m[3] else '') + '"', svg)
            svg = re.sub(r'(?<=id=")([^"]+)', lambda m: stem + '-' + m[1], svg)
            svg = svg.replace('url(#', 'url(#' + stem + '-').replace('aria-labelledby="title description"',
                        f'aria-labelledby="{stem}-title {stem}-description"')
            svg = re.sub(r'<style>.*?</style>', '', svg, flags=re.S)
            diagram = html.fragment_fromstring(svg)
            diagram.set('id', 'diagram-' + stem)
            el.getparent().replace(el, diagram)
    for table in node.xpath('.//table'):
        table.set('tabindex', '0')
    for n, block in enumerate(node.xpath('.//p | .//li | .//tr')):
        if not block.get('id'):
            block.set('id', f'{prefix}:match-{n}')
    return node


def build(out, language):
    out.mkdir(parents=True, exist_ok=True)
    pages = {page_id(p): article(p, language) for p in sorted(ROOT.rglob('*.md'))
             if 'locales' not in p.relative_to(ROOT).parts}
    order = ['README']
    chapter = ''
    # Numbered headings and their links are the table of contents.
    for element in pages['README']:
        if element.tag == 'h2':
            chapter = element.text_content()
            continue
        for href in element.xpath('.//a/@href'):
            key = href[1:].split(':')[0]
            if not chapter or not href.startswith('#') or key in order:
                continue
            if key.startswith('controls--') and not chapter.startswith('15'):
                continue
            start = len(order)
            order.append(key)
            if key in ('en--fx', 'cookbook--README', 'controls--README'):
                prefix = {'en--fx':'effects--','cookbook--README':'cookbook--','controls--README':'controls--'}[key]
                links = './/a/@href'
                if key == 'en--fx':
                    links = './/h2[last()]/following-sibling::p/strong/a/@href'
                for link in pages[key].xpath(links):
                    child = link[1:].split(':')[0]
                    if child.startswith(prefix) and child not in order:
                        order.append(child)
            for item in order[start:]:
                pages[item].set('data-chapter', chapter)
    if set(pages) != set(order):
        raise ValueError(f'Unindexed pages: {set(pages) - set(order)}')
    anchors = [x for p in pages.values() for x in [p.get('id'), *p.xpath('.//*[@id]/@id')]]
    ids = set(anchors)
    if len(anchors) != len(ids):
        raise ValueError('Duplicate help anchors in the manual')
    errors = {(k, link) for k, p in pages.items() for link in p.xpath('.//a/@href')
              if link.startswith('#') and link[1:] not in ids}
    if errors:
        raise ValueError(f'Broken links: {sorted(errors)}')
    body = ''.join(html.tostring(pages[k], encoding='unicode') for k in order)
    layout = (HERE / 'reader.html').read_text()
    labels = HERE / f'{language}.json'
    if labels.is_file():
        for original, localized in json.loads(labels.read_text(encoding='utf-8')).items():
            layout = layout.replace(original, localized)
    output = out / (NAME + '.html')
    output.write_text(layout.replace('<!-- manual -->', body))
    with zipfile.ZipFile(out / 'SynthyBoy-Cookbook.zip', 'w', zipfile.ZIP_DEFLATED) as bundle:
        for path in sorted((ROOT / 'cookbook/assets').glob('*.sbpreset')):
            bundle.write(path, 'presets/' + path.name)
        bundle.writestr('README.txt', 'Copy the .sbpreset files from presets/ into the plugin Content/presets/ folder.\n'
                        'Keep a backup outside the plugin. Reopen SynthyBoy and choose a preset by name.\n'
                        'For the sample-based lessons, keep the factory samples installed.\n'
                        + '\n' + REMOTE + 'docs/usermanual/cookbook/README.md\n')
    print(len(order), 'pages', output)
    return output


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=REPO / 'build/manual')
    parser.add_argument('--pdf', action='store_true')
    parser.add_argument('--lang', default='en')
    args = parser.parse_args()
    if not re.fullmatch('[a-z]{2}(-[A-Z]{2})?', args.lang):
        parser.error('Use a locale such as en or hu')
    target = build(args.out.resolve(), args.lang)
    if args.pdf:
        from print_manual import print_pdf
        print_pdf(target)
