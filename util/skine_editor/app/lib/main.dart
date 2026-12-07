// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;
import 'canvas.dart';
import 'geometry.dart';
import 'palette_editor.dart';
import 'package_editor.dart';
import 'document.dart';
import 'tool_bridge.dart';
import 'ai_assistant.dart';
import 'generic_inspector.dart';

void main() => runApp(const ProviderScope(child: StudioApp()));

class StudioApp extends StatelessWidget {
  const StudioApp({super.key});
  @override
  Widget build(BuildContext context) => MaterialApp(
    title: 'SynthyBoy Skin Studio',
    theme: ThemeData.dark(useMaterial3: true).copyWith(
      colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xff85b6d0), brightness: Brightness.dark),
    ),
    home: const Workspace(),
  );
}

class Workspace extends ConsumerStatefulWidget {
  const Workspace({super.key});
  @override
  ConsumerState<Workspace> createState() => _WorkspaceState();
}

class _WorkspaceState extends ConsumerState<Workspace> {
  bool sidebar = true, inspector = true, problems = false;
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) ref.read(documentProvider).loadCatalogue();
    });
  }

  Future<void> _open(StudioDocument doc, {bool genericMode = false}) async {
    if (doc.hasEdits) {
      final proceed = await showDialog<bool>(context: context, builder: (c) => AlertDialog(
        title: const Text('Open another document?'),
        content: const Text('Current edits are stored in a temporary snapshot. Export them first if needed.'),
        actions: [TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Continue'))],
      ));
      if (proceed != true || !mounted) return;
    }
    try {
      final directory = await FilePicker.platform.getDirectoryPath(dialogTitle: genericMode ? 'Open generic MPC draft' : 'Open SynthyBoy skin folder');
      if (directory != null && mounted) await doc.open(directory, genericMode:genericMode);
    } catch (e) { if (mounted) doc.reportError(e); }
  }

  Future<void> _export(StudioDocument doc, {bool native = false}) async {
    try {
      final parent = await FilePicker.platform.getDirectoryPath(dialogTitle: 'Choose export parent folder');
      if (parent == null || !mounted) return;
      final name = await showDialog<String>(context: context, builder: (_) => const OutputNameDialog());
      if (name != null && mounted) await doc.exportDocument(p.join(parent, name), native: native);
    } catch (e) { if (mounted) doc.reportError(e); }
  }

  Future<void> _inspectGeneric(StudioDocument doc) async {
    try {
      final directory = await FilePicker.platform.getDirectoryPath(dialogTitle:'Inspect MPC skin folder (read-only)');
      if (directory == null || !mounted) return;
      // Modal progress is separate from the current editable document.
      final report = doc.bridge.call('inspectGeneric', {'source':directory});
      await showDialog<void>(context:context, builder:(_) => FutureBuilder<dynamic>(future:report,
        builder:(c,snapshot) {
          if (snapshot.hasData) return GenericInspector(report:snapshot.data as Json);
          return AlertDialog(title:const Text('Generic MPC inspection'),
            content:snapshot.hasError ? Text(snapshot.error.toString()) : const SizedBox(height:64,child:Center(child:CircularProgressIndicator())),
            actions:[TextButton(onPressed:()=>Navigator.pop(c),child:const Text('Close'))]);
        }));
    } catch(e) { if(mounted) doc.reportError(e); }
  }

  Future<void> _palette(StudioDocument doc, String action) async {
    final revision = doc.inspection?['revision'] as String?;
    if (revision == null) return;
    try {
      if (action == 'edit') {
        final edits = await showDialog<List<Json>>(context: context,
          builder: (_) => PaletteEditor(palette: doc.palette));
        if (edits != null && mounted) await doc.editPalette(edits, revision);
      } else if (action == 'import') {
        final picked = await FilePicker.platform.pickFiles(type: FileType.custom, allowedExtensions: ['json']);
        final path = picked?.files.single.path;
        if (path != null && mounted) await doc.editPalette([{'op':'importPalette','path':path}], revision);
      } else if (action == 'render') {
        final directory = await FilePicker.platform.getDirectoryPath(dialogTitle: 'Choose generated artwork export parent');
        if (directory == null || !mounted) return;
        final name = await showDialog<String>(context: context, builder: (_) => const OutputNameDialog());
        if (name != null && mounted && doc.inspection?['revision'] == revision) {
          await doc.renderPalette(p.join(directory, name));
        }
      } else {
        final directory = await FilePicker.platform.getDirectoryPath(dialogTitle: 'Export palette directory');
        if (directory != null && mounted && doc.inspection?['revision'] == revision) {
          await doc.exportPalette(p.join(directory, 'colors.json'));
        }
      }
    } catch (e) { if (mounted) doc.reportError(e); }
  }

  Future<bool> _confirmArchiveOpen(StudioDocument doc) async {
    if (!doc.hasEdits) return true;
    final confirmed = await showDialog<bool>(context: context, builder: (c) => AlertDialog(
      title: const Text('Open another document?'),
      content: const Text('Export current edits first if you need a permanent copy.'),
      actions: [TextButton(onPressed: () => Navigator.pop(c,false),child: const Text('Cancel')),
        FilledButton(onPressed: () => Navigator.pop(c,true),child: const Text('Continue'))],
    ));
    return confirmed == true;
  }

  Future<void> _packages(StudioDocument doc, String action) async {
    try {
      if (action == 'open' || action == 'browse') {
        if (!await _confirmArchiveOpen(doc) || !mounted) return;
        String? archive;
        if (action == 'open') {
          final result = await FilePicker.platform.pickFiles(type:FileType.custom, allowedExtensions:['skin']);
          archive = result?.files.single.path;
        } else {
          final folder = await FilePicker.platform.getDirectoryPath(dialogTitle:'Choose skin package directory');
          if (folder == null || !mounted) return;
          final rows = await doc.scanArchives(folder);
          if (rows == null || !mounted) return;
          archive = await showDialog<String>(context:context,builder:(_) => ArchiveBrowser(rows:rows));
        }
        if (archive == null || !mounted) return;
        final report = await doc.inspectArchive(archive);
        if (report == null || !mounted) return;
        final format = await showDialog<String>(context:context,builder:(_) => ArchiveDetails(report:report));
        if (format != null && mounted) await doc.openArchive(archive, format);
      } else {
        final revision = doc.inspection?['revision'];
        String? root;
        if (action == 'materialized') {
          root = await FilePicker.platform.getDirectoryPath(dialogTitle:'Choose generated artwork export (Plugin Skins + colors.json)');
          if (root == null || !mounted) return;
        } else if (doc.source == null) {
          return;
        }
        final parent = await FilePicker.platform.getDirectoryPath(dialogTitle:'Choose .skin output directory');
        if (parent == null || !mounted) return;
        final initial = root == null ? 'SynthyBoy Skin' : p.basename(root);
        final metadata = await showDialog<Map<String,String>>(context:context,
          builder:(_) => ArchiveMetadataDialog(initialName:initial));
        if (metadata == null || !mounted || (root == null && doc.inspection?['revision'] != revision)) return;
        await doc.exportArchive(p.join(parent, metadata['id']! + '.skin'), metadata['name']!, metadata['id']!,
          materializedRoot:root);
      }
    } catch (e) { if (mounted) doc.reportError(e); }
  }

  @override
  Widget build(BuildContext context) {
    final doc = ref.watch(documentProvider);
    return Shortcuts(shortcuts: {
      const SingleActivator(LogicalKeyboardKey.keyO, control: true): const OpenIntent(),
      const SingleActivator(LogicalKeyboardKey.keyO, meta: true): const OpenIntent(),
    }, child: Actions(actions: {OpenIntent: CallbackAction<OpenIntent>(onInvoke: (_) {
      if (!doc.busy) _open(doc);
      return null;
    })}, child: Focus(autofocus: true, child: Scaffold(
      appBar: AppBar(title: const Text('SynthyBoy Skin Studio'), actions: [
        IconButton(tooltip: 'AI Design Assistant', onPressed: doc.busy || doc.generic ? null : () => showDialog<void>(context: context,
          builder: (_) => AiAssistant(document: doc)), icon: const Icon(Icons.auto_awesome)),
        IconButton(tooltip: 'Open SynthyBoy skin folder', onPressed: doc.busy ? null : () => _open(doc), icon: const Icon(Icons.folder_open)),
        IconButton(tooltip: 'Inspect generic MPC skin', onPressed:doc.busy ? null : () => _inspectGeneric(doc), icon:const Icon(Icons.manage_search)),
        IconButton(tooltip: 'Edit generic MPC draft', onPressed:doc.busy ? null : () => _open(doc,genericMode:true), icon:const Icon(Icons.edit_note)),
        PopupMenuButton<String>(tooltip: 'Skin packages', enabled: !doc.busy && !doc.generic,
          icon: const Icon(Icons.inventory_2_outlined), onSelected: (action) => _packages(doc, action),
          itemBuilder: (_) => [
            const PopupMenuItem(value:'open', child:Text('Open .skin')),
            const PopupMenuItem(value:'browse', child:Text('Browse package folder')),
            PopupMenuItem(value:'export', enabled:doc.source != null, child:const Text('Export current .skin')),
            const PopupMenuItem(value:'materialized', child:Text('Package generated artwork')),
          ]),
        IconButton(tooltip: 'Undo', onPressed: doc.busy || !doc.canUndo ? null : doc.undo, icon: const Icon(Icons.undo)),
        IconButton(tooltip: 'Redo', onPressed: doc.busy || !doc.canRedo ? null : doc.redo, icon: const Icon(Icons.redo)),
        PopupMenuButton<String>(tooltip: 'Theme palette', enabled: !doc.busy && doc.source != null && !doc.generic,
          icon: const Icon(Icons.palette_outlined), onSelected: (action) => _palette(doc, action),
          itemBuilder: (_) => const [
            PopupMenuItem(value:'edit', child:Text('Edit palette')),
            PopupMenuItem(value:'import', child:Text('Import colors.json')),
            PopupMenuItem(value:'export', child:Text('Export colors.json')),
            PopupMenuItem(value:'render', child:Text('Build generated artwork')),
          ]),
        IconButton(tooltip: 'Q-Link editor', onPressed: doc.busy || doc.projection == null || doc.generic ? null : () =>
          showDialog<void>(context: context, builder: (_) => QLinkEditor(doc: doc)),
          icon: const Icon(Icons.grid_view)),
        IconButton(tooltip: 'Validate', onPressed: doc.busy || doc.source == null ? null : () async {
          await doc.validate();
          if (mounted) setState(() => problems = true);
        }, icon: const Icon(Icons.verified_outlined)),
        PopupMenuButton<bool>(tooltip: 'Export skin', enabled: !doc.busy && doc.source != null,
          icon: const Icon(Icons.save_alt), onSelected: (native) => _export(doc, native: native),
          itemBuilder: (_) => const [
            PopupMenuItem(value: false, child: Text('Save source copy')),
            PopupMenuItem(value: true, child: Text('Export native MPC skin')),
          ]),
        Builder(builder: (c) => IconButton(tooltip: 'Toggle navigator', onPressed: () {
          if (MediaQuery.sizeOf(c).width < 850) { Scaffold.of(c).openDrawer(); }
          else { setState(() => sidebar = !sidebar); }
        }, icon: const Icon(Icons.view_sidebar))),
        Builder(builder: (c) => IconButton(tooltip: 'Toggle inspector', onPressed: () {
          if (MediaQuery.sizeOf(c).width < 850) { Scaffold.of(c).openEndDrawer(); }
          else { setState(() => inspector = !inspector); }
        }, icon: const Icon(Icons.tune))),
        IconButton(tooltip: 'Toggle diagnostics', onPressed: () => setState(() => problems = !problems), icon: const Icon(Icons.fact_check_outlined)),
      ]),
      drawer: Drawer(child: SafeArea(child: NavigatorPanel(doc: doc))),
      endDrawer: Drawer(child: SafeArea(child: Inspector(doc: doc))),
      body: Column(children: [
        if (doc.busy) const LinearProgressIndicator(minHeight: 2),
        if (doc.error != null) MaterialBanner(content: Text(doc.error!), actions: [
          TextButton(onPressed: doc.busy ? null : doc.clearError, child: const Text('Dismiss')),
        ]),
        if (doc.notice != null) Padding(padding: const EdgeInsets.all(8), child: SelectableText(doc.notice!)),
        Expanded(child: LayoutBuilder(builder: (context, bounds) {
          final wide = bounds.maxWidth >= 850;
          return Row(children: [
            if (sidebar && wide) SizedBox(width: 235, child: NavigatorPanel(doc: doc)),
            if (sidebar && wide) const VerticalDivider(width: 1),
            Expanded(child: doc.source == null
              ? Center(child: FilledButton.icon(onPressed: doc.busy ? null : () => _open(doc),
                  icon: const Icon(Icons.folder_open), label: const Text('Open skin folder')))
              : SkinCanvas(document: doc)),
            if (inspector && wide) const VerticalDivider(width: 1),
            if (inspector && wide) SizedBox(width: 255, child: Inspector(doc: doc)),
          ]);
        })),
        if (problems) SizedBox(height: 150, child: Diagnostics(doc: doc)),
        Container(height: 30, padding: const EdgeInsets.symmetric(horizontal: 12),
          color: Theme.of(context).colorScheme.surfaceContainerHighest,
          child: Row(children: [
            Expanded(child: Text(doc.source ?? 'No document', overflow: TextOverflow.ellipsis)),
            Text((doc.inspection?['format']?.toString().toUpperCase() ?? 'OFFLINE') +
              (doc.generic ? ' • Generic draft' : '') +
              (doc.hasEdits ? ' • Edited snapshot' : '')),
          ])),
      ]),
    ))));
  }
}

