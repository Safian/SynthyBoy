# Factory preset generation usage

[XPL generator](gen-xpl-presets.py) · [Method and lessons](gen-xpl-presets.KNOWLEDGE.md)

## Update the preset sources

Edit `script/src/presets/**/*.sbpreset` from the repository root. Add or update the display-name entry in [factory-preset-categories.json](factory-preset-categories.json) when a preset is added, renamed or regrouped. Regenerate `content/presets/` to copy the sources and refresh the index and manifest.

```sh
python3 script/gen-preset-pack.py
python3 script/gen-preset-pack.py --check
```

## Export the MPC Sounds files

The [normal MPC package build](../docs/MPC.md) exports and validates the shared `.xpl` set automatically. To export separately, use Python 3 and set `CHUNKS_DIR` to the current `dump_mpc_chunks` output directory for this preset set.

```sh
preset_out=$(mktemp -d)
preset_count=$(find script/src/presets -name '*.sbpreset' | wc -l | tr -d ' ')
python3 scripts/gen-xpl-presets.py --chunks "$CHUNKS_DIR" --device xl --out "$preset_out"
python3 scripts/check-xpl-set.py "$preset_out" --expect-count "$preset_count"
```

If you have the native plugin and its dumper, pass `--plugin FILE --dump-tool FILE` in place of `--chunks`. Use a fresh output directory so renamed presets leave no stale exports. Commit the edited sources, regenerated pack and category mapping as applicable. The package build produces the `.xpl` files.
