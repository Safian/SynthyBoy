# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Plugin-independent, read-only import inspection; no runtime assumptions."""
from pathlib import Path
import tempfile
import unicodedata

import skin_document as document
from skin_layout import compile_layout
from skin_switch import MAX_FILES, MAX_TOTAL
import validate_synthyboy_skin as validator


def checked_root(source):
    root = Path(source)
    if root.name == 'TUI.json' and root.is_file() and not root.is_symlink():
        root = root.parent
    if root.is_symlink() or not root.is_dir():
        raise ValueError('Select a skin directory or TUI.json')
    names = set()
    total = 0
    count = 0
    for path in root.rglob('*'):
        if path.is_symlink():
            raise ValueError('Symlink in source')
        key = unicodedata.normalize('NFC', path.relative_to(root).as_posix()).casefold()
        if key in names:
            raise ValueError('Ambiguous case-folded source path')
        names.add(key)
        if len(names) > MAX_FILES:
            raise ValueError('Source entry count exceeds limit')
        if path.is_file():
            count += 1
            total += path.stat().st_size
            if total > MAX_TOTAL or count > MAX_FILES:
                raise ValueError('Source resource budget exceeded')
        elif not path.is_dir():
            raise ValueError('Unsupported source entry')
    return root


def inspect_native(root):
    diagnostics = []
    def issue(code, severity, path, message):
        diagnostics.append({'code':code, 'severity':severity, 'path':path, 'message':message})

    findings = validator.Findings()
    sources = {}
    tui = validator.load_skin_tui(root / 'TUI.json', findings, sources=sources,
                                  require_listed_definitions=False)
    for path, msg in findings.errors:
        issue('source.import', 'error', path, msg)
    page = tui.get('pageData') if isinstance(tui, dict) else None
    if not isinstance(page, dict) or not isinstance(page.get('tabs'), list):
        issue('source.structure', 'error', '$.pageData', 'Expected pageData with tabs')
        page = {}
    info = page.get('info')
    description = info.get('type') if isinstance(info, dict) else None
    if description not in ('CompleteDescription', 'PartialDescription'):
        issue('source.description', 'warning', '$.pageData.info', 'Unknown description type')
    screens = []
    positions = set()
    for index, tab in enumerate(page.get('tabs', [])):
        where = f'$.pageData.tabs[{index}]'
        if not isinstance(tab, dict):
            issue('screen.structure', 'error', where, 'Expected tab object')
            continue
        kind = tab.get('version')
        name, ti, si = tab.get('tabName'), tab.get('fnKeyIndex'), tab.get('fnKeySubIndex')
        if not isinstance(name, str) or not name or any(type(n) is not int or n < 0 for n in (ti, si)):
            issue('screen.position', 'error', where, 'Missing or invalid name/position')
            continue
        if (ti, si) in positions:
            issue('screen.duplicate', 'error', where, 'Duplicate native screen position')
        positions.add((ti, si))
        root_type = 'inline' if kind == 1 else 'named' if kind in (2, 3) else 'unknown'
        screens.append({'name':name,'tab':ti,'screen':si,'version':kind,'rootType':root_type})
        if root_type == 'inline' and not isinstance(tab.get('componentDefinition'), dict):
            issue('screen.root', 'error', where, 'Inline screen lacks its component definition')
        if root_type != 'inline':
            issue('screen.unsupported', 'warning', where, 'Named/unknown root is inspection-only')
    if not screens:
        issue('screen.empty', 'error', '$.pageData.tabs', 'No inspectable screens')
    elif positions:
        groups = sorted({t for t, _ in positions})
        if groups != list(range(len(groups))) or any(
                sorted(s for t, s in positions if t == group) != list(range(sum(t == group for t, _ in positions)))
                for group in groups):
            issue('screen.sparse', 'warning', '$.pageData.tabs', 'Sparse positions; modular compilation can reindex them')
    if description == 'PartialDescription':
        issue('source.partial', 'warning', '$.pageData.info', 'Repeated layout expansion is not verified')

    defs = page.get('componentDefinitions', {})
    rows = defs.get('localComponentDefinitions', []) if isinstance(defs, dict) else []
    keys = set()
    if not isinstance(defs, dict) or 'localComponentDefinitions' not in defs or not isinstance(rows, list):
        issue('definition.structure', 'error', '$.pageData.componentDefinitions', 'Missing definition list')
    else:
        for row in rows:
            key = row.get('key') if isinstance(row, dict) else None
            if not isinstance(key, str) or not key or key in keys:
                issue('definition.identity', 'error', '$.pageData.componentDefinitions', 'Missing or duplicate definition key')
                continue
            keys.add(key)
    for tab in page.get('tabs', []):
        if isinstance(tab, dict) and tab.get('version') in (2, 3):
            name = tab.get('componentName')
            if not isinstance(name, str) or name not in keys:
                issue('definition.missing', 'error', '$.pageData.tabs', 'Named screen root is not resolved')

    assets = set()
    for node in validator.walk(page):
        if isinstance(node, dict):
            for key in validator.IMAGE_KEYS & node.keys():
                value = node[key]
                if isinstance(value, str) and value:
                    assets.add(value)
    asset_rows = []
    for name in sorted(assets):
        path = root / name
        safe = not Path(name).is_absolute() and '\\' not in name and ':' not in name and '..' not in Path(name).parts
        present = safe and path.is_file() and not path.is_symlink()
        asset_rows.append({'path':name,'available':present})
        if not present:
            issue('asset.missing' if safe else 'asset.path', 'error', name, 'Missing or unsafe image reference')

    # Existing schema describes the currently proven subset; a mismatch is not
    # a universal SDK rejection. Report it separately from structural findings.
    schema = validator.Findings()
    validator.schema_errors(validator.TUI_SCHEMA, tui, schema)
    qpath = root / 'Q-Links.json'
    q_present = qpath.is_file()
    if q_present:
        qfind = validator.Findings()
        q = validator.load_skin_json(qpath, qfind)
        for path, msg in qfind.errors:
            issue('qlink.source', 'error', path, msg)
        validator.schema_errors(validator.QLINKS_SCHEMA, q, schema)
        qrows = q['Screen Mode Q-Links'].get('map') if isinstance(q, dict) and isinstance(q.get('Screen Mode Q-Links'), dict) else None
        if isinstance(qrows, list):
            seen = set()
            for row in qrows:
                if not isinstance(row, dict) or any(type(row.get(k)) is not int or row[k] < 1 for k in ('Tab','SubTab')):
                    issue('qlink.position', 'error', '$.Screen Mode Q-Links.map', 'Invalid Q-Link row position')
                    continue
                pos = (row['Tab']-1, row['SubTab']-1)
                if pos in seen:
                    issue('qlink.duplicate', 'error', '$.Screen Mode Q-Links.map', 'Duplicate Q-Link row')
                seen.add(pos)
            if description == 'CompleteDescription' and seen != positions:
                issue('qlink.coverage', 'warning', '$.Screen Mode Q-Links.map', 'Q-Link rows do not match all screen positions')
        else:
            issue('qlink.structure', 'error', '$.Screen Mode Q-Links.map', 'Missing Q-Link map')
    else:
        issue('qlink.missing', 'warning', 'Q-Links.json', 'No Q-Link file; Q-Link editing unavailable')
    return {'adapter':'generic', 'description':description, 'screens':screens,
            'definitions':[{'id':k,'source':sources.get(k)} for k in sorted(keys)],
            'assets':asset_rows,'qlinksPresent':q_present,
            'referenceSchema':{'status':'unverified' if schema.errors else 'valid',
                               'scope':'TUI and Q-Links' if q_present else 'TUI only',
                               'diagnostics':[{'path':p,'message':m} for p,m in schema.errors]},
            'diagnostics':diagnostics,'availability':'readOnly','installable':False,
            'structure':'invalid' if any(d['severity']=='error' for d in diagnostics) else 'unverified'}


def inspect(source):
    root = checked_root(source)
    revision = document.revision(root)
    native, modular = (root / 'TUI.json').is_file(), (root / 'layout.json').is_file()
    if native == modular:
        raise ValueError('Ambiguous or absent layout')
    if native:
        result = inspect_native(root)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            compiled = Path(tmp) / 'native'
            compile_layout(root, compiled)
            result = inspect_native(compiled)
    if document.revision(root) != revision:
        raise ValueError('Source changed during inspection')
    return {**result, 'format':'native' if native else 'modular', 'revision':revision}


def editable_report(source):
    report = inspect(source)
    if (report['structure'] == 'invalid' or report['description'] != 'CompleteDescription'
            or any(s['rootType'] != 'inline' for s in report['screens'])
            or report['referenceSchema']['status'] != 'valid'):
        raise ValueError('Generic editing requires a complete inline layout matching the supported schema; inspect read-only instead')
    return {**report, 'availability':'draftOnly'}