class OpenIntent extends Intent { const OpenIntent(); }

class OutputNameDialog extends StatefulWidget {
  const OutputNameDialog({super.key});
  @override
  State<OutputNameDialog> createState() => _OutputNameDialogState();
}
class _OutputNameDialogState extends State<OutputNameDialog> {
  final controller = TextEditingController(text: 'Exported Skin');
  @override
  void dispose() { controller.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) {
    final valid = controller.text.trim().isNotEmpty &&
        !RegExp(r'[\\/:*?"<>|]').hasMatch(controller.text) &&
        !controller.text.endsWith('.') && !controller.text.endsWith(' ');
    return AlertDialog(title: const Text('New output folder'),
      content: TextField(controller: controller, autofocus: true, onChanged: (_) => setState(() {})),
      actions: [TextButton(onPressed: () => Navigator.pop(context), child: const Text('Cancel')),
        FilledButton(onPressed: valid ? () => Navigator.pop(context, controller.text.trim()) : null,
            child: const Text('Export'))]);
  }
}

class NavigatorPanel extends StatelessWidget {
  const NavigatorPanel({super.key, required this.doc});
  final StudioDocument doc;
  Future<void> _create(BuildContext context, int tab) async {
    final controller = TextEditingController();
    try {
      final name = await showDialog<String>(context: context, builder: (c) => AlertDialog(
        title: Text('New screen in Tab ${tab + 1}'),
        content: TextField(controller: controller, autofocus:true, maxLength:64,
          decoration: const InputDecoration(labelText:'Screen name')),
        actions: [TextButton(onPressed: () => Navigator.pop(c), child: const Text('Cancel')),
          FilledButton(onPressed: () { if (controller.text.trim().isNotEmpty) Navigator.pop(c,controller.text.trim()); }, child: const Text('Create'))],
      ));
      if (name != null) await doc.createScreen(name, tab);
    } finally { controller.dispose(); }
  }
  @override
  Widget build(BuildContext context) {
    final groups = <int, List<Json>>{};
    for (final item in doc.screens) {
      groups.putIfAbsent(item['tab'] as int, () => []).add(item);
    }
    return DefaultTabController(length: 3, child: Column(children: [
      const TabBar(tabs: [Tab(text: 'Pages'), Tab(text: 'Layers'), Tab(text: 'Kit')]),
      Expanded(child: TabBarView(children: [
        ListView(children: [
          if (groups.isNotEmpty) TextButton.icon(onPressed: doc.busy ? null : () => _create(context, groups.keys.reduce((a,b) => a>b?a:b)+1), icon: const Icon(Icons.add), label: const Text('New tab')),
          for (final group in groups.entries)
          ExpansionTile(initiallyExpanded: true, title: Text('Tab ' + (group.key+1).toString()), children: [
            for (final s in group.value)
              ListTile(dense: true, title: Text(s['name'].toString()), selected: s == doc.screen,
                onTap: doc.busy ? null : () => doc.selectScreen(s)),
            TextButton.icon(onPressed: doc.busy || group.value.any((s) => (s['screen'] as int) >= 7) ? null : () => _create(context, group.key), icon: const Icon(Icons.add), label: const Text('New screen')),
          ])]),
        ListView.builder(itemCount: doc.nodes.length, itemBuilder: (_, i) {
          final n = doc.nodes[i];
          return ListTile(dense: true, selected: doc.selectedIds.contains(n['id']),
            leading: Icon(n['editable'] == true ? Icons.widgets_outlined : Icons.lock_outline, size: 15),
            title: Text(n['name'].toString(), maxLines: 1, overflow: TextOverflow.ellipsis),
            subtitle: Text(n['type'].toString(), maxLines: 1, overflow: TextOverflow.ellipsis),
            onTap: () => doc.selectNode(n['id'] as String, toggle: HardwareKeyboard.instance.isShiftPressed),
            trailing: Checkbox(value: doc.selectedIds.contains(n['id']),
              onChanged: doc.busy ? null : (_) => doc.selectNode(n['id'] as String, toggle: true)));
        }),
        CataloguePanel(doc: doc),
      ])),
    ]));
  }
}

