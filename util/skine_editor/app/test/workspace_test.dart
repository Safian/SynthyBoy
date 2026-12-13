// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:synthyboy_skin_studio/document.dart';
import 'package:synthyboy_skin_studio/main.dart';
import 'document_test.dart' show FakeBridge;

void main() {
  testWidgets('workspace opens and shows the empty editor', (tester) async {
    await tester.pumpWidget(ProviderScope(
      overrides: [bridgeProvider.overrideWithValue(FakeBridge())],
      child: const StudioApp(),
    ));
    await tester.pumpAndSettle();
    expect(find.text('SynthyBoy Skin Studio'), findsOneWidget);
    expect(find.text('Open skin folder'), findsOneWidget);
  });
}
