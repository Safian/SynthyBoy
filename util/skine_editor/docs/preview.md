# Component catalogue, palette, preview and Q-Links

[Studio specification](README.md)

## Catalogue

The [native component catalogue](../../../docs/ui-components/README.md) supplies approved metadata and pictures. Kit insertions reference reusable instances from the open document, with their definition and remaps. The approved artwork browser can show a variant even when that document has no reusable instance for it.

## Palette

The document palette editor supports searchable shared roles, before/after
swatches, #RRGGBB input, individual reset, canonical presets, import/export
and revisioned undo/redo. Native source stores colors.json at its root;
modular source stores it in resources/. Imported files supply role values;
canonical metadata remains in the document. The preview maps only
unambiguous reference colour literals, preserving their alpha. Bitmap art
and ambiguous colour mappings are not falsely represented as fully themed.

Build generated artwork exports a new directory containing Plugin Skins/,
colors.json and render-report.json. The isolated renderer uses the existing
component generators and shared style loader, preserves protocol images,
checks the exact functional UI fingerprint and runs schema validation. The
reference artwork is required as the visual baseline; already-themed or
custom artwork is rejected rather than retinted incorrectly. Hand-kept
images are not regenerated and are explicitly listed in the report.
An editor palette inside Plugin Skins/ is not a materialized package;
Skin Switch rejects it until the separate render/export workflow is used.
Hardware approval is never inferred from a successful export.

## Preview

The offline simulation stores explicit normalized host values independently
of document edits. Direct handles and supported IndexedEnabling/RangedEnabling
gates resolve from the native projection. Unset or unsupported gates remain
visible. Buttons, filmstrip frames, approximate rotating knobs and sliders,
normalized labels and meter layers update locally. No DSP engine, actual
parameter display formatting, dynamic Q proxy routing, full host actions or
hardware connection is emulated.

The Flutter canvas draws ordered native instances and keeps zoom separate from editable bounds. A bitmap or unsupported widget can appear in the projection without an equivalent interactive control.

Build the C++ fixture from the repository root:

```sh
cmake --preset dev
cmake --build --preset dev --target synthyboy_skin_preview
```

The toolbar and AI draft dialog use that executable through the bridge. It runs the existing C++ OSC, LFO, ENV and Filter scene producers with `scene_cpu.h` and the selected theme. Filter uses the engine's `FilterResponse`; the other graphs use deterministic fixture state. Moving a sample slider requests a new PNG on release. The bridge locates the standard build or accepts the trusted `SYNTHYBOY_GPU_PREVIEW` path. The result is a component reference without hardware shader output, host composition, live DSP or device routing.

### Full-page composition and graph placement

The component fixture does not instantiate full-page composition or relocatable GPU input. Use the plugin's [display contract](../../../docs/dsp-knowledge/mpc-display.md) for actual marker, layout and aperture authority.

## Q-Link editor

Show the 16 logical slots in a 4x4 editor linked to the selected
screen. Assign from a searchable parameter table, replace/clear and change bank direction.
Display parameter
symbol, host index, type, unit and mapped control; lookup from canonical host
map and parameter metadata, not manual numeric constants. Native Q-Link
indices are one-based while parameter indices are zero-based. Preserve
Program Mode map and metadata; screen navigation indices come from compiler.

Logical slot ordering follows the source bank direction and target profile.
Do not treat the same logical slot as a universally fixed physical knob on
different MPC generations. The inspector distinguishes slot ID, mapped parameter,
physical mapping (when known), runtime proxy and unassigned state. In a generic
workspace, no canonical SynthyBoy proxy slots or host parameter metadata are
assumed. Copying a bank requires compatible parameter identity and source scope;
otherwise show a mapping review. Unknown assignment semantics are read-only.

SynthyBoy uses dynamic Q proxies: identify the fixed proxy slots and display
their runtime group mapping separately, not as sixteen independent arbitrary
engine assignments. The QGroup and routing code remain authoritative; group
adjacency and generation-specific display come from existing contracts.
Editing a fixed proxy binding or required group is a functional change and
must be marked incompatible until host contract validation proves otherwise.
Generic native layouts may expose direct parameter binding when parameter
metadata is available; without it numbers remain opaque and device deployment
is unavailable. Validate missing rows, duplicates, unknown/out-of-range
parameters, invalid groups and conflicts after reorder.

Reference: [CustomPainter semantics](https://api.flutter.dev/flutter/rendering/CustomPainter/semanticsBuilder.html).
