# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Append new native/modular screens without reindexing existing screens."""
import copy
from pathlib import Path
import tempfile

from skin_json import get, read, write
from skin_layout import NATIVE, screen_paths, copy_resources, compile_layout, publish, check_complete
import skin_document as doc


def create(source, output, revision, screens, validate, generic=False):
    root = Path(source)
    if doc.revision(root) != revision:
        raise ValueError('Stale document revision')
    if not isinstance(screens, list) or not 1 <= len(screens) <= 8:
        raise ValueError('Expected 1–8 new screens')
    factory = {(v['tab'], v['screen'], v['index']) for v in doc.instance_factory(root, generic)['variants']}
    originals = list(doc.screen_documents(root, generic))
    if not originals:
        raise ValueError('A complete source layout is required')
    positions = {(t, s) for t, s, _ in originals}
    names = {get(t, 'tabName').casefold() for _, _, t in originals}
    host = [] if generic else doc.parameters()
    base_tab, base_screen, _ = originals[0]
    _, _, prototype, _, qsource, qprototype = doc.selected(root, base_tab, base_screen, generic)
    if generic and qsource is not None and qprototype is None:
        raise ValueError('Missing Q-Link prototype row')
    _, _, width, height = doc.project(root, base_tab, base_screen, generic)['rect']
    rules = (set(), set()) if generic else doc.owner_rules()
    allowed = doc.generic_allowed(root) if generic else None
    result = []
    report = {}

    def generate(stage):
        copy_resources(root, stage)
        if doc.revision(stage) != revision:
            raise ValueError('Source changed during staging')
        native = doc.layout_format(stage, generic) == 'native'
        if native:
            tui = read(stage / NATIVE[0])
            qdoc = read(stage / NATIVE[1]) if (stage / NATIVE[1]).is_file() else None
            if qdoc is None and generic:
                page, rows = get(tui, 'pageData'), []
            else:
                page, qmap = check_complete(tui, qdoc)
                rows = get(qmap, 'map')
            tabs = get(page, 'tabs')
        for spec in screens:
            if not isinstance(spec, dict) or set(spec) != {'name', 'tab', 'placements', 'qlinks'}:
                raise ValueError('Invalid new screen fields')
            name, tab = spec['name'], spec['tab']
            if not isinstance(name, str) or not 1 <= len(name.strip()) <= 64 or any(ord(c) < 32 for c in name) or name != name.strip() or name.casefold() in names:
                raise ValueError('Screen name must be unique and nonempty')
            latest = max(t for t, _ in positions)
            if type(tab) is not int or tab < 0 or tab > latest + 1 or (tab <= latest and not any(t == tab for t, _ in positions)):
                raise ValueError('Use an existing tab or append the next tab')
            if tab > 98:
                raise ValueError('Tab index exceeds compiler limit')
            screen = max((s for t, s in positions if t == tab), default=-1) + 1
            if screen > 7:
                raise ValueError('This tab already has eight screens')
            t, q = copy.deepcopy(prototype), copy.deepcopy(qprototype)
            doc.replace(t, 'tabName', name)
            cd = get(t, 'componentDefinition')
            doc.replace(cd, 'actions', [])
            doc.replace(t, 'qlinkBoundsData', [])
            # Preserve only the canonical list panel infrastructure, if present.
            entries = get(cd, 'componentsData')
            panel = [] if generic else [e for e in entries if get(get(e, 'componentData'), 'type') == 'nativeListPanel']
            entries[:] = []
            placements = spec['placements']
            if not isinstance(placements, list) or len(placements) > 64:
                raise ValueError('Expected at most 64 placements')
            for placement in placements:
                if not isinstance(placement, dict) or set(placement) != {'template', 'rect'}:
                    raise ValueError('Invalid placement')
                ref = placement['template']
                if not isinstance(ref, dict) or set(ref) != {'tab', 'screen', 'index'} or any(type(v) is not int for v in ref.values()) or (ref['tab'], ref['screen'], ref['index']) not in factory:
                    raise ValueError('Unknown factory variant')
                _, _, origin, _, _, _ = doc.selected(root, ref['tab'], ref['screen'], generic)
                original = get(get(origin, 'componentDefinition'), 'componentsData')[ref['index']]
                if not doc.can_clone(original, rules, allowed):
                    raise ValueError('Protected factory variant')
                entry = doc.unique_instance(original, entries)
                rect = placement['rect']
                if not isinstance(rect, list) or len(rect) != 4 or any(type(v) is not int for v in rect) or min(rect[2:]) <= 0:
                    raise ValueError('Invalid placement rectangle')
                x, y, w, h = rect
                if x < 0 or y < 0 or x + w > width or y + h > height:
                    raise ValueError('Placement exceeds the native artboard')
                doc.replace(get(entry, 'bounds'), 'bounds', ' '.join(map(str, rect)))
                entries.append(entry)
            entries.extend(panel)
            links = get(q, 'Q-Links') if q is not None else []
            for key, _ in links[:]:
                doc.replace(links, key, -1)
            assignments = spec['qlinks']
            if not isinstance(assignments, list) or len(assignments) > len(links):
                raise ValueError('Invalid Q-Link assignments')
            slots = set()
            for item in assignments:
                if not isinstance(item, dict) or set(item) != {'slot', 'parameter'}:
                    raise ValueError('Invalid Q-Link assignment')
                slot, parameter = item['slot'], item['parameter']
                if type(slot) is not int or not 1 <= slot <= len(links) or slot in slots or type(parameter) is not int or not -1 <= parameter < len(host):
                    raise ValueError('Invalid Q-Link assignment')
                slots.add(slot)
                doc.replace(links, f'Q-Link {slot}', parameter)
            if native:
                doc.replace(t, 'fnKeyIndex', tab)
                doc.replace(t, 'fnKeySubIndex', screen)
                if q is not None:
                    doc.replace(q, 'Tab', tab + 1)
                    doc.replace(q, 'SubTab', screen + 1)
                # Insert after the preceding positions; never reorder an
                # existing occurrence or change its function-key identity.
                ti = next((i for i, old in enumerate(tabs)
                           if (get(old, 'fnKeyIndex'), get(old, 'fnKeySubIndex')) > (tab, screen)), len(tabs))
                qi = next((i for i, old in enumerate(rows)
                           if (get(old, 'Tab'), get(old, 'SubTab')) > (tab + 1, screen + 1)), len(rows))
                tabs.insert(ti, t)
                if q is not None:
                    rows.insert(qi, q)
            else:
                paths = list(screen_paths(stage))
                if tab == latest + 1:
                    # Lexical append even for noncanonical imported filenames.
                    existing = sorted(p.name for p in stage.iterdir() if p.name.startswith('tab'))
                    folder = stage / f'tab{tab+1:02d}'
                    if existing and folder.name <= existing[-1]:
                        folder = stage / (existing[-1] + '~')
                    folder.mkdir()
                else:
                    folder = next(p.parent for ti, _, p in paths if ti == tab)
                existing = sorted(p.name for ti, _, p in paths if ti == tab)
                filename = f'screen{screen+1:02d}.json'
                if existing and filename <= existing[-1]:
                    filename = existing[-1][:-5] + '~.json'
                write(folder / filename, {'tui': t, 'qlinks': q})
            positions.add((tab, screen))
            names.add(name.casefold())
            result.append({'tab': tab, 'screen': screen, 'name': name})
        if native:
            write(stage / NATIVE[0], tui)
            if qdoc is not None:
                write(stage / NATIVE[1], qdoc)
        else:
            actual = [(ti, si, get(get(read(p), 'tui'), 'tabName')) for ti, si, p in screen_paths(stage)]
            expected = [(ti, si, get(t, 'tabName')) for ti, si, t in originals] + [(s['tab'], s['screen'], s['name']) for s in result]
            if sorted(actual) != sorted(expected):
                raise ValueError('Modular append would reindex screens')
        with tempfile.TemporaryDirectory() as temp:
            compiled = stage
            if not native:
                compiled = Path(temp) / 'native'
                compile_layout(stage, compiled)
            report.update(validate(compiled))
        if any(d['severity'] == 'error' for d in report['diagnostics']):
            raise ValueError('New screen validation failed: ' + '; '.join(d['message'] for d in report['diagnostics'] if d['severity'] == 'error')[:1500])
        if doc.revision(root) != revision:
            raise ValueError('Source changed during screen creation')
    publish(output, generate, root)
    return {'output': str(output), 'revision': doc.revision(output), 'baseRevision': revision,
            'screens': result, 'diagnostics': report['diagnostics'], 'installable': False}
