// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'dart:io';
import 'dart:math' as math;
import 'package:material_ui/material_ui.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'document.dart';
import 'tool_bridge.dart';
import 'geometry.dart';
import 'gpu_preview.dart';

Color skinColor(Object? value, [Color fallback = Colors.transparent]) {
  final text = value?.toString() ?? '';
  if (text == '0') return Colors.transparent;
  final parsed = int.tryParse(text, radix: 16);
  return parsed != null && text.length == 8 ? Color(parsed) : fallback;
}

Widget assetImage(String root, Object? name) {
  if (name is! String || name.isEmpty || p.isAbsolute(name)) {
    return const SizedBox.shrink();
  }
  final target = p.normalize(p.join(root, name));
  if (!p.isWithin(p.absolute(root), p.absolute(target))) {
    return const SizedBox.shrink();
  }
  return Image.file(File(target), fit: BoxFit.fill,
      errorBuilder: (_, __, ___) => const SizedBox.shrink());
}

class FactoryDrag {
  const FactoryDrag(this.variant);
  final Json variant;
}

class TemplateDrag {
  const TemplateDrag(this.node, this.revision);
  final Json node;
  final String revision;
}

class SkinCanvas extends StatefulWidget {
  const SkinCanvas({super.key, required this.document});
  final StudioDocument document;
  @override
  State<SkinCanvas> createState() => _SkinCanvasState();
}

class _SkinCanvasState extends State<SkinCanvas> {
  final transform = TransformationController();
  bool showGates = true;
  bool outlines = false;
  bool editMode = true;
  int grid = 8;
  final boardKey = GlobalKey();
  final focus = FocusNode();
  int? pointer;
  Offset? start;
  bool resizing = false;
  Json? gestureProjection;
  Map<String, Rect> original = {};
  Map<String, Rect> draft = {};

  Offset? boardPoint(Offset global, double scale) {
    final box = boardKey.currentContext?.findRenderObject();
    if (box is! RenderBox) return null;
    return box.globalToLocal(global) / scale;
  }

  void clearGesture() {
    pointer = null;
    start = null;
    original = {};
    draft = {};
    resizing = false;
    gestureProjection = null;
  }

  void begin(PointerDownEvent event, double scale, List<Json> visible) {
    final doc = widget.document;
    if ((!editMode && !doc.livePreview) || doc.busy || pointer != null ||
        (event.buttons & kPrimaryMouseButton) == 0) {
      return;
    }
    final point = boardPoint(event.position, scale);
    if (point == null) return;
    focus.requestFocus();
    if (doc.livePreview) {
      final art = (doc.projection!['rect'] as List).cast<num>();
      for (final node in visible.reversed) {
        final param = node['previewParameter'] ?? node['previewMeterPeak'];
        if (param is! int || !['Knob','Button','Slider','Label','Meter'].contains(node['type'])) continue;
        final r = nodeRect(node, local: false).shift(Offset(-art[0].toDouble(), -art[1].toDouble()));
        if (r.contains(point)) {
          doc.selectPreviewParameter(param, toggle: node['type'] == 'Button');
          break;
        }
      }
      return;
    }
    final selected = doc.selected;
    final tolerance = 10 / scale / transform.value.getMaxScaleOnAxis();
    final selection = doc.editableSelection;
    resizing = doc.selectedIds.length == 1 && selection.length == 1 &&
        (selection.values.single.bottomRight - point).distance <= tolerance;
    if (!resizing) {
      String? match;
      for (final node in visible.reversed) {
        final raw = nodeRect(node, local: false);
        final art = (doc.projection!['rect'] as List).cast<num>();
        final rect = raw.shift(Offset(-art[0].toDouble(), -art[1].toDouble()));
        if (rect.contains(point)) {
          match = 'root/${node['topIndex']}';
          break;
        }
      }
      final shift = HardwareKeyboard.instance.isShiftPressed;
      if (shift || match == null || !doc.selectedIds.contains(match)) {
        doc.selectNode(match, toggle: shift);
      }
      if (shift) return;
    } else if (selected == null) {
      return;
    }
    if (!doc.allSelectedEditable) return;
    pointer = event.pointer;
    gestureProjection = doc.projection;
    start = point;
    original = Map<String, Rect>.of(doc.editableSelection);
  }

