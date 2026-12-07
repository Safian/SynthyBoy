# Source formats and shared tool integration

[Studio specification](README.md)

The offline tools live in `util/skine_editor/`: `skin_layout.py`,
`skin_switch.py`, `skin_json.py` and `skin_bridge.py`. Invoke with Python
from a trusted checkout. The compiler and switch share the existing skin
formatter and validator's duplicate-key policy.

## Source layout

Native folder: TUI.json, Q-Links.json, imported definition files and images.
Open either TUI.json or its containing directory; resolve sibling Q-Links and
imports. Native save keeps native layout; native compile is resource passthrough.

Modular folder (existing formatVersion 1):

```
layout.json
tui-common.json
qlinks-common.json
resources/
tab01/
  screen01.json
  screen02.json
tab03/
  screen01.json
```

layout.json contains formatVersion 1 and format "modular". Common files contain
the native root metadata excluding tabs and screen Q-Link map; Program Mode
Q-Links and replacementStrings remain global. The resource tree retains native
relative paths. Screen files contain exactly tui and qlinks; the native position
fields are omitted. Screen title is tui.tabName. The compiler sorts tab*/screen*
lexically, skips empty groups and gaps, and emits contiguous zero-based native
indices and one-based Q-Link indices. Studio creates zero-padded names starting
at 01; existing names including tab0/screen0 are accepted as the compiler does.
Reorder uses transactional renames with collision-free intermediate names.
No tab.json or duplicate registry in the native/modular skin format. Persistent
editor IDs belong exclusively to the `.skinproject` sidecar defined in
[project contract](project-contract.md); they are never emitted into native TUI.
The current snapshot editor uses revision-bound source positions.

CompleteDescription can be split/compiled; PartialDescription remains native
with unsupported editing operations disabled until their semantics are proven.
Ambiguous native+modular folders require explicit choice. Export never
overwrites a source folder. Native output is always derived for modular mode.

Generic imports load the definition files named in `importFiles`. A missing listed file is an error. SynthyBoy package validation also reports any unlisted `defs_*.json` file.

## Lossless compiler

The compiler and fingerprint use the existing skin formatter's ordered pairs,
raw strings and numeric tokens. The validator supplies the allowed-duplicate
policy. Native source is never decoded into a Dart Map; standard JSON decoding
is reserved for bridge DTOs. Native passthrough preserves file bytes;
split/compile preserves the native factory layout's keys, order and tokens.
Snapshot edits and byte-preserving no-op batches are implemented; durable project
save and reopen follow the planned workspace contract.
For a sparse native layout, warn that splitting then compiling compacts positions;
show old/new mapping and require confirmation for semantic changes.

## Bridge

Retain existing CLI commands:

- skin_layout.py split SOURCE OUTPUT
- skin_layout.py compile SOURCE OUTPUT --format auto|native|modular
- skin_switch.py pack / verify / list / switch / recover
- skin-format.py, sync-skin-from-components.py, validate_synthyboy_skin.py

The JSON-lines protocol v1 exposes its implemented operation list through
`capabilities` in `skin_bridge.py`. Requests contain protocolVersion, id, method
and args; responses contain protocolVersion, id, status and result or error.
Validation returns schema/semantic diagnostics, not installation approval,
and accepts native or modular source. Switch and recover remain explicit CLI
operations.

| Operation | Arguments and result |
|---|---|
| inspect | source; layout format, screens, content revision |
| inspectGeneric | skin directory or TUI.json; read-only generic import report, root versions, definitions/assets, Q-Link presence, reference-schema differences, revision; never installable |
| openGeneric | source; draft-only complete inline source matching reference schema, or explicit rejection |
| resolveParameters | optional indices (zero-based SynthyBoy host indices); host block, symbol, engine metadata where available |
| renderProjection | source, tab, screen (zero-based); revision, artboard, ordered expanded nodes, bounds, handles, gates, Q-Links and asset root |
| applyEdits | source, output, revision, tab, screen, edits; new snapshot path, revision, installable=false |
| componentFactory | source; revision and reusable native variants across all pages (source tab/screen/index, definition type and dimensions) |
| colourRoles | canonical shared colour role map |
| exportPalette | source, revision, output; resolved colors.json, no overwrite |
| renderPalette | source, revision, output; native generated artwork, companion palette and diagnostic report |
| inspectArchive | archive; verified metadata, diagnostics, reference compatibility and optional bounded preview |
| scanArchives | directory; desktop package inventory and verification status |
| importArchive | archive, output, format; verified native or modular editable copy |
| exportArchive | source, revision, output and package metadata; verified native archive |
| exportDocument | source, output, revision, format (source or native); verified snapshot export without overwrite |
| createScreens | source, output, revision, screens; append native/modular screens, validate and return positions |
| aiNewScreens | same as createScreens plus catalogueDigest; isolated AI draft for approval |

For the current SynthyBoy path, the parameter index comes from the existing host map reader; engine metadata
comes from docs/params.json. Native-only handles expose their canonical
symbols rather than fabricated display names. No compiler invocation is needed.

