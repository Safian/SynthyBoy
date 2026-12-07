# Dashboard, TUI refactor and skin variation workflows

[Product specification](README.md) · [User manual](usermanual/README.md)

Shared data, identity and transaction rules: [project contract](project-contract.md).
Visual tokens, slot lifecycle, variant comparison and wizard behavior:
[design system](design-system.md).

## Scope and implementation status

The same editor, lossless document model, compiler, preview and revisioned
transactions serve all three workflows. Current implementation supports editing
existing screens, appending screens, reusable native instances, palette editing,
reference artwork regeneration, AI drafts and component fixture previews.
The workflows below extend these capabilities; generic plugin discovery, front
insertion, complete refactoring and arbitrary asset replacement are not implemented.

W1a initial import report is implemented as `inspectGeneric`: native TUI folder
or TUI.json (Q-Links optional), and complete modular source via the existing
compiler. It shares import resolution and the reference schema, separates
reference-schema differences from generic structural diagnostics, reports
screens/root versions, imported definitions, known image references and Q rows.
The separate `openGeneric` draft editor permits complete inline sources matching
the supported reference schema, native with optional Q-Links or complete modular.
Shared projection/transaction operations support geometry, labels, direct ARGB
label/background colours, reuse/duplicate/remove/reorder existing known instances,
and append screens without changing original indices. Source bindings are preserved;
parameter retargeting, AI, GPU routing and SynthyBoy palettes/packages are disabled.
Named-root/partial and unsupported schema variants remain inspection-only. Full SDK
schema coverage, stable inventory and verified foreign parameter metadata remain W1 work.

## Plugin workspace and capability discovery

Import a directory/package or TUI.json with referenced resources and Q-Links.json
when available. Optional developer-supplied parameter metadata, plugin manifest,
component descriptions and screenshots enrich the workspace. Inspect declared
plugin identity and ask the user to resolve ambiguity. A TUI alone reveals exposed
controls, handles, bindings and navigation; it cannot reveal every internal DSP
function or the meaning/type/range of an undocumented handle. No binary execution
or assumption that opaque parameters have SynthyBoy identities.

Split the existing validation boundary: generic SDK schema and resource integrity,
then plugin-specific rules via identity-selected adapter. The current validator
includes SynthyBoy-specific generated families, list modes and marker contracts;
these must not reject other valid plugins. Generic source must preserve unknown
fields and unresolved handles, and report missing resources rather than silently
substituting a SynthyBoy definition. Keep the native compiler and ordered pairs.
The SDK also describes named-root tab versions 2/3 and PartialDescription's
per-repeated-tab parameter offset; the current inline v1 editor and complete-layout
compiler must be extended with those documented semantics before general editing.
PartialDescription without verified expansion is explicitly partial/read-only.
A missing Q-Link file disables Q-Link
editing; it does not invent assignments.

The inventory is derived from the same import resolver and render projection,
not another parser. Collect all screens and stable occurrence references, native
definitions/dependencies, actions, parameter aliases and resolved handles, labels,
visibility conditions, shared assets, Q-Link slots and known plugin-drawn surfaces.
Track source identity, ownership, parameter type/role where supplied, and confidence.
Present an overall function browser and per-screen function browser with filters
for category, parameter, widget type, location, usage and unknown/broken references.
Duplicate occurrences of one parameter may be grouped without losing context-specific
bindings. A control may use several parameters or actions: clone the functional
instance with the full remapping and dependency closure, not just its image.
An incomplete inventory must never be labelled complete. For SynthyBoy, supplement
from the canonical host parameter map and engine metadata; for other plugins,
only use supplied authoritative parameter data and observed UI references.

## Workflow A — Dashboard for an existing plugin

Entry point: **Create dashboard** after import. Choose a purpose (performance,
mixing, sound design, favourite controls, track-specific setup or custom), target
device and existing function set. Search the inventory and drag functional control
instances onto the new artboard, or click to insert. Display name, original screen,
parameter/action identity, preview and binding confidence. Filter out infrastructure
and unsafe-to-transplant actions by default; explain nonportable controls.

Dashboard must be native position `(0, 0)`. Default to inserting a screen at the
front of the first tab group if capacity permits; offer a dedicated leading tab
when desired or necessary. Respect the declared target's supported navigation and
the existing schema. Build an explicit old-to-new position map, update native
function-key/sub-screen indices and one-based Q-Link rows in the same transaction,
and preserve relative order and functional identities of all old screens. For
modular source, rename/reorder only via staged compiler-compatible paths. Resolve
known navigation actions with the same mapping; block or flag opaque references,
never silently remap unknown action payloads. Existing overlay discovery, marker,
aperture and touch routing contracts need a plugin-specific compatibility check.
Do not change existing plugin binaries or projects. If there is no verified free
navigation capacity, permit exploratory drafts but not hardware approval.