  void update(PointerMoveEvent event, double scale) {
    if (event.pointer != pointer || start == null) return;
    if (!identical(gestureProjection, widget.document.projection) || widget.document.busy) {
      setState(clearGesture);
      return;
    }
    final point = boardPoint(event.position, scale);
    if (point == null) return;
    final delta = point - start!;
    if (delta.distance < 1 && draft.isEmpty) return;
    setState(() {
      draft = resizing
        ? {original.keys.single: resizeRect(original.values.single, delta, grid)}
        : moveRects(original, delta, grid);
    });
  }

  void finish(PointerEvent event, {bool cancel = false}) {
    if (event.pointer != pointer) return;
    final edits = Map<String, Rect>.of(draft);
    final current = identical(gestureProjection, widget.document.projection) && !widget.document.busy;
    setState(clearGesture);
    if (current && !cancel && edits.isNotEmpty) widget.document.editGeometry(edits);
  }

  KeyEventResult keyEvent(FocusNode _, KeyEvent event) {
    if (event is! KeyDownEvent || widget.document.busy || widget.document.livePreview) return KeyEventResult.ignored;
    if (event.logicalKey == LogicalKeyboardKey.escape) {
      setState(clearGesture);
      return KeyEventResult.handled;
    }
    final delta = <LogicalKeyboardKey, Offset>{
      LogicalKeyboardKey.arrowLeft: const Offset(-1,0),
      LogicalKeyboardKey.arrowRight: const Offset(1,0),
      LogicalKeyboardKey.arrowUp: const Offset(0,-1),
      LogicalKeyboardKey.arrowDown: const Offset(0,1),
    }[event.logicalKey];
    if (delta != null && editMode && widget.document.allSelectedEditable && pointer == null) {
      final step = HardwareKeyboard.instance.isShiftPressed ? 10.0 : 1.0;
      widget.document.editGeometry(moveRects(widget.document.editableSelection, delta*step, 1));
      return KeyEventResult.handled;
    }
    return KeyEventResult.ignored;
  }

  @override
  void didUpdateWidget(covariant SkinCanvas oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (pointer != null && !identical(gestureProjection, widget.document.projection)) clearGesture();
  }

