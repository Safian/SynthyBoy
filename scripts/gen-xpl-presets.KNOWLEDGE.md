# How SynthyBoy factory presets are exported

[XPL generator](gen-xpl-presets.py) · [Usage](gen-xpl-presets.USAGE.md)

## Method

Each editable `.sbpreset` in `script/src/presets/` stores a preset's metadata and plugin state. The pack generator copies those files and writes the index and manifest in `content/presets/`. SynthyBoy uses the generated index for its preset list and loads the preset file when selected. The MPC Sounds browser has its own `.xpl` representation. The dumper asks the plugin for its state through VST2 `effGetChunk`. The exporter packages that same state in the host's bank and XML format. [Index builder](build-preset-index.py) · [Package layout](../docs/MPC.md)

## Lessons

- **Keep the state writer in the plugin.** Exporting the plugin's own state avoids a second serializer drifting as the preset format changes.
- **Check names and grouping before shipping.** The exporter matches display names to the group map and writes numbered, filesystem-safe filenames. Names that collide after sanitizing are rejected. The MPC derives its Sounds groups from those filenames. [Host preset lists](../docs/dsp-knowledge/skin-host-behaviour.md#preset-lists-of-the-host-one-source-the-presets-folder-key-61)
- **Validate the set as well as the individual files.** The build checks the total against the preset source count and validates the exported files. Reusing an old chunk dump can still export old state for a preset whose name stayed the same. Generate chunks from the preset sources being released. [Export gate](build-mpc.sh) · [Set validator](check-xpl-set.py)
