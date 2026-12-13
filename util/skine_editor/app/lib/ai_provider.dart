// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';
import 'tool_bridge.dart';

/// Independent, user-selected OpenAI-compatible text and image endpoints.
/// No implicit provider fallback, redirects, remote image downloads or key storage.
class AiProvider {
  AiProvider(this.base, this.model, this.key);
  final String base, model, key;
  HttpClient? _client;

  Uri endpoint(String operation) {
    final uri = Uri.parse(base.trim());
    final loopback = ['localhost', '127.0.0.1', '::1'].contains(uri.host);
    if (uri.host.isEmpty || uri.userInfo.isNotEmpty || uri.hasQuery || uri.hasFragment ||
        !(uri.scheme == 'https' || (uri.scheme == 'http' && loopback))) {
      throw const BridgeException('Use HTTPS or an explicitly configured loopback HTTP endpoint.');
    }
    if (model.trim().isEmpty) throw const BridgeException('Select an exact model ID.');
    return uri.replace(path: '${uri.path.replaceFirst(RegExp(r'/+$'), '')}/$operation');
  }

  void cancel() => _client?.close(force: true);

  Future<Json> _request(String operation, Json body, {bool includeModel = true}) async {
    final url = endpoint(operation);
    final client = HttpClient()..connectionTimeout = const Duration(seconds: 15);
    _client = client;
    try {
      final request = await client.postUrl(url).timeout(const Duration(seconds: 20));
      request.followRedirects = false;
      request.headers.contentType = ContentType.json;
      if (key.isNotEmpty) request.headers.set(HttpHeaders.authorizationHeader, 'Bearer $key');
      request.add(utf8.encode(jsonEncode({if (includeModel) 'model': model, ...body})));
      final response = await request.close().timeout(const Duration(minutes: 5));
      if (response.statusCode != 200) {
        throw BridgeException('Provider returned HTTP ${response.statusCode}.');
      }
      final bytes = BytesBuilder(copy: false);
      await for (final chunk in response.timeout(const Duration(minutes: 2))) {
        if (bytes.length + chunk.length > 32 * 1024 * 1024) {
          throw const BridgeException('Provider response exceeds size limit.');
        }
        bytes.add(chunk);
      }
      return jsonDecode(utf8.decode(bytes.takeBytes())) as Json;
    } finally {
      client.close(force: true);
      if (identical(_client, client)) _client = null;
    }
  }

  Future<Json> chat(List<Json> messages) async {
    final result = await _request('chat/completions', {
      'messages': messages, 'stream': false, 'max_tokens': 2048,
    });
    final message = (result['choices'] as List).first['message'];
    if (message['content'] is! String) throw const BridgeException('No text response.');
    return {'text': message['content'], 'usage': result['usage']};
  }

  Future<Uint8List> image(String prompt, {bool webUi = false}) async {
    if (webUi) {
      final result = await _request('sdapi/v1/txt2img', {
        'prompt': prompt, 'batch_size': 1, 'n_iter': 1,
        'override_settings': {'sd_model_checkpoint': model},
        'override_settings_restore_afterwards': true,
      }, includeModel: false);
      return base64Decode((result['images'] as List).first as String);
    }
    final result = await _request('images/generations', {
      'prompt': prompt, 'n': 1, if (!model.startsWith('gpt-image')) 'response_format': 'b64_json',
    });
    final encoded = (result['data'] as List).first['b64_json'];
    if (encoded is! String) throw const BridgeException('Image endpoint must return b64_json.');
    return base64Decode(encoded);
  }
}