  @override
  void dispose() {
    transform.dispose();
    focus.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final doc = widget.document;
    final projection = doc.projection;
    if (projection == null) {
      return const Center(child: Text('Open a native or modular skin folder.'));
    }
    final art = (projection['rect'] as List).map((v) => (v as num).toDouble()).toList();
    final width = art[2].toDouble(), height = art[3].toDouble();
    if (width <= 0 || height <= 0) return const Center(child: Text('Invalid artboard.'));
    final root = projection['assetRoot'] as String;
    final visible = doc.nodes.where((n) => doc.livePreview ? doc.preview.visible(n) : (showGates || (n['gates'] as List).isEmpty)).toList();
    final background = (projection['background'] as Json?)?['unfocussed'] as Json?;
    return Column(children: [
      Padding(
        padding: const EdgeInsets.all(8),
        child: Wrap(spacing: 12, runSpacing: 4, crossAxisAlignment: WrapCrossAlignment.center, children: [
          Text(projection['name'].toString(), style: Theme.of(context).textTheme.titleMedium),
          Text('${doc.livePreview ? 'Offline live simulation • ' : 'Static projection • '}${width.toStringAsFixed(0)} × ${height.toStringAsFixed(0)}'),
          if (!doc.generic) TextButton.icon(onPressed: () => showDialog<void>(context:context, builder:(_) => GpuPreviewDialog(document:doc)), icon:const Icon(Icons.show_chart), label:const Text('GPU scene preview')),
          FilterChip(label: const Text('Live preview'), selected: doc.livePreview,
            onSelected: (v) { setState(clearGesture); doc.setLivePreview(v); }),
          FilterChip(label: const Text('Palette preview'), selected: doc.previewPalette,
            onSelected: doc.setPalettePreview),
          FilterChip(label: Text(editMode ? 'Edit mode' : 'Pan / zoom'), selected: editMode,
              onSelected: doc.livePreview ? null : (value) => setState(() { clearGesture(); editMode = value; })),
          DropdownButton<int>(value: grid, items: const [
            DropdownMenuItem(value: 1, child: Text('Snap off')),
            DropdownMenuItem(value: 4, child: Text('Grid 4')),
            DropdownMenuItem(value: 8, child: Text('Grid 8')),
            DropdownMenuItem(value: 16, child: Text('Grid 16')),
          ], onChanged: (v) { if (v != null) setState(() { clearGesture(); grid = v; }); }),
          FilterChip(label: const Text('Conditional layers'), selected: showGates,
              onSelected: (value) => setState(() { clearGesture(); showGates = value; })),
          FilterChip(label: const Text('Outlines'), selected: outlines,
              onSelected: (value) => setState(() => outlines = value)),
          IconButton(tooltip: 'Reset zoom', onPressed: () => transform.value = Matrix4.identity(),
              icon: const Icon(Icons.fit_screen)),
        ]),
      ),
      Expanded(child: LayoutBuilder(builder: (context, constraints) {
        final scale = math.min(math.max(1.0, constraints.maxWidth - 24) / width,
            math.max(1.0, constraints.maxHeight - 24) / height);
        return InteractiveViewer(
          transformationController: transform, minScale: 0.4, maxScale: 5,
          panEnabled: !editMode && !doc.livePreview, scaleEnabled: !editMode && !doc.livePreview,
          boundaryMargin: const EdgeInsets.all(300),
          child: Center(child: SizedBox(width: width * scale, height: height * scale,
            child: Focus(focusNode: focus, onKeyEvent: keyEvent,
              child: DragTarget<Object>(
                onWillAcceptWithDetails: (details) {
                  if (!editMode || doc.livePreview || doc.busy || projection['editablePage'] != true) return false;
                  final data = details.data;
                  if (data is TemplateDrag) {
                    return data.revision == doc.inspection?['revision'] &&
                        doc.nodes.any((n) => identical(n, data.node));
                  }
                  return data is FactoryDrag &&
                      data.variant['revision'] == doc.inspection?['revision'] &&
                      doc.variants.any((v) => identical(v, data.variant));
                },
                onAcceptWithDetails: (details) {
                  final point = boardPoint(details.offset, scale);
                  if (point == null) return;
                  final data = details.data;
                  if (data is TemplateDrag) {
                    final r = nodeRect(data.node);
                    doc.duplicate(data.node, Rect.fromLTWH(snap(point.dx, grid), snap(point.dy, grid), r.width, r.height), data.revision);
                  } else if (data is FactoryDrag) {
                    final r = nodeRect(data.variant);
                    doc.insertVariant(data.variant, Rect.fromLTWH(snap(point.dx, grid), snap(point.dy, grid), r.width, r.height));
                  }
                },
                builder: (context, candidates, rejected) => Listener(
                  key: boardKey, behavior: HitTestBehavior.opaque,
                  onPointerDown: (event) => begin(event, scale, visible),
                  onPointerMove: (event) => update(event, scale),
                  onPointerUp: (event) => finish(event),
                  onPointerCancel: (event) => finish(event, cancel: true),
                  child: ClipRect(child: Stack(clipBehavior: Clip.hardEdge, children: [
                    Positioned.fill(child: ColoredBox(color: _previewColour(background?['colour'], const Color(0xff090d19)),
                      child: assetImage(root, background?['image']))),
                    for (final node in visible) _position(node, art, scale, root),
                    if (editMode && !doc.livePreview && grid > 1) Positioned.fill(child: IgnorePointer(
                      child: CustomPaint(painter: GridPainter(grid * scale)))),
                    if (!doc.livePreview) for (final node in doc.selectedNodes) _selection(node, art, scale),
                    if (candidates.isNotEmpty) Positioned.fill(child: IgnorePointer(
                      child: DecoratedBox(decoration: BoxDecoration(border: Border.all(color: Colors.greenAccent, width: 2))))),
                  ])),
                ),
              ),
            ),
          )),
        );
      })),
      if (doc.livePreview) ...[
        if (doc.previewParameter != null) Row(children: [
          Padding(padding: const EdgeInsets.all(8), child: Text('Parameter ${doc.previewParameter}')),
          Expanded(child: Slider(value: doc.preview.value(doc.previewParameter),
            onChanged: (v) => doc.setPreviewValue(doc.previewParameter!, v))),
          Text('${(doc.preview.value(doc.previewParameter)*100).round()}%'),
        ]),
        TextButton(onPressed: doc.resetPreview, child: const Text('Reset simulated state')),
      ],
      Padding(padding: const EdgeInsets.all(8),
        child: Text(doc.livePreview
          ? 'Offline normalized state; supported gates only. Unknown or unset gates remain visible. No DSP or device connection.'
          : 'Palette preview changes unambiguous native colour fields only; image artwork is not regenerated.',
          style: const TextStyle(fontSize: 11))),
    ]);
  }