class CataloguePanel extends StatefulWidget {
  const CataloguePanel({super.key, required this.doc});
  final StudioDocument doc;
  @override
  State<CataloguePanel> createState() => _CataloguePanelState();
}
class _CataloguePanelState extends State<CataloguePanel> {
  String query = '';
  @override
  Widget build(BuildContext context) {
    final items = widget.doc.catalogue.where((item) => item['id'].toString().toLowerCase().contains(query.toLowerCase()) ||
      (item['metadata'] as Json)['title'].toString().toLowerCase().contains(query.toLowerCase())).toList();
    final doc = widget.doc;
    final templates = doc.nodes.where((n) => n['editable'] == true &&
      (n['name'].toString() + ' ' + n['type'].toString()).toLowerCase().contains(query.toLowerCase())).toList();
    return Column(children: [
      Padding(padding: const EdgeInsets.all(8), child: TextField(onChanged: (v) => setState(() => query = v),
        decoration: const InputDecoration(prefixIcon: Icon(Icons.search), hintText: 'Components'))),
      Expanded(child: ListView(children: [
        ExpansionTile(initiallyExpanded: true, title: const Text('Reusable instances'),
          subtitle: const Text('Drag to copy existing bindings'),
          children: [
            if (templates.isEmpty) const Padding(padding: EdgeInsets.all(8), child: Text('No editable templates on this page.')),
            for (final n in templates) Draggable<TemplateDrag>(
              data: TemplateDrag(n, doc.inspection!['revision'] as String),
              maxSimultaneousDrags: doc.busy ? 0 : 1,
              dragAnchorStrategy: pointerDragAnchorStrategy,
              feedback: Material(elevation: 4, child: Padding(padding: const EdgeInsets.all(8),
                child: Text(n['name'].toString()))),
              child: ListTile(dense: true, leading: const Icon(Icons.drag_indicator),
                title: Text(n['name'].toString(), maxLines: 1, overflow: TextOverflow.ellipsis),
                subtitle: Text(n['type'].toString(), maxLines: 1, overflow: TextOverflow.ellipsis),
                onTap: doc.busy ? null : () => doc.duplicate(n,
                  nodeRect(n).shift(const Offset(8,8)), doc.inspection!['revision'] as String)),
            ),
          ]),
        const Divider(),
        ExpansionTile(title: const Text('Document component factory'),
          subtitle: const Text('Native variants from all pages'),
          children: [
            for (final v in doc.variants.where((v) =>
              (v['type'].toString() + ' ' + v['name'].toString()).toLowerCase().contains(query.toLowerCase())))
              Draggable<FactoryDrag>(
                data: FactoryDrag(v), dragAnchorStrategy: pointerDragAnchorStrategy,
                maxSimultaneousDrags: doc.busy || doc.projection?['editablePage'] != true ? 0 : 1,
                feedback: Material(child: Padding(padding: const EdgeInsets.all(8), child: Text(v['type'].toString()))),
                child: ListTile(dense: true, title: Text(v['type'].toString(), overflow: TextOverflow.ellipsis),
                  subtitle: Text(v['page'].toString(), overflow: TextOverflow.ellipsis),
                  onTap: doc.busy || doc.projection?['editablePage'] != true ? null :
                    () => doc.insertVariant(v, nodeRect(v).shift(const Offset(8,8))))),
          ]),
        const Divider(),
        const Padding(padding: EdgeInsets.all(8), child: Text('Approved library • reference artwork')),
        for (final item in items) _catalogueItem(item),
      ])),

    ]);
  }
  Widget _catalogueItem(Json item) {
    final metadata = item['metadata'] as Json;
    final images = <String>{};
    void visit(dynamic v) {
      if (v is Map) {
        if (v['file'] is String) images.add(v['file'] as String);
        for (final child in v.values) { visit(child); }
      } else if (v is List) { for (final child in v) { visit(child); } }
    }
    visit(metadata);
    return ExpansionTile(title: Text(metadata['title'].toString()), subtitle: Text(item['id'].toString()),
      children: [for (final file in images.take(12))
        Padding(padding: const EdgeInsets.all(8), child: SizedBox(height: 65,
          child: assetImage(item['imageDirectory'] as String, file)))]);
  }

}

