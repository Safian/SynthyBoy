# Validation, deployment and implementation plan

[Studio specification](README.md)

## Validation and diagnostics

Incremental editor checks are projections of shared tooling results, not a
second validation implementation. Validate on import, after a committed edit
(debounced), before export and before install. Full pipeline:
lossless syntax -> imports and resource integrity -> shared compiler ->
MPC schema/semantic validator -> generated-source consistency -> package
verification -> installed binary compatibility. Generic MPC editing uses
generic SDK/schema checks separated from SynthyBoy-specific rules; a generic
skin must not be forced to contain SynthyBoy surfaces. Existing validator
must expose machine-readable diagnostics instead of parsing console text.

Diagnostics include error/warning/unproven/incompatible status, device profile,
affected file, screen, layer, explanation, and safe fix if applicable. Errors
block deployment, unproven conditions require evidence; a schema-only pass
never enables Install. Validate node budgets with repeats, bounds/clipping,
touch overlap and ordering, required markers, import cycles, images and
filmstrip frames, palette/list consistency, parameter aliases and actions.
Existing device-specific rules and measured references are in
[skin host behaviour](../../../docs/dsp-knowledge/skin-host-behaviour.md) and
[component rules](../../../components/AGENTS.md); do not copy limits into Dart.

## Deployment

The desktop package manager imports, verifies, browses and exports .skin
archives, including metadata, preview and compatibility diagnostics. Only one
selected native skin and its companion palette belong in an MPC release;
the desktop package collection is not copied to the device.
The release builder accepts an optional verified archive via
`scripts/release-candidate.sh --source-url URL --skin-archive FILE`.
Both architectures use the same shared reference compatibility gate and
canonical palette validation. The installed-binary Skin Switch version gate
is separate from the release build.
Device deployment from the application is not implemented.
A future skin-only installer must reuse the shared switch transaction and
existing deployment tooling, with an explicitly selected target.

Preflight reads installed metadata, fingerprint, palette/list mode and pending
transaction state. Show exact target and changes. Require explicit confirmation
that host/plugin has stopped; --stopped is an operator assertion, not detection.
If stopped state is uncertain, block activation. Stage and verify bytes before
switch. Do not modify VST, sizes.json, projects, factory content or presets.
Use existing switch rollback/recover; do not launch or restart the host
automatically after a failure. Cancellation is allowed before transaction
commit only. A successful switch requires verified new settings, skin and
palette; return status and logs. Restart/reopen explicitly and validate on
hardware. Strengthen shared transaction durability and test interruption
before claiming power-loss-safe installation. Keep recovery available before
any new switch.

## Current implementation

The Flutter workspace source lives in `util/skine_editor/app/`; the developer
bootstrap generates platform runners. The controller uses the shared bridge
for opening, static projection, revisioned bounds/structural edits, history,
validation and export. Palette roles, artwork export, Q-Link assignment and
offline normalized state are implemented in the interface. Native/modular package
import, archive export, folder inventory and the shared release gate are implemented. The canvas supports drag, resize, grid snapping, group
selection and alignment, reusable instance insertion and layer ordering.
Dart unit/widget tests are supplied; platform build and runtime verification
are required before the stage can be declared complete.

## Implementation sequence

