// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:path/path.dart' as p;

typedef Json = Map<String, dynamic>;

abstract interface class ToolBridge {
  Future<dynamic> call(String method, [Json args = const {}]);
}

class BridgeException implements Exception {
  const BridgeException(this.message);
  final String message;
  @override
  String toString() => message;
}

/// Resolve only the trusted checkout path, never an imported skin's scripts.
String? findBridge() {
  final configured = Platform.environment['SYNTHYBOY_SKIN_BRIDGE'];
  if (configured != null && File(configured).existsSync()) {
    return File(configured).absolute.path;
  }
  for (final start in [
    Directory.current.path,
    p.dirname(Platform.resolvedExecutable),
  ]) {
    var dir = p.absolute(start);
    for (var depth = 0; depth < 16; depth++) {
      final candidate = p.join(dir, 'util', 'skine_editor', 'skin_bridge.py');
      if (File(candidate).existsSync()) return candidate;
      final parent = p.dirname(dir);
      if (parent == dir) break;
      dir = parent;
    }
  }
  return null;
}

/// Each request runs in an isolated process, serialized by the controller.
class PythonToolBridge implements ToolBridge {
  PythonToolBridge({String? script, String? python})
      : script = script ?? findBridge(),
        python = python ??
            Platform.environment['SYNTHYBOY_PYTHON'] ??
            (Platform.isWindows ? 'python' : 'python3');

  final String? script;
  final String python;
  int _sequence = 0;

  @override
  Future<dynamic> call(String method, [Json args = const {}]) async {
    final entry = script;
    if (entry == null) {
      throw const BridgeException('Skin Tool Bridge not found. Launch from the '
          'checkout or configure SYNTHYBOY_SKIN_BRIDGE.');
    }
    final id = ++_sequence;
    final process = await Process.start(
      python, [entry], workingDirectory: p.dirname(entry), runInShell: false,
      environment: {'PYTHONDONTWRITEBYTECODE': '1'},
    );
    final output = process.stdout.transform(utf8.decoder).join();
    final errors = process.stderr.transform(utf8.decoder).join();
    try {
      process.stdin.writeln(jsonEncode({
        'protocolVersion': 1, 'id': id, 'method': method, 'args': args,
      }));
      await process.stdin.close();
      final results = await Future.wait<Object>([
        process.exitCode, output, errors,
      ]).timeout(const Duration(seconds: 90));
      final exit = results[0] as int;
      final stderr = results[2] as String;
      if (exit != 0) {
        throw BridgeException('Tool exited with code $exit: $stderr');
      }
      final lines = (results[1] as String).trim().split('\n');
      if (lines.length != 1 || lines.single.isEmpty) {
        throw const BridgeException('Invalid Tool Bridge response.');
      }
      final response = jsonDecode(lines.single) as Json;
      if (response['id'] != id || response['protocolVersion'] != 1) {
        throw const BridgeException('Tool Bridge response identity mismatch.');
      }
      if (response['status'] != 'ok') {
        throw BridgeException(response['error']?.toString() ?? 'Tool failure.');
      }
      return response['result'];
    } on TimeoutException {
      process.kill();
      throw const BridgeException('Tool Bridge request timed out.');
    } catch (_) {
      process.kill();
      rethrow;
    }
  }
}