class Inspector extends StatelessWidget {
  const Inspector({super.key, required this.doc});
  final StudioDocument doc;
  @override
  Widget build(BuildContext context) {
    final node = doc.selected;
    return ListView(padding: const EdgeInsets.all(12), children: [
      Text('Inspector', style: Theme.of(context).textTheme.titleLarge),
      const Divider(),
      if (doc.selectedIds.length > 1) ...[
        Text(doc.selectedIds.length.toString() + ' selected'),
        const Text('Align / distribute'),
        Wrap(spacing: 4, children: [
          for (final edge in AlignEdge.values) OutlinedButton(
            onPressed: doc.busy || !doc.allSelectedEditable ? null : () => doc.align(edge),
            child: Text(edge.name)),
          OutlinedButton(onPressed: doc.busy || !doc.allSelectedEditable || doc.selectedIds.length < 3
            ? null : () => doc.distribute(horizontal: true), child: const Text('Distribute X')),
          OutlinedButton(onPressed: doc.busy || !doc.allSelectedEditable || doc.selectedIds.length < 3
            ? null : () => doc.distribute(horizontal: false), child: const Text('Distribute Y')),
        ]),
      ] else if (node == null) const Text('Select a component.')
      else ...[
        Text(node['name'].toString(), style: Theme.of(context).textTheme.titleMedium),
        Text(node['type'].toString()),
        const SizedBox(height: 8),
        Chip(label: Text(node['editable'] == true ? 'Editable instance' : 'Read-only')),
        BoundsEditor(key: ValueKey((doc.inspection?['revision'], node['id'])), doc: doc, node: node),
        if (node['editable'] == true) Wrap(spacing: 2, children: [
          IconButton(tooltip: 'Duplicate with same bindings', onPressed: doc.busy ? null : () =>
            doc.duplicate(node, nodeRect(node).shift(const Offset(8,8)), doc.inspection!['revision'] as String),
            icon: const Icon(Icons.copy)),
          IconButton(tooltip: 'Move layer forward', onPressed: doc.canReorder(1) ? () => doc.reorderSelected(1) : null,
            icon: const Icon(Icons.arrow_upward)),
          IconButton(tooltip: 'Move layer backward', onPressed: doc.canReorder(-1) ? () => doc.reorderSelected(-1) : null,
            icon: const Icon(Icons.arrow_downward)),
          IconButton(tooltip: 'Remove instance from snapshot', onPressed: doc.busy ? null : () async {
            final revision = doc.inspection?['revision'];
            final approved = await showDialog<bool>(context: context, builder: (c) => AlertDialog(
              title: const Text('Remove this instance?'), content: Text(node['name'].toString()),
              actions: [TextButton(onPressed: () => Navigator.pop(c,false), child: const Text('Cancel')),
                FilledButton(onPressed: () => Navigator.pop(c,true), child: const Text('Remove'))],
            ));
            if (approved == true && revision == doc.inspection?['revision'] &&
              identical(node, doc.selected)) await doc.removeSelected();
          }, icon: const Icon(Icons.delete_outline)),
        ]),
        const Divider(),
        const Text('Binding'),
        SelectableText(node['handle']?.toString() ?? 'None'),
        for (final binding in (node['bindings'] as List? ?? []).cast<Json>())
          ListTile(dense: true, title: Text(binding['alias'].toString()),
            subtitle: Text(binding['value'].toString()),
            trailing: Icon(binding['editable'] == true ? Icons.edit : Icons.lock_outline, size: 16),
            onTap: !doc.busy && binding['editable'] == true ? () async {
              final old = int.tryParse(binding['value'].toString().split(' ').last);
              final candidates = doc.parameters.where((p) => p['index'] == old).toList();
              if (candidates.isEmpty) return;
              final block = candidates.first['block'];
              final chosen = await showDialog<int>(context: context, builder: (_) =>
                ParameterPicker(items: doc.parameters.where((p) => p['block'] == block).toList()));
              if (chosen != null) await doc.editProperty(node, {'op':'setBinding','alias':binding['alias'],'parameter':chosen});
            } : null),
        if (node['definition'] != null) ...[
          const Text('Shared definition (read-only)'),
          SelectableText(node['definition'].toString()),
          SelectableText(node['definitionSource']?.toString() ?? 'Unknown'),
          Text('Direct references: ' + node['definitionReferences'].toString()),
        ],
        if (node['editable'] == true && node['type'] == 'Label') ...[
          const Divider(),
          const Text('Appearance'),
          if ((node['data'] as Json).containsKey('text') && (node['data'] as Json)['type'] == 'Text')
            OutlinedButton(onPressed: doc.busy ? null : () async {
              final value = await showDialog<String>(context: context, builder: (_) =>
                TextPropertyDialog(initial: (node['data'] as Json)['text'].toString()));
              if (value != null) await doc.editProperty(node, {'op':'setLabelText','text':value});
            }, child: const Text('Edit static text')),
          if (!doc.generic) OutlinedButton(onPressed: doc.busy ? null : () async {
            final role = await showDialog<String>(context: context, builder: (_) =>
              ColourPicker(roles: doc.activeRoles));
            if (role != null) await doc.editProperty(node, {'op':'setLabelColour','role':role});
          }, child: const Text('Set colour role')),
          if (doc.generic) OutlinedButton(onPressed: doc.busy ? null : () async {
            final style = (node['data'] as Json)['textStyle'] as Json?;
            final value = await showDialog<String>(context:context,builder:(_) => TextPropertyDialog(initial:style?['colour']?.toString() ?? 'ffffffff'));
            if (value != null) await doc.editProperty(node, {'op':'setLabelColourValue','colour':value});
          }, child:const Text('Set ARGB colour')),
        ],
        const SizedBox(height: 8),
        const Text('Source'),
        SelectableText(node['source']?.toString() ?? 'Unknown'),
        const SizedBox(height: 8),
        if ((node['gates'] as List).isNotEmpty) ...[
          const Text('Conditional handles'), for (final gate in node['gates'] as List) SelectableText(gate.toString()),
        ],
      ],
      const Divider(),
      if (doc.generic && doc.projection != null) OutlinedButton(onPressed:doc.busy ? null : () async {
        final background = doc.projection?['background'] as Json?;
        final focused = background?['focussed'] as Json?;
        final value = await showDialog<String>(context:context,builder:(_) => TextPropertyDialog(initial:focused?['colour']?.toString() ?? 'ff000000'));
        if(value != null) await doc.editBackgroundColour(value);
      }, child:const Text('Set screen ARGB background')),
      const Text('Q-Link map'),
      OutlinedButton(onPressed: doc.busy || doc.projection == null || doc.generic ? null : () =>
        showDialog<void>(context: context, builder: (_) => QLinkEditor(doc: doc)),
        child: const Text('Edit 16 Q-Links')),
      if (doc.livePreview && doc.projection != null) ...[
        OutlinedButton(onPressed: () async {
          final value = await showDialog<int>(context: context, builder: (_) => ParameterPicker(items: doc.parameters));
          if (value != null) doc.selectPreviewParameter(value);
        }, child: const Text('Select simulated parameter')),
        const Text('Simulated Q-Link values'),
        for (final item in ((doc.projection!['qlinks'] as Json?)?['Q-Links'] as Json? ?? {}).entries)
          if (item.value is int && (item.value as int) >= 0) ...[
            Text(item.key + ' · ' + item.value.toString()),
            Slider(value: doc.preview.value(item.value as int),
              onChanged: (v) => doc.setPreviewValue(item.value as int, v)),
          ],
      ],

    ]);
  }
}

