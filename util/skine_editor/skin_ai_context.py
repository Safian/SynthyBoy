# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Read-only AI capability projection and local lexical retrieval."""
import hashlib
import json
import re

from skin_json import ROOT
import skin_document as document
from skin_gpu_preview import VIEW_KINDS


def registry(native, source=None):
    layout_path = ROOT / 'shell-mpc/overlay/overlay_layout.json'
    layout = json.loads(layout_path.read_text(encoding='utf-8'))
    gpu = []
    for view in layout['views']:
        gpu.append({'id': 'gpu:' + view['name'], 'kind': view['kind'],
                    'tab': view['tab'], 'region': view['region'],
                    'placement': 'fixed', 'preview': 'component-fixture' if view['kind'] in VIEW_KINDS else 'placeholder',
                    'source': layout_path.relative_to(ROOT).as_posix()})
    native_rows = [{'id': 'native:' + row['id'], 'metadata': row['metadata'],
                    'source': 'components/native/' + row['id'] + '/catalog.json'}
                   for row in native]
    docs = [ROOT / 'shell-mpc/ui/AGENTS.md', ROOT / 'components/AGENTS.md',
            ROOT / 'docs/ui-components/README.md', *sorted((ROOT / 'docs/ui-components/screens').glob('*.md'))]
    sections = []
    for path in docs:
        name = path.relative_to(ROOT).as_posix()
        for part in re.split(r'(?m)(?=^#{1,3} )', path.read_text(encoding='utf-8')):
            if part.strip():
                sections.append({'source': name, 'text': part.strip()})
    result = {'native': native_rows, 'gpu': gpu, 'screen': layout['screen'],
              'tabOriginY': layout['tabOriginY'], 'parameters': document.parameters(),
              'colors': sorted(document.skin_palette.reference()['colors']),
              'sizes': json.loads((ROOT / 'components/sizes.json').read_text(encoding='utf-8'))['sizes'],
              'sections': sections}
    if source:
        result['factory'] = document.instance_factory(source)
    result['digest'] = hashlib.sha256(json.dumps(result, sort_keys=True).encode()).hexdigest()
    return result


def context(native, query, source=None):
    data = registry(native, source)
    words = set(re.findall(r'\w+', query.lower()))
    def rank(row):
        return len(words & set(re.findall(r'\w+', json.dumps(row).lower())))
    def relevant(rows, limit):
        return sorted(rows, key=rank, reverse=True)[:limit]
    # Always include the authoritative UI contract and available GPU regions;
    # exact parameter/variant details are retrieved by relevance.
    required = [s for s in data['sections'] if s['source'].endswith('ui/AGENTS.md')]
    return {'digest': data['digest'], 'native': [
                {'id': n['id'], 'title': n['metadata'].get('title'), 'source': n['source']}
                for n in data['native']], 'gpu': data['gpu'],
            'screen': data['screen'], 'tabOriginY': data['tabOriginY'], 'colors': data['colors'],
            'parameters': [{k: p[k] for k in ('index', 'block', 'symbol', 'name')}
                           for p in relevant(data['parameters'], 30)],
            'variants': relevant(data.get('factory', {}).get('variants', []), 15),
            'sections': required + [dict(s, text=s['text'][:1800]) for s in
                relevant([s for s in data['sections'] if s not in required], 5)]}
