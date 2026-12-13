// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'dart:convert';
import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:synthyboy_skin_studio/ai_provider.dart';

void main() {
  test('independent local text and image API calls', () async {
    final server = await HttpServer.bind(InternetAddress.loopbackIPv4, 0);
    addTearDown(() => server.close(force: true));
    final seen = <String>[];
    server.listen((request) async {
      seen.add(request.uri.path);
      final body = jsonDecode(await utf8.decoder.bind(request).join());
      request.response.headers.contentType = ContentType.json;
      request.response.write(jsonEncode(request.uri.path.endsWith('completions')
        ? {'choices':[{'message':{'content':body['model']}}]}
        : request.uri.path.endsWith('txt2img')
          ? {'images':[base64Encode([1,2,3])]}
          : {'data':[{'b64_json':base64Encode([1,2,3])}]}));
      await request.response.close();
    });
    final base = 'http://127.0.0.1:${server.port}/v1';
    expect((await AiProvider(base, 'local-text', '').chat([{'role':'user','content':'hello'}]))['text'], 'local-text');
    expect(await AiProvider(base, 'local-image', '').image('concept'), [1,2,3]);
    expect(await AiProvider('http://127.0.0.1:${server.port}', 'checkpoint', '').image('concept', webUi:true), [1,2,3]);
    expect(seen, ['/v1/chat/completions', '/v1/images/generations', '/sdapi/v1/txt2img']);
  });
  test('reject remote insecure endpoint', () {
    expect(() => AiProvider('http://example.com/v1', 'model', '').endpoint('chat/completions'), throwsException);
  });
}