class BoundsEditor extends StatefulWidget {
  const BoundsEditor({super.key, required this.doc, required this.node});
  final StudioDocument doc;
  final Json node;
  @override
  State<BoundsEditor> createState() => _BoundsEditorState();
}
class _BoundsEditorState extends State<BoundsEditor> {
  late final List<TextEditingController> controllers;
  @override
  void initState() {
    super.initState();
    controllers = ((widget.node['localRect'] ?? widget.node['rect']) as List).map((v) => TextEditingController(text: v.toString())).toList();
    for (final c in controllers) {
      final value = double.tryParse(c.text);
      if (value != null && value == value.roundToDouble()) c.text = value.toInt().toString();
    }
  }
  @override
  void dispose() { for (final c in controllers) { c.dispose(); } super.dispose(); }
  @override
  Widget build(BuildContext context) {
    final values = controllers.map((c) => int.tryParse(c.text)).toList();
    final enabled = widget.node['editable'] == true && !widget.doc.busy;
    final valid = values.every((v) => v != null) && (values[2] ?? 0) > 0 && (values[3] ?? 0) > 0;
    return Column(children: [
      for (var i=0;i<4;i++)
        Padding(padding: const EdgeInsets.symmetric(vertical: 4), child: TextField(
          controller: controllers[i], enabled: enabled, onChanged: (_) => setState(() {}),
          decoration: InputDecoration(labelText: ['X', 'Y', 'Width', 'Height'][i], isDense: true))),
      FilledButton(onPressed: enabled && valid ? () => widget.doc.editBounds(values.cast<int>()) : null,
        child: const Text('Apply bounds')),
    ]);
  }
}

