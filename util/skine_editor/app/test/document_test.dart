// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'package:flutter_test/flutter_test.dart';
import 'package:synthyboy_skin_studio/document.dart';
import 'package:synthyboy_skin_studio/tool_bridge.dart';

class FakeBridge implements ToolBridge {
  final revisions = <String, String>{'factory': 'r1'};
  final bounds = <String, List<int>>{'factory': [10, 20, 30, 40]};
  final page = <String, dynamic>{'tab': 0, 'screen': 0, 'name': 'Play'};
  final calls = <String>[];
  final arguments = <Json>[];
  bool fail = false;

  @override
  Future<dynamic> call(String method, [Json args = const {}]) async {
    calls.add(method);
    arguments.add(args);
    if (fail) throw const BridgeException('Failed');
    final source = args['source'];
    switch (method) {
      case 'resolveParameters':
        return <Json>[];
      case 'colourRoles':
        return <String,dynamic>{};
      case 'componentFactory':
        return {'revision': revisions[source], 'variants': <Json>[]};
      case 'catalogue':
        return <Json>[];
      case 'inspect':
      case 'openGeneric':
        if (!revisions.containsKey(source)) throw const BridgeException('Missing');
        return {'revision': revisions[source], 'format': 'native', 'screens': [page]};
      case 'renderProjection':
        return {'revision': revisions[source], 'nodes': <Json>[
          {'id': 'root/0', 'editable': true, 'topIndex': 0, 'name': 'Dial',
            'type': 'Knob', 'rect': bounds[source], 'gates': []},
        ]};
      case 'applyEdits':
        final output = args['output'] as String;
        expect(args['revision'], revisions[source]);
        revisions[output] = 'r2';
        bounds[output] = ((args['edits'] as List).first['rect'] as List).cast<int>();
        return {'revision': 'r2', 'output': output};
      case 'aiDraft':
        final draftOutput = args['output'] as String;
        revisions[draftOutput] = 'draft-r2';
        bounds[draftOutput] = [12, 20, 30, 40];
        return {'revision':'draft-r2','baseRevision':args['revision'],'output':draftOutput,'diagnostics':<Json>[], 'catalogueDigest':'digest'};
      case 'aiRegistry':
        return {'digest':'digest'};
      case 'validate':
        return {'revision': revisions[source], 'diagnostics': <Json>[]};
      case 'exportDocument':
        expect(args['revision'], revisions[source]);
        revisions[args['output'] as String] = revisions[source]!;
        bounds[args['output'] as String] = bounds[source]!;
        return {'revision': revisions[source], 'output': args['output']};
      default:
        throw StateError(method);
    }
  }
}

void main() {
  test('generic draft routes edits, undo and export without product catalogue', () async {
    final bridge = FakeBridge();
    final doc = StudioDocument(bridge);
    addTearDown(doc.dispose);
    await doc.open('factory', genericMode:true);
    expect(doc.generic, true);
    expect(doc.parameters, isEmpty);
    expect(bridge.calls, isNot(contains('resolveParameters')));
    doc.selectNode('root/0');
    await doc.editBounds([11,20,30,40]);
    expect(doc.canUndo,true);
    await doc.undo();
    expect(doc.generic,true);
    await doc.exportDocument('destination',native:true);
    for (var i=0;i<bridge.calls.length;i++) {
      if (['renderProjection','componentFactory','applyEdits','exportDocument'].contains(bridge.calls[i])) {
        expect(bridge.arguments[i]['adapter'],'generic');
      }
    }
  });
  test('AI draft requires approval, then one undo restores source', () async {
    final bridge = FakeBridge();
    final doc = StudioDocument(bridge);
    addTearDown(doc.dispose);
    await doc.open('factory');
    final draft = await doc.prepareAiDraft('r1', 'digest', []);
    expect(doc.source, 'factory');
    expect(doc.canUndo, false);
    await doc.approveAiDraft(draft);
    expect(doc.error, isNull);
    expect(doc.nodes.first['rect'], [12,20,30,40]);
    expect(doc.canUndo, true);
    await doc.undo();
    expect(doc.source, 'factory');
    await doc.redo();
    await doc.approveAiDraft(draft);
    expect(doc.error, contains('Stale'));
  });
  test('open, edit, undo, redo and export are revisioned', () async {
    final bridge = FakeBridge();
    final doc = StudioDocument(bridge);
    addTearDown(doc.dispose);
    await doc.open('factory');
    expect(doc.source, 'factory');
    doc.selectNode('root/0');
    await doc.editBounds([11, 20, 30, 40]);
    expect(doc.canUndo, true);
    expect(doc.nodes.first['rect'], [11, 20, 30, 40]);
    await doc.undo();
    expect(doc.source, 'factory');
    expect(doc.canRedo, true);
    await doc.redo();
    expect(doc.nodes.first['rect'], [11, 20, 30, 40]);
    await doc.exportDocument('destination');
    expect(bridge.calls.last, 'exportDocument');
  });

  test('failed open preserves the selected document', () async {
    final bridge = FakeBridge();
    final doc = StudioDocument(bridge);
    addTearDown(doc.dispose);
    await doc.open('factory');
    await doc.open('missing');
    expect(doc.source, 'factory');
    expect(doc.error, isNotNull);
    expect(doc.busy, false);
  });

  test('undo rejects externally modified history', () async {
    final bridge = FakeBridge();
    final doc = StudioDocument(bridge);
    addTearDown(doc.dispose);
    await doc.open('factory');
    doc.selectNode('root/0');
    await doc.editBounds([11, 20, 30, 40]);
    final edited = doc.source;
    bridge.revisions['factory'] = 'external';
    await doc.undo();
    expect(doc.source, edited);
    expect(doc.error, contains('changed externally'));
  });
}