  Color _previewColour(Object? value, [Color fallback = Colors.transparent]) {
    final doc = widget.document;
    if (doc.previewPalette && value is String && value.length == 8) {
      final map = doc.palette['mapping'] as Json? ?? {};
      final replacement = map[value.substring(2).toLowerCase()];
      if (replacement is String) value = value.substring(0,2) + replacement;
    }
    return skinColor(value, fallback);
  }

  Widget _position(Json node, List<double> art, double scale, String root) {
    final base = nodeRect(node, local: false);
    final owner = 'root/${node['topIndex']}';
    final edited = draft[owner], old = original[owner];
    final box = edited == null || old == null ? base :
      base.shift(edited.topLeft - old.topLeft);
    final rect = [box.left, box.top, box.width, box.height];
    if (rect[2] <= 0 || rect[3] <= 0) return const SizedBox.shrink();
    final data = node['data'] as Json;
    final kind = node['type'] as String;
    final doc = widget.document;
    final parameter = node['previewParameter'] as int?;
    final value = doc.livePreview ? doc.preview.value(parameter) : 0.0;
    Widget content = const SizedBox.shrink();
    if (node['preview'] == 'group') {
      final bg = (node['definitionBackground'] as Json?)?['unfocussed'] as Json?;
      content = ColoredBox(color: _previewColour(bg?['colour']), child: assetImage(root, bg?['image']));
    } else if (kind == 'Image') {
      content = ColoredBox(color: _previewColour(data['colour']), child: assetImage(root, data['image']));
    } else if (kind == 'Label') {
      final style = data['textStyle'] as Json? ?? {};
      final text = data['text']?.toString() ?? (doc.livePreview && parameter != null ? '${(value*100).round()}%' : node['handle']?.toString() ?? '');
      final justify = style['justification']?.toString() ?? '';
      final align = justify.contains('left') ? Alignment.centerLeft :
          justify.contains('right') ? Alignment.centerRight : Alignment.center;
      content = Align(alignment: align, child: Text(text, maxLines: 1, overflow: TextOverflow.clip,
        style: TextStyle(fontSize: math.max(5.0, ((node['fontEm'] as num?) ?? 16).toDouble() * scale),
          color: _previewColour(style['colour'], Colors.white))));
    } else if (kind == 'Button') {
      content = assetImage(root, value >= 0.5 ? (data['onImage'] ?? data['offImage']) : data['offImage']);
    } else if (kind == 'Knob' && data['knobType'] == 'FilmStrip') {
      final frames = data['numFrames'];
      if (frames is int && frames > 0 && frames <= 1024) {
        final frame = doc.livePreview ? doc.preview.frame(parameter, frames, invert: data['invert'] == true) : 0;
        content = ClipRect(child: OverflowBox(
          alignment: Alignment(0, frames == 1 ? -1.0 : -1 + 2*frame/(frames-1)),
          minHeight: rect[3]*scale*frames, maxHeight: rect[3]*scale*frames,
          child: assetImage(root, data['filmStrip']),
        ));
      }
    } else if (kind == 'Slider' && data['sliderType'] == 'TrackAndThumb') {
      final vertical = data['direction'] == 'Vertical';
      final side = math.min(rect[2], rect[3])*scale;
      content = Align(alignment: vertical ? Alignment(0, 1-2*value) : Alignment(2*value-1, 0),
        child: SizedBox(width: side, height: side, child: assetImage(root, data['thumbImage'])));
    } else if (kind == 'Meter') {
      final peak = doc.livePreview ? doc.preview.value(node['previewMeterPeak'] as int?) : 0.0;
      final rms = doc.livePreview ? doc.preview.value(node['previewMeterRms'] as int?) : 0.0;
      final direction = data['direction']?.toString() ?? 'Up';
      content = Stack(fit: StackFit.expand, children: [
        assetImage(root, data['inactiveImage']),
        ClipRect(clipper: MeterClip(peak, direction), child: assetImage(root, data['peakImage'])),
        ClipRect(clipper: MeterClip(rms, direction), child: assetImage(root, data['rmsImage'])),
      ]);
    } else if (kind == 'Knob') {
      content = Stack(fit: StackFit.expand, children: [
        assetImage(root, data['backgroundImage']),
        Transform.rotate(angle: doc.livePreview ? (value-0.5)*math.pi*1.5 : 0, child: assetImage(root, data['foregroundImage'])),
      ]);
    } else if (kind != 'Focus') {
      content = DecoratedBox(decoration: BoxDecoration(border: Border.all(color: Colors.blueGrey)),
        child: Center(child: Text(kind, overflow: TextOverflow.clip, style: TextStyle(fontSize: 10 * scale))));
    }
    return Positioned(left: (rect[0]-art[0])*scale, top: (rect[1]-art[1])*scale,
      width: rect[2]*scale, height: rect[3]*scale,
      child: IgnorePointer(child: DecoratedBox(decoration: BoxDecoration(
        border: outlines ? Border.all(color: Colors.white24, width: 0.5) : null),
        child: ClipRect(child: content))));
  }