class Diagnostics extends StatelessWidget {
  const Diagnostics({super.key, required this.doc});
  final StudioDocument doc;
  @override
  Widget build(BuildContext context) => Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
    Padding(padding: const EdgeInsets.all(8), child: Text('Diagnostics • ' + doc.diagnostics.length.toString())),
    Expanded(child: ListView.builder(itemCount: doc.diagnostics.length, itemBuilder: (_, i) {
      final item = doc.diagnostics[i];
      return ListTile(dense: true, leading: Icon(item['severity'] == 'error' ? Icons.error_outline : Icons.warning_amber),
        title: Text(item['message'].toString()), subtitle: Text(item['path'].toString()));
    })),
  ]);
}

class ParameterPicker extends StatefulWidget {
  const ParameterPicker({super.key, required this.items});
  final List<Json> items;
  @override
  State<ParameterPicker> createState() => _ParameterPickerState();
}
class _ParameterPickerState extends State<ParameterPicker> {
  String query = '';
  @override
  Widget build(BuildContext context) {
    final rows = widget.items.where((p) =>
      (p['name'].toString() + ' ' + p['symbol'].toString() + ' ' + p['index'].toString()).toLowerCase().contains(query.toLowerCase())).toList();
    return AlertDialog(title: const Text('Host parameter'), content: SizedBox(width: 480, height: 400, child: Column(children: [
      TextField(autofocus: true, decoration: const InputDecoration(hintText: 'Search parameter'),
        onChanged: (v) => setState(() => query = v)),
      Expanded(child: ListView.builder(itemCount: rows.length, itemBuilder: (_, i) {
        final p = rows[i];
        return ListTile(title: Text(p['name'].toString()), subtitle: Text(p['symbol'].toString()),
          trailing: Text(p['index'].toString()), onTap: () => Navigator.pop(context, p['index'] as int));
      })),
    ])));
  }
}
class TextPropertyDialog extends StatefulWidget {
  const TextPropertyDialog({super.key, required this.initial});
  final String initial;
  @override
  State<TextPropertyDialog> createState() => _TextPropertyDialogState();
}
class _TextPropertyDialogState extends State<TextPropertyDialog> {
  late final controller = TextEditingController(text: widget.initial);
  @override
  void dispose() { controller.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) => AlertDialog(title: const Text('Static text'),
    content: TextField(controller: controller, maxLength: 256, autofocus: true),
    actions: [TextButton(onPressed: () => Navigator.pop(context), child: const Text('Cancel')),
      FilledButton(onPressed: () => Navigator.pop(context, controller.text), child: const Text('Apply'))]);
}
class ColourPicker extends StatelessWidget {
  const ColourPicker({super.key, required this.roles});
  final Json roles;
  @override
  Widget build(BuildContext context) => AlertDialog(title: const Text('Shared colour role'),
    content: SizedBox(width: 400, height: 400, child: ListView(children: [
      for (final role in roles.entries) ListTile(title: Text(role.key), subtitle: Text(role.value.toString()),
        leading: Container(width: 22, height: 22, color: skinColor('ff' + role.value.toString().replaceFirst('#',''))),
        onTap: () => Navigator.pop(context, role.key)),
    ])));
}