For the new generic workflows, the W1–W5 sequence and exit gates in
[workflows](workflows.md#implementation-order-and-exit-gates) are the feature
delivery authority. W1 implements [project contract](project-contract.md) before
dashboard/refactor; W4 implements [design system](design-system.md) asset slots.
The stages below describe the original editor foundations and independent hardware
release work, not a competing backlog. AI stages are owned by [AI acceptance](ai-acceptance.md).

| Stage | Deliverable and exit gate |
|---|---|
| 0 | Integrate actual compiler/switch sources as reviewed code, shared lossless parsing/fingerprint, structured tool bridge, full native/modular round-trip fixture; no GUI duplication |
| 1 | Flutter Desktop document shell, native/modular open, source tree, read-only canvas, multi-window, safe save/undo tests |
| 2 | Drag/drop, geometry, layer inspector, source ownership, catalogue instances, tab/screen editing, source/preview synchronization |
| 3 | Palette role editing, shared recipe regeneration, Q-Link inspector and interactive state preview; protect markers and proxy groups |
| 4 | Full diagnostics, native export, .skin archive manager, modular compile/pack integration and generic/native passthrough |
| 5 | Local skin switch and recover, then explicit device deployment; validate on Key 61 and XL, platform-specific signed distribution |
| 6 | Separate plugin host layout capability contract enabling geometry/navigation/binding changes on hardware; not a relaxation of compatibility gating |

## Desktop portability and packaging

Build and test on each target OS using its own supported Flutter toolchain.
The shared Python tools must run without Bash, POSIX-only mv semantics or
hard-coded executable paths; isolate OS filesystem and device transport
differences behind adapters. Test atomic replacement, case-sensitive and
case-insensitive names, Unicode, spaces, Windows path length, locked files,
permissions and removable media on actual target filesystems. Use the existing
skin-switch transaction, not per-OS copies. Never assume a remote device can
execute the desktop Python runtime; capability-check available target-side
tools, and offer offline media export if activation is unavailable.

Ship Flutter app, trusted Python runtime and shared tools, dependency notices,
and any verified C ABI renderer library for each OS/architecture. Pin the
Flutter/Dart SDK and Python dependencies; only include canonical generated
component metadata/assets needed by the app. macOS: signed notarized app;
Windows: signed installer; Linux: packaged distribution with dependency
manifest and checksums. No developer compiler or Python installation should
be required for routine use. Maintain CI for macOS, Windows and Linux: analyze,
unit/widget tests, shared Python fixtures, integration tests and release
builds on each platform. A platform is not release-ready on the strength of
another platform's successful build.

## Tests and acceptance

Dart unit tests for document commands, transforms, snap, reference ownership,
undo/redo, stale revisions, source conflicts, bridge protocol and diagnostics;
Flutter widget and integration tests for open/save, keyboard alternatives, drag, inspector, multi-window,
preview, Q-Link changes and disabled install. Existing Python tests remain the
authority for compiler, component sync and package transactions. Add fixtures
for documented duplicate widget keys, member ordering, unknown widget
properties, shared definitions, sparse and lexically named groups, native
PartialDescription, missing Q-Link rows, missing assets, unsafe archives,
case-sensitive names, interrupted multi-file save and recovery. No-op import
and save byte-identical; modular compile semantic equivalence for contiguous
native layout; sparse reindex explicitly disclosed. Check actual factory skin,
not only tiny samples. Unknown unsupported fields survive unrelated edits.

Preview image comparisons use real recipe assets, existing overlay test
rendering and device screenshots; tolerate documented font/host differences,
not silently. Stress repeated drag, large filmstrip sets and full screen tree.
Validate current component sync and skin checks after integration. Test
package tampering and interruption at each filesystem transition using test
directories; never run destructive integration tests against live MPCs.

Hardware acceptance: on Key 61 and XL, install compatible theme, reopen,
verify representative screens, all navigation, markers, Q-Link groups,
list modes, touch, overlay palette and unchanged audio/presets; switch back,
check exact restore and recovery. Layout-changing output remains non-installable
until Stage 6 has independent hardware acceptance. No device operation is
performed by this specification.

Release gates: clean reproducible app build, signed tool distribution and
dependency notices, tests green, no duplicate component/style/parameter
sources, versioned protocol compatibility, tested rollback, transparent
preview fidelity and documented supported host profiles.

### Release classification

Use three independent deliverables, with explicit labels in the UI and documents:

| Deliverable | Required evidence | Not implied |
|---|---|---|
| Editor project/draft | Valid workspace, reopen/history and approved editor transaction | Native or hardware compatibility |
| Native folder export | Successful compiler, lossless/coverage and dependency validation for the selected operation | Deployable binary or supported hardware layout |
| Deployable package | Matching plugin identity, verified runtime/layout contract, target-specific compatibility and release gate | Compatibility with arbitrary other firmware or device |

First release scope is the existing editor plus supported complete-layout generic
inspection/editing and verified native-folder export, dashboard/refactor/variation
flows only where their W gates pass. Unsupported formats remain read-only, with
explicit explanations. Do not block an offline editor release solely because a
cloud AI provider, arbitrary GPU relocation, generic install workflow or template
marketplace is not implemented. Do not advertise these missing capabilities as
available. W5 platform distribution requires actual builds and runtime checks;
until then label it developer checkout, not ready-to-install desktop product.

The published compatibility table is keyed by editor release, adapter version,
supported source format, operation, plugin/binary identity and device profile.
Each entry has a verified test/evidence reference or explicit unverified status.
Read-only support is not editable support; native export support is not hardware
installation support. Use the same table to gate features, user manual claims
and release notes. Do not maintain a duplicate manually inferred feature list.

### Concrete acceptance fixtures for W1–W5

Use small original synthetic SDK fixtures to exercise edge cases and a real
factory workspace to exercise scale. Real foreign-plugin fixtures must be
user-provided or appropriately licensed; never redistribute third-party skins
without permission. Tests assert semantic properties and precise diagnostics,
not model wording or visual taste. The following gates refine the milestone
acceptance in [workflows](workflows.md), not a separate backlog.

| Milestone | Required scenario | Pass condition |
|---|---|---|
| W1 | Generic plugin with numeric handles overlapping SynthyBoy indices | No SynthyBoy metadata, bindings, owner rules or installation status leak into its inventory |
| W1 | Inline, named-root, partial, sparse and missing-resource sources | No-op output preserves known source semantics; unsupported edits disabled with explicit diagnostics |
| W1 | Nested aliases, repeated instances, conditional gate, unknown action | Correct effective identity for supported cases; exact raw token and incomplete evidence for unknown cases |
| W1 | Interrupt at each staged revision/head publication boundary | Reopen previous or new complete revision only; no mixed head/history or corruption |
| W1 | External modification, two writers, branch undo/reopen | Conflicts visible; original remains immutable; selected branch and logical IDs survive |
| W2 | First group with/without free capacity, leading group alternative | Dashboard `(0,0)`, map and Q rows correct, old parameter identities preserved, target limits checked |
| W2 | Clone compound control with shared dependency; opaque navigation | Full dependency closure and editable clone only when portable; opaque reference blocks compatible release |
| W3 | Cross-page move, shared definition edit, intentional removal | Coverage report distinguishes changed context/read/write roles; explicit approval preserves required functions |
| W3 | Partial AI batch failure and manual edit during generation | No partial publication, stale approval rejected, manual work remains intact |
| W4 | Background, icon, stateful filmstrip and protected marker | Validated slot candidates; wrong frame/alpha/state rejected; protected bytes unchanged |
| W4 | Multiple alternatives from one base, then variant comparison | Independent immutable revisions and exports; no hidden binding changes in re-theme |
| W5 | Complete three tutorials with mock AI and keyboard only | User reaches reviewed export without keys, model charges, device changes or hidden prerequisites |
| W5 | Actual platform build, packaged tools and app restart | Offline editor starts on supported OS; no developer runtime installation needed; persistence/recovery passes |

For visual regression compare known native states and existing C++ component
fixtures at matched scale, palette and geometry. Full overlay composites require
matching owner/stacking evidence from [preview](preview.md). Do not replace the
comparison with a model's assessment. Test unknown preview states explicitly.
Performance instrumentation reports cold import, warm page switch, cached and
uncached render, drag frame timing, peak resident memory, candidate staging and
export time. Use the responsiveness targets in preview.md as proposed goals,
record device/toolchain and input size, and report failures; no hard performance
claim before measurement. For AI, use the scenario and budget gates in
[AI acceptance](ai-acceptance.md); offline/mock tests must be deterministic.

## Design review findings

- Compiler and switch are integrated as offline tools. The bridge exposes only
  implemented operations, including revisioned bounds/Q-Link editing and static
  render projection; activation integration remains planned.
- Lossless duplicate-key handling and ordered fingerprinting are mandatory.
- Exact UI fingerprint precludes arbitrary layout activation today.
- Component regeneration requires source ownership and isolated theme inputs;
  changing generated skin JSON directly violates the existing generator contract.
- Preview cannot promise host runtime equivalence without hardware/reference
  validation, especially graph overlays and unsupported widgets.
- Existing switch requires stopped-host confirmation and has limited crash
  durability; do not promise hot swap or power-loss safety.
- Existing install scripts have developer-specific connection assumptions;
  the GUI must not silently inherit insecure host trust defaults.

### Workflow architecture review

| Risk or conflict | Resolution and required evidence |
|---|---|
| Generic source interpreted through SynthyBoy map | Adapter identity and foreign fixture are W1 blockers; unknown handles remain opaque. |
| Native indices used as persistent IDs | Project sidecar stable IDs and derived position map; move/clone/reopen fixture. |
| Save in place conflicts with immutable import | Staged immutable revisions and recoverable head; interrupted-save tests. |
| Dashboard shifts navigation or overlay routing | Atomic mapping and separate compatibility evidence; block opaque remaps from deployment. |
| Re-theme changes functional state | Slot contract and functional fingerprint diff; protected graphics and coherent frames. |
| AI self-review approves its own design | Deterministic diagnostics first, bounded revisioned corrections, explicit human approval. |
| Preview mistaken for working hardware | Independent fidelity and compatibility axes; unsupported and fixture labels. |
| Tutorial or model success substitutes for release test | Offline tutorial fixtures, platform builds and per-plugin/device acceptance remain independent. |

These are design resolutions, not implementation evidence. No claim of universal
plugin, SDK, model or platform support until the linked gates pass.
