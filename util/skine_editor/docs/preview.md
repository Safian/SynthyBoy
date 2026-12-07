# Component catalogue, palette, preview and Q-Links

[Studio specification](README.md)

## Catalogue

Discover approved metadata and ordering from components/native/catalog-order.json
and each component's catalog.json. Show real img/ images and sizes resolved by
the shared style loader. Derive usable definition/variant lists from the
skin-sync registry and compiled native definitions; extend the existing metadata
only where a draggable variant has no public instance factory. Do not add a
Studio-specific component inventory. Categories: controls, labels, containers,
lists, composite modules, assets and plugin-drawn surfaces. Search by name,
type, variant and binding capability. Show source ownership and dependencies.
Importing a variant references the existing definition or uses its trusted
Python recipe API, with assets and dependencies resolved once. Shared definition
edits show affected instances. Generated definitions and repeating tabs are
locked unless changed through their source owner. Generic native definitions
without catalogue entries appear separately, not as approved SynthyBoy controls.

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

An editor renderer interprets native drawing primitives, not component recipes:
ordered instances, bounds, clipping, text and real fonts, image frames,
visibility conditions, handle remapping and supported state projections. Use
Flutter CustomPainter and Canvas for the drawing projection; InteractiveViewer
and TransformationController for pan/zoom; Draggable/DragTarget for catalogue
drops; pointer gestures for handles. Convert screen coordinates to the native
artboard before snapping. Use Focus, Shortcuts, Actions and a semanticsBuilder
plus accessible inspector/layer tree for keyboard and assistive interaction. Keep exact native integer coordinates,
scale only at presentation. Show host chrome and Q-Link sidebar as separate
profile overlays sourced from SDK/host facts; distinguish tab-local and full
overlay coordinates. Device profile controls safe geometry and generation
specific Q visuals; not arbitrary responsive scaling.

Modes:
- Edit: selection handles, invisible hit regions, ownership, overlap, snap.
- Interactive: simulated values, knob states, list selection and supported
  actions, undo-independent state, Q-Link test matrix; no real DSP/host claims.
- Reference: generated screenshots/reference assets and actual device captures
  at matched states; show which renderer/state produced each image.

The existing C++ overlay implementation is the only source for live graph
and meter rendering. Retain the current host executable and bridge PNG transport
for the first full-page composition implementation. Build it per target OS with
CMake. Only introduce a versioned C ABI/FFI adapter if profiling identifies PNG
transport or process overhead as a material limit; require equivalent render
fixtures and explicit buffer ownership, pixel format, stride and disposal.
Never expose C++ ABI or MPC-specific GPU binaries directly to Dart.
The `synthyboy_skin_preview` host target uses the existing OSC/LFO/ENV/filter
C++ scene producers and `scene_cpu.h`, with the actual shared theme loader.
Filter samples use the engine's `FilterResponse`; OSC/LFO/ENV use deterministic
illustrative state. The canvas toolbar and AI draft dialog expose interactive
component samples; the selected screen determines the preferred graph where
known. State changes request a new PNG on slider release, no polling. This is
not a full overlay composite, hardware GPU shader output, or live DSP. The CPU
reference omits decorative bloom and feedback. The existing mpc-simulator is
not a general native skin renderer. Full-page geometry, routing and unsupported
GPU regions still require the verified overlay adapter; never hand-implement
graphs as Flutter components. Unsupported
native actions and uncertain host behaviours visibly marked. Hardware preview
requires an explicitly selected connected device and installed compatible skin.

### Full-page composition and graph placement

Target contract: derive a display descriptor from the existing C++ owner, with
stable display ID, supported screen/state, native aperture and coordinate space,
allowed size/placement, parameter inputs, actual gesture actions and stacking
constraints. The adapter provides a mapping from stable screen/occurrence identity
to the host view identity; the runtime's current `overlay_layout.json` and owner
geometry remain authoritative. A graph placement in the editor is a requested
rectangle, not proof that the runtime can honor it.

| Placement class | Editor behavior | Export gate |
|---|---|---|
| Fixed | Render in owner rectangle; show locked bounds | Existing verified contract only |
| Contract-dependent | Allow isolated conceptual relocation and state preview | New owner-level layout/routing support and evidence |
| Relocatable verified | Edit within the descriptor's bounds and interaction contract | Validate emitted layout against matching binary/profile |
| Unknown | Opaque placeholder/reference, no invented geometry | No layout-changing deployment |

Full-page preview stages native layers in their original paint order and requests
the existing scene producer for each known display. Use descriptor coordinate
transform and clipping to composite only the owner's display/aperture, retain
transparent alpha and native chrome above/below according to the verified stacking
contract. Do not blindly paint a whole GPU view over native controls. Unknown order
or aperture renders a separate labelled component preview. Avoid approximating
host popup/overlay ordering as verified. Composite cache key includes native and
project revision, display ID, rectangle, render state, theme and renderer version.
On change invalidate only dependent layers; late results from prior revisions or
states are discarded. Native simulation remains independent of actual DSP state.

For future runtime relocation, the same generated layout capability descriptor
must be consumed and version-checked by the matching plugin binary; use existing
discovery and routing ownership rather than a second renderer. Review marker
detection, aperture, pointer coordinate conversion, touch hit regions, parameter
ownership, Q group selection and clipping as one change. Validate stale and missing
descriptor behavior (fall back to the verified fixed layout or block activation,
never route a touch to an arbitrary parameter). Generic plugins cannot promise
arbitrary graph relocation without their own trusted runtime adapter.

Use cached decoded images, viewport culling, memoized definition expansion,
cycle detection and bounded expanded nodes. Preview immediate local geometry;
debounce expensive regeneration, discard stale revisions, offload I/O and
render preparation; repaint only affected projection. Proposed responsiveness
targets (not measurements): drag display 60 fps on reference Mac, immediate
selection under 100 ms, warm single-screen preview under 500 ms. Instrument
with Flutter DevTools timeline events and test a full factory layout.

## Q-Link editor

Show the 16 logical slots in a 4x4 editor linked to the selected
screen. Assign from a searchable parameter table, replace/clear and change bank direction.
Physical mapping, bank copy and drag-to-reorder remain planned. Display parameter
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