  Widget _selection(Json node, List<double> art, double scale) {
    final edited = draft[node['id']];
    final base = nodeRect(node, local: false).shift(Offset(-art[0], -art[1]));
    final r = edited ?? base;
    final editable = node['editable'] == true;
    final handle = editMode && editable && widget.document.selectedIds.length == 1;
    return Positioned(left: r.left*scale, top: r.top*scale,
      width: math.max(0.0, r.width*scale), height: math.max(0.0, r.height*scale),
      child: IgnorePointer(child: DecoratedBox(decoration: BoxDecoration(
        border: Border.all(color: editable ? Colors.lightBlueAccent : Colors.orangeAccent, width: 2)),
        child: handle ? const Align(alignment: Alignment.bottomRight,
          child: SizedBox(width: 9, height: 9, child: ColoredBox(color: Colors.lightBlueAccent))) : null)));
  }
}

class GridPainter extends CustomPainter {
  const GridPainter(this.step);
  final double step;
  @override
  void paint(Canvas canvas, Size size) {
    if (step < 4) return;
    final paint = Paint()..color = Colors.white12..strokeWidth = 0.5;
    for (var x=step; x<size.width; x+=step) {
      canvas.drawLine(Offset(x,0), Offset(x,size.height), paint);
    }
    for (var y=step; y<size.height; y+=step) {
      canvas.drawLine(Offset(0,y), Offset(size.width,y), paint);
    }
  }
  @override
  bool shouldRepaint(GridPainter oldDelegate) => oldDelegate.step != step;
}


class MeterClip extends CustomClipper<Rect> {
  const MeterClip(this.value, this.direction);
  final double value;
  final String direction;
  @override
  Rect getClip(Size size) {
    final fraction = value.clamp(0.0, 1.0).toDouble();
    return switch (direction) {
      'Down' => Rect.fromLTWH(0,0,size.width,size.height*fraction),
      'Right' => Rect.fromLTWH(0,0,size.width*fraction,size.height),
      'Left' => Rect.fromLTWH(size.width*(1-fraction),0,size.width*fraction,size.height),
      _ => Rect.fromLTWH(0,size.height*(1-fraction),size.width,size.height*fraction),
    };
  }
  @override
  bool shouldReclip(MeterClip oldClipper) => value != oldClipper.value || direction != oldClipper.direction;
}