### Front insertion transaction

The baseline operation is `createDashboard` (proposed command in the shared
editor protocol). Input: project/base revision, selected stable function IDs,
approved existing control templates, target group policy, native layout, optional
approved background slot and explicit Q assignments. The output is a candidate
revision, ordered position map, binding/coverage diff, resource and compatibility
diagnostics. Model output cannot assign host IDs directly.

For contiguous source groups, the two supported placement policies are:

| Original screen | Insert into first group | Insert new leading group |
|---|---|---|
| `(0,0)` | `(0,1)` | `(1,0)` |
| `(0,1)` | `(0,2)` | `(1,1)` |
| `(1,0)` | `(1,0)` | `(2,0)` |
| New dashboard | `(0,0)` | `(0,0)` |

Q-Link row positions are the corresponding one-based Tab/SubTab coordinates;
parameter IDs inside original rows do not change. Sparse or duplicate positions
require explicit conflict handling before editing. The compiler consumes the
staged ordered screen map, not an independent filename sorting policy in Dart.
Preserve representation and ordering of unaffected native fields; for named-root
tabs preserve scale and root definition relationship. For partial layouts do not
assume that changing the tab position keeps parameter offsets unchanged.

Stage every affected layout, Q row and known navigation reference in one snapshot.
Classify dependencies as position-independent, verified remappable, protected or
unknown. Remap known navigation actions by stable destination ID and adapter
encoder; unknown payloads remain intact and prevent compatibility approval if
their target may have changed. Run target profile limits using the existing
validator/device evidence. Preserve required original feature reachability;
new dashboard Q-Link slots come from selected functions, unassigned otherwise.
No reuse of generated markers or overlay routing on a new page without a
plugin-specific contract. Review old/new map and full-page previews before approval.

The user may choose functions manually, ask AI for recommendations, accept/refine
the list, or state a goal in plain language. The agent uses current inventory facts,
asks material questions and proposes a hierarchy, layout, Q-Link assignment and
background/art direction. It may create alternative arrangements, generate
background candidates through the separate image provider and use approved
component variants. Never generate labels or graphics in place of real controls;
render UI text, states and bindings natively. Backgrounds are independent assets,
not flattened screenshots with baked controls. Review native preview and coverage,
then commit as one undoable draft. Export original plus added dashboard as an
independent native skin, with an explicit navigation and compatibility report.

## Workflow B — TUI refactor

Entry point: **Analyze and refactor TUI**. Import source and all dependencies;
show an import report, overall function inventory, per-screen inventory and
unresolved bindings. Existing compiler splits CompleteDescription into its
canonical tab*/screen*.json structure, preserving resources, unknown fields and
common metadata. Require a no-op compile equivalence check before refactoring;
report original sparse or unusual indexing rather than silently reassigning it.

User may reorganize screens, move/copy controls, group features, alter density,
rename/reorder/add tabs and screens, and ask AI to redesign one page or the entire
layout. The agent starts from current function coverage and dependency graph,
retrieves permitted definitions and parameters, and proposes alternatives without
inventing controls. Shared definition edits must show affected occurrences.
Draft-level coverage lists missing, added, moved and duplicate parameter/action
references; preserve all required functions unless explicitly removed. Recompute
conditional visibility, Q-Link contexts and navigation references only with
verified semantics. Unknown/custom components are opaque but preserved; plugin GPU
regions depend on their specific adapter and cannot arbitrarily move on hardware.
Compare original and draft, validate each screen and the whole compiled output,
approve atomically with undo/redo. Export modular sources or native TUI/resources.
The user may save an unverified exploratory layout without confusing it with a
compatible deployment artifact.

### Coverage and restructuring review

Before editing, capture a baseline projection keyed by stable occurrence and
plugin-qualified function identity. Distinguish read, write, action and conditional
availability; preserve raw unresolved dependencies separately. Compare final
projection with baseline after compiling and resolving from native output, not
merely comparing source files or totals. Report each required function as unchanged,
moved, duplicated, changed context, inaccessible, removed or unknown; a function
with both read/write roles is preserved only if required roles remain accessible.
Each row links to original and candidate screen and exposes Q-Link and dependency
changes. Unknown visibility or navigation means unverified, not available.
Remove a definition or asset only after the full reachable dependency closure
proves it unused and the owner allows removal; opaque references prevent pruning.

For bulk AI redesign create a plan with explicit screen/feature allocations first.
Compile each proposed screen against the same base; validate the combined candidate
as one revision. A partial failure remains an unapproved draft, never a partial
commit. User may approve a subset only by restaging and validating that subset
against current base and required coverage. Keep old screens available in the
workspace for comparisons, not duplicated in the released native output.

