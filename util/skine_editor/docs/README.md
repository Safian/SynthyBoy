# SynthyBoy Skin Studio — product and architecture specification v0.0.1

Status: offline tool foundation, revisioned document bridge and Flutter v0.6
workspace, visual editing and package management source implemented. Desktop build and runtime verification require
a Flutter SDK. See [application instructions](../app/README.md).

[User manual](usermanual/README.md) · [Dashboard, TUI refactor and variation workflows](workflows.md).

The [project and adapter contract](project-contract.md) defines persistent editing,
identity, inventory and transactions; the [design system and guided workspace](design-system.md)
defines visual quality, asset approval, variants, templates and tutorial interaction.

## Product

Cross-platform Flutter Desktop document editor for standalone MPC skins, with SynthyBoy as
the initial plugin target. It edits native MPC TUI layouts and modular layout
sources without requiring conversion. No desktop VST host, DSP editor, new
component builder, web UI or on-device compiler. General MPC plugin editing is a
target, not an established compatibility claim: the current document projection,
parameter map and validation include SynthyBoy-specific assumptions. See
[generic workspace milestones](workflows.md#implementation-order-and-exit-gates).

The app is a developer tool in `util/skine_editor/app/` (Flutter project,
AGPL-3.0-or-later), not a dependency of the plugin or MPC build. The primary target is macOS on
Apple Silicon; Windows and Linux are supported desktop release targets from
the same Dart codebase. Pin a stable Flutter/Dart SDK and its dependency lockfile
at implementation time; target macOS 15+, Windows 10/11 x64 and Ubuntu 22.04/24.04
LTS x64 initially, subject to the pinned SDK's supported platform matrix.
Other desktop architectures require their own release verification. Mobile
and browser builds are out of scope. No cloud service is required.

Flutter owns the editor chrome and drawing projection. Native platform code
is limited to operating-system adapters (window lifecycle, file dialogs,
secure storage, filesystem permissions and distribution). Use direct desktop
distribution with platform-appropriate signing and packaged tool dependencies.

## Workspace

Three resizable regions, with a collapsible bottom drawer. The editor chrome is
consistent across desktop platforms, distinct from the MPC skin being edited.

| Region | Contents |
|---|---|
| Toolbar | Open/New, format, undo/redo, Edit/Preview, zoom, device profile, Validate, Export, Install |
| Left | Tabs and screens (hierarchical), layer tree, searchable Components and Assets libraries |
| Centre | MPC artboard with clipping, grid, rulers, selection, snap guides and page navigation |
| Right | Inspector: geometry, appearance, binding, actions, state, definition ownership; multi-selection common properties |
| Bottom | Problems, build log and Q-Link matrix; click any diagnostic to locate its source |

Multiple document windows, native shortcuts, autosave, recent files, Reveal in
the system file manager, command menus, contextual actions and keyboard-accessible alternative
to every drag. Settings hold user preferences and device profiles, never skin
data. The application appearance follows system preferences; skin appearance is
independent. Empty, loading, invalid, read-only and unavailable-tool states are
explicit.

### Editing

Drag a catalogue variant to create a native definition instance, never a
Flutter lookalike. Move, resize where supported, duplicate instances, select
multiple, align, distribute, reorder paint order, group selection, lock/hide
editor layers, copy/paste and keyboard nudge. Snap in integer native pixels to
grid, sibling edges/centres and safe boundaries. Document coordinates do not
change when zooming. Pointer movement updates ephemeral geometry; completing
a gesture produces one undoable command. Escape cancels; one undo restores
the entire operation including resource references. Grouping must not silently
introduce a host component or change the paint order.

The inspector distinguishes instance edits, shared definition edits affecting
all instances, and generated components whose owner is a recipe/table row.
Generated fields are read-only until edited through the shared recipe input.
Unknown native widgets are opaque, retain original data and show an explicit
placeholder. Raw JSON inspection/editing is optional but uses the same edit
transaction and validation, not a second document model.

Tab/screen operations: add, rename, duplicate, move, reorder, delete (confirm
affected bindings), preview native indices before export. Shared definitions
are reused; references and assets are removed only after reachability review.
Native tab order and explicit native indices are retained unless the user
requests a navigation-changing operation. Modular ordering follows the compiler,
not an independent Studio ordering algorithm.

## Source-of-truth architecture

```mermaid
flowchart TD
  UI[Flutter Desktop workspace] --> Session[Document session and commands]
  Session --> Adapter[Layout tool bridge]
  Session --> Preview[Read-only render projection]
  Adapter --> Compiler[Skin Layout compiler]
  Adapter --> Library[Existing component recipes and tokens]
  Adapter --> Validator[Existing skin validator]
  Adapter --> Switch[Skin Switch pack and transaction]
  Compiler --> Staging[Native staging output]
  Library --> Staging
  Staging --> Validator
  Validator --> Switch
```

| Fact | Authoritative source |
|---|---|
| Native layout grammar | `schemas/skin-tui.schema.json`, `schemas/skin-qlinks.schema.json`, SDK and existing host findings |
| Components, images | `components/native/`, each recipe and catalogue metadata, `native/skin-sync.json`, `skin/defs_*.json` |
| Style | `components/colors.json`, `components/sizes.json`, shared `components/style.py`; project palette copy is theme input, not code |
| Host parameter numbers | `shell-mpc/host_list.inc` through `components/native/host_params` / host-param tools |
| Runtime graph geometry and behaviour | `shell-mpc/ui/`, `shell-mpc/overlay/`, existing host-side contract |
| Layout conversion and ordering | Existing Skin Layout compiler |
| Package format and activation | Existing Skin Switch |
| MPC validation | `scripts/validate_synthyboy_skin.py`, generator sync checks and hardware evidence |

Dart feature modules: app (workspace, commands), document (session, selection,
undo, source locations, unsaved edits), canvas (layout projection, hit-testing
and edit handles), inspector, library, qlinks, diagnostics, tool_bridge
(process orchestration), deployment (presentation and explicit authorization),
and platform (OS integration). Riverpod manages document-scoped immutable
state; keep transient pointer/zoom state local to the canvas. Use asynchronous
I/O and isolates for CPU-heavy Dart preparation; UI updates stay on the UI
isolate. No second document database, JSON DSL or component-specific Dart
drawing recipes. Derived caches are disposable.

Use one platform-independent workspace controller for folder documents and
existing checkout/native directories. Multiple document sessions use tabs;
separate windows may be provided via a tested cross-platform window adapter.
File selection, reveal, native menu integration and security-scoped bookmarks
where required belong to the platform adapter. Never wrap or rename existing
plugin folders silently.
Persistent Save and Save As follow the [workspace contract](project-contract.md#workspace-format):
immutable imported source, staged revisions and recoverable head publication.
Editor selection, zoom and expansion remain external per-workspace state.

See [formats and tool integration](formats.md), [preview and component system](preview.md)
and [delivery and verification](delivery.md).

Optional AI design extension: [product contract](ai-design.md),
[technical architecture](ai-architecture.md), [implementation and acceptance](ai-acceptance.md).
The AI assistant uses the same native and GPU component owners and edit/validation
pipeline as the manual editor. Initial registry, retrieval and advisory model/image
connections, selected-screen proposal/approval and new tab/screen creation are
implemented. GPU scene component previews use the existing C++ CPU reference
renderer; full overlay composition and live DSP state remain planned.

## External references

- [Flutter Desktop](https://docs.flutter.dev/platform-integration/desktop)
- [Flutter supported platforms](https://docs.flutter.dev/reference/supported-platforms)
- [Flutter integration tests](https://docs.flutter.dev/testing/integration-tests)
- [Dart C interop](https://dart.dev/interop/c-interop)
- [MPC SDK UI reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md)
- [MPC SDK UI guide](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-guide.md)
- [Open MPC workflow](https://open-mpc.github.io/workflow.html)
