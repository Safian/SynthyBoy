# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Bounded AI proposals reuse the same revisioned editor, never raw writes."""
from pathlib import Path
import tempfile

import skin_document as document
from skin_layout import compile_layout, copy_resources, publish


FIELDS = {
    'setBounds': {'index', 'rect'}, 'setBinding': {'index', 'alias', 'parameter'},
    'setLabelText': {'index', 'text'}, 'setLabelColour': {'index', 'role'},
    'setQLink': {'slot', 'parameter'}, 'setQLinkDirection': {'direction'},
    'setPaletteRole': {'role', 'value'}, 'setPalettePreset': {'preset'},
    'insertInstance': {'template', 'rect'}, 'duplicateInstance': {'index', 'rect'},
    'removeInstance': {'index'}, 'reorderInstance': {'index', 'target'},
}
STRUCTURAL = {'insertInstance', 'duplicateInstance', 'removeInstance', 'reorderInstance'}


def proposal(source, output, revision, batches, validate):
    root = Path(source)
    if document.revision(root) != revision:
        raise ValueError('Stale AI proposal revision')
    if not isinstance(batches, list) or not 1 <= len(batches) <= 8:
        raise ValueError('Expected 1–8 screen batches')
    variants = {(v['tab'], v['screen'], v['index']) for v in document.instance_factory(root)['variants']}
    total = 0
    seen = set()
    for batch in batches:
        if not isinstance(batch, dict) or set(batch) != {'tab', 'screen', 'edits'}:
            raise ValueError('Invalid screen batch fields')
        key = (batch['tab'], batch['screen'])
        if any(type(v) is not int or v < 0 for v in key) or key in seen:
            raise ValueError('Invalid or repeated screen batch')
        seen.add(key)
        edits = batch['edits']
        if not isinstance(edits, list) or not edits:
            raise ValueError('Expected edits')
        total += len(edits)
        for edit in edits:
            if not isinstance(edit, dict) or not isinstance(edit.get('op'), str):
                raise ValueError('Invalid edit')
            op = edit['op']
            if op not in FIELDS or set(edit) != FIELDS[op] | {'op'}:
                raise ValueError('Unsupported AI edit or fields')
            if op in STRUCTURAL and (len(edits) != 1 or batch is not batches[-1]):
                raise ValueError('One structural edit is allowed as the final batch')
            if op == 'insertInstance':
                ref = edit['template']
                if not isinstance(ref, dict) or set(ref) != {'tab', 'screen', 'index'} or any(type(v) is not int for v in ref.values()) or (ref['tab'], ref['screen'], ref['index']) not in variants:
                    raise ValueError('Unknown factory variant')
    if total > 64:
        raise ValueError('Too many AI edits')
    report = {}

    def generate(stage):
        with tempfile.TemporaryDirectory() as temp:
            current, rev = root, revision
            for i, batch in enumerate(batches):
                target = Path(temp) / str(i)
                result = document.apply_edits(current, target, rev, batch['tab'], batch['screen'], batch['edits'])
                current, rev = target, result['revision']
            native = current
            if document.layout_format(current) == 'modular':
                native = Path(temp) / 'compiled'
                compile_layout(current, native)
            report.update(validate(native))
            if any(d['severity'] == 'error' for d in report['diagnostics']):
                raise ValueError('AI draft failed validation: ' + '; '.join(d['message'] for d in report['diagnostics'] if d['severity'] == 'error')[:1500])
            if document.revision(root) != revision:
                raise ValueError('Source changed during AI draft')
            copy_resources(current, stage)
    publish(output, generate, root)
    return {'output': str(output), 'revision': document.revision(output),
            'baseRevision': revision, 'diagnostics': report['diagnostics'], 'installable': False}
