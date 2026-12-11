# Skin Studio developer checkout

Install a stable Flutter SDK and the desktop toolchain for the target OS, plus Python with Pillow and jsonschema. From this folder:

```sh
python3 bootstrap.py
flutter analyze
flutter test
flutter run -d macos
```

On Windows use `python bootstrap.py` and `flutter run -d windows`. On Linux use `flutter run -d linux`. Bootstrap generates runner directories from the installed SDK without replacing authored files. Pass `--flutter` to select an SDK or `--offline` to use cached Pub dependencies. The macOS development runner uses the trusted checkout and Python subprocess outside App Sandbox. The app has no signed standalone distribution or release entitlements.

The app searches ancestors of its working directory and executable for `util/skine_editor/skin_bridge.py`. Override the path with `SYNTHYBOY_SKIN_BRIDGE` and choose trusted Python with `SYNTHYBOY_PYTHON`. Importing a skin cannot set either executable.

- [Editor workflow](../docs/usermanual/README.md)
- [Offline preview and host target](../docs/preview.md#preview)
- [AI endpoints and input](../docs/ai-architecture.md#provider-api)
- [Package and hardware gates](../docs/delivery.md)