The revision is a SHA-256 digest of relative file names and file contents.
Projection, inspection and validation reject a changing document. Edits are atomic batches
published to a new directory, never in-place, and reject stale revisions,
existing output paths and source changes detected during staging. A no-op batch
preserves bytes. The original directory remains available for Undo/Redo.

Supported edit operations are setBounds (index, rect: integer x/y/w/h) for
editable top-level absolute instances and setQLink (slot: 1..16, parameter:
zero-based host index or -1) and setQLinkDirection (direction from schema).
Palette operations setPaletteRole (role, value #RRGGBB), setPalettePreset (preset),
and importPalette (path) update document colors.json in the same snapshot.
Native source stores the palette at its root; modular source stores it in resources/.
Structural edits support duplicateInstance (index,
rect), removeInstance (index), reorderInstance (index, target), insertInstance
(template: tab/screen/index, rect). The factory derives variants from actual
instances of the open document, with protected screen families excluded.
Existing bindings and shared definitions remain intact.
Inspector edits support setBinding (index, alias, parameter) for direct aliases
in the same host block, setLabelText (index, text) and setLabelColour (index, role)
for editable native labels. A duplicate
preserves the native instance's definition and bindings and receives a unique
name; no new component recipe is created. A reorder cannot cross a locked
layer. Structural edits use one operation per batch; multiple setBounds
operations use stable occurrence indices and commit atomically. Generated
page instances, generated tabs and protocol
markers are read-only; expanded definition children are read-only. A batch uses
the source revision and exact occurrence index, not a component name. Shared
definition construction and durable project save are planned in the visual editor.
A Q-Link change is an offline layout change, not an installed compatibility
claim.

The projection uses existing import, rectangle and handle-remap helpers.
Nested definitions and repeats expand in paint order with bounded traversal.
It is static rendering data, not an MPC emulator; unknown native primitives
are marked unsupported. Offline state projection and component GPU fixture
rendering are described in [preview](preview.md); full host/DSP state, shared
definition editing and finer source diagnostics remain planned.

Launch a trusted bundled or explicitly configured versioned Python runtime
and dependencies (Pillow, jsonschema and shared project tooling), no automatic
pip install or shell interpolation. Pass arguments separately using Dart Process.start with runInShell disabled;
use UTF-8 newline-framed JSON via stdio. Resolve executable paths from the
installed tool bundle, never from an imported skin. Drain stdout/stderr
concurrently; handle exit codes and bounded messages.
Build the same Python sources and dependency lock for each desktop OS; ship
a tested runtime for each supported architecture. Bundle the canonical host list and engine metadata with the runtime; no C++
compiler is needed for parameter lookup.
Keep the current isolated request process as the initial workspace transport;
serialize mutating commands in the controller and run heavy render/validation
against isolated snapshots. Introduce a document-scoped persistent worker only
if profiling shows process startup is a material bottleneck; shut it down on
workspace close, never leave an idle global service. Negotiate the same JSON-lines
protocol in either transport. Cancellation
and timeouts terminate owned processes only; deployment transactions are
non-cancellable during commit, recoverable after interruption. Reject protocol
mismatch. No downloaded/imported skin can supply executable recipes. Only the
trusted component repository/tool distribution can execute generators.

## Package and compatibility

The ZIP .skin manifest version 2 carries plugin/id/name/version,
paletteVersion, sourceCommit, listContainer, uiContractSha256 and file hashes.
Version 2 uses an order-preserving fingerprint; version 1 archives are not
accepted. Palette version 1 is exportable but not installable by Skin Switch;
activation requires the independent GPU palette version 2. Native package
layout: manifest.json, colors.json, Plugin Skins/, optional
preview.png. Studio imports the native archive into an editable native
folder or a modular source folder, checking the split/compile fingerprint.
Export compiles either source format into one native archive; editable modular
archives are not implemented. The imported palette and its materialized baseline
are kept as editor-only provenance and excluded from the native package.
Palette drafts must be rendered before packing.
Keep fingerprint algorithms versioned when correcting losslessness; never
accept a mismatched fingerprint simply because an archive is older.

Fingerprint is not an authenticity signature. Validate paths, duplicates
(case-fold and Unicode normalization), links, resource types, independent
compressed/decompressed size limits and decoded image budgets before extraction.
Do not extract to a live installation. Incompatible, invalid, unverified and
compatible are distinct states. Export of experimental layouts is allowed
with explicit diagnostic status; activation is not.

The current Skin Switch is a theme-only compatibility gate: exact functional
UI match, same list container, palette v2, unchanged marker/protocol images.
Geometry, actions, bindings, tab order and Q-Link edits may be valid MPC
layouts yet incompatible with the installed SynthyBoy binary. Do not bypass
this gate. To activate arbitrary layouts, first implement a stable host screen
identity/capability contract and derive overlay rectangles, touch routing and
Q groups from it, then verify both hardware models. Until then the Studio
provides full layout editing/export, but only compatible theme installation.

The shared package gate is also used by the MPC build when an explicit archive
is selected; see [delivery](delivery.md). Reference compatibility is not
hardware installation approval.