class QLinkEditor extends StatelessWidget {
  const QLinkEditor({super.key, required this.doc});
  final StudioDocument doc;

  @override
  Widget build(BuildContext context) => ListenableBuilder(listenable: doc, builder: (context, _) {
    final projection = doc.projection;
    if (projection == null) return const AlertDialog(title: Text('No selected screen'));
    final row = projection['qlinks'] as Json;
    final links = row['Q-Links'] as Json;
    final directions = (projection['qlinkDirections'] as List? ?? []).cast<String>();
    return AlertDialog(title: const Text('Q-Link editor'),
      content: SizedBox(width: 760, height: 500, child: Column(children: [
        Row(children: [
          Expanded(child: Text(projection['name'].toString())),
          const Text('Bank direction: '),
          DropdownButton<String>(value: directions.contains(row['Bank Direction']) ? row['Bank Direction'] as String : null,
            items: [for (final d in directions) DropdownMenuItem(value:d,child:Text(d))],
            onChanged: doc.busy ? null : (v) { if (v != null) doc.setQLinkDirection(v, projection); }),
        ]),
        const Text('Logical slots 1–16. Assignments change the functional layout and require compatibility validation.'),
        Expanded(child: LayoutBuilder(builder: (context, bounds) => GridView.count(
          crossAxisCount: bounds.maxWidth < 550 ? 2 : 4, childAspectRatio: 1.45, children: [
          for (var slot=1;slot<=16;slot++) _slot(context, projection, slot, links['Q-Link $slot']),
        ]))),
      ])),
      actions: [TextButton(onPressed: () => Navigator.pop(context), child: const Text('Close'))]);
  });

  Widget _slot(BuildContext context, Json projection, int slot, dynamic index) {
    final matches = doc.parameters.where((p) => p['index'] == index).toList();
    final label = index == -1 ? 'Unassigned' : matches.isEmpty ? 'Parameter $index' : matches.first['name'].toString();
    return Card(child: Padding(padding: const EdgeInsets.all(4), child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
      Text('Q$slot', style: const TextStyle(fontWeight: FontWeight.bold)),
      Text(label, maxLines: 1, overflow: TextOverflow.ellipsis),
      Wrap(spacing: 2, children: [
        IconButton(tooltip: 'Assign', onPressed: doc.busy ? null : () async {
          final value = await showDialog<int>(context: context, builder: (_) => ParameterPicker(items: doc.parameters));
          if (value != null) await doc.setQLink(slot, value, projection);
        }, icon: const Icon(Icons.link, size: 18)),
        IconButton(tooltip: 'Clear', onPressed: doc.busy || index == -1 ? null :
          () => doc.setQLink(slot, -1, projection), icon: const Icon(Icons.link_off, size: 18)),
      ]),
    ])));
  }
}
