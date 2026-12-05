# Factory preset generation usage

[XPL generator](gen-xpl-presets.py) · [Method and lessons](gen-xpl-presets.KNOWLEDGE.md)

## Update the preset sources

Edit `content/presets/**/*.sbpreset` from the repository root. Add or update the display-name entry in [factory-preset-categories.json](factory-preset-categories.json) when a preset is added, renamed or regrouped. Rebuild the index before the content manifest so the manifest records the new index hash.

```sh
python3 scripts/build-preset-index.py
python3 tools/contentpack/contentpack.py manifest --dir content/presets
python3 tools/contentpack/contentpack.py verify --dir content/presets
```

## Export the MPC Sounds files

The [normal MPC package build](../docs/MPC.md) exports and validates the shared `.xpl` set automatically. To export separately, use Python 3 and set `CHUNKS_DIR` to the current `dump_mpc_chunks` output directory for this preset set.

```sh
preset_out=$(mktemp -d)
preset_count=$(find content/presets -name '*.sbpreset' | wc -l | tr -d ' ')
python3 scripts/gen-xpl-presets.py --chunks "$CHUNKS_DIR" --device xl --out "$preset_out"
python3 scripts/check-xpl-set.py "$preset_out" --expect-count "$preset_count"
```

If you have the native plugin and its dumper, pass `--plugin FILE --dump-tool FILE` in place of `--chunks`. Use a fresh output directory so renamed presets leave no stale exports. Commit the preset sources, index, manifest and category mapping as applicable. The package build produces the `.xpl` files.