## Workflow C — Skin / UI variations

Entry point: **Create skin variations**. Modes:

| Mode | Geometry and function contract |
|---|---|
| Re-theme | Preserve TUI geometry, bindings, navigation and actions; change palette and eligible graphics only. |
| Restyle components | Preserve control identity and behavior; regenerate approved artwork and supported token/size variants, validate frames and hit areas. |
| Complete missing UI | Inventory missing assets/controls, explicitly distinguish missing artwork from missing functionality; propose only known controls and reviewed assets. |
| Redesign | Use refactor workflow for geometry/navigation changes; keep separate compatibility status. |

Read image references and their usage, dimensions, alpha, animation/filmstrip frame
count, orientation and state roles; identify shared assets and protocol-owned
images. For SynthyBoy, use existing generators and canonical palette roles first;
regeneration is deterministic and preserves state consistency. For generic assets,
allow an explicitly chosen visual reference and approved slots; do not pretend
unknown filmstrip or action semantics are known. Generate a small selectable batch
of design proposals with a user-selected text/image model and cost limit. AI may
recommend different styles or create missing backgrounds/textures/icons; actual
asset dimensions, names and state layout are checked and user approves candidates.
No changes to marker/sentinel images, binding definitions or frame semantics in
re-theme mode. Do not execute imported generator code. Reuse approved assets by
content hash. Show before/after in component and screen context, missing-resource
and functional fingerprint diff. Each alternative has independent output and
metadata; one-click generation is a request for drafts, never automatic installation.

## Implementation order and exit gates

| Milestone | Reuse and new work | Acceptance |
|---|---|---|
| W1 Generic document/inventory | Shared ordered parser/import resolver; separate generic validator and plugin adapter; all/per-page function and asset index | Real generic fixture, absent metadata/unknown handles, no-op native/modular round trip; no SynthyBoy identity leakage |
| W2 Dashboard | Existing draft/drag-drop and compile; atomic front insertion, position and action map, inventory UI | Original controls preserved, dashboard `(0,0)`, exact Q-Link mapping, undo, capacity warnings; explicit device gate |
| W3 Refactor | Existing screen editor and AI drafts; cross-screen moves, reorder/delete, functional coverage and multi-page approvals | Round trip, shared definitions/unknown fields survive, navigation remaps tested, full layout validation |
| W4 Variations | Existing palette and recipes, AI image candidates; slot-aware asset mapping, variant batch and preview | Each state/dimension validated, missing resources reported, no functional changes in re-theme, independent exports |
| W5 Distribution/tutorials | Existing native export; generic plugin profile and package workflow, platform builds | Actual macOS/Windows/Linux test; hardware acceptance per supported plugin/device; tutorials exercised end-to-end |

Validate existing project functionality before adding these new flows. Use real
fixtures and separate protocol/device-specific evidence from generic SDK schema
validity. See [SDK UI reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md),
[SDK UI guide](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-guide.md)
and [Open MPC release workflow](https://open-mpc.github.io/workflow.html).

### Implementation breakdown: W1 before dashboard creation

Keep the existing SynthyBoy workflow working at each step. Start with complete
inline native and modular inputs; other formats can be safely inventoried or
preserved read-only, not silently converted. General editing of named-root and
partial layouts is a later capability increment with separate fixtures.

| Step | Existing owner to extend | Concrete result and gate |
|---|---|---|
| W1a | `skin_json.py`, `skin_layout.py`, import/remap helpers in the existing validator | Extract generic source reading/validation from product policy; schema version detection and dependency report; original native and modular round trips still pass |
| W1b | `skin_document.py` parameter, owner, projection and factory operations; `skin_ai_context.py` | Adapter-selected capabilities and shared inventory, including foreign/opaque handle fixtures; no fallback to SynthyBoy identity |
| W1c | `skin_document.py` revision and publish; `skin_bridge.py` capabilities | Workspace persistence, immutable revisions, stable-ID sidecar and recovery; protocol extension without a second editor engine |
| W1d | `app/lib/document.dart`, `tool_bridge.dart`, existing canvas and inspector | Open/import/reopen workspace, function library and diagnostics; test operation availability, keyboard access and generic draft export |

Do not implement W2 front insertion by bypassing W1 structure or hardcoding
parameter metadata into Dart. W2 may initially use only known-portable native
templates; W3 expands move/reorder and coverage; W4 expands graphics slots.
The current SynthyBoy archive format and release builder remain separate from
general native-folder export. An arbitrary imported plugin must not be passed
through the SynthyBoy `.skin` compatibility gate. W5 includes verified generic
packaging only when a corresponding adapter/export format exists.
