# Project, plugin adapter and editing contract

[Product](README.md) · [Workflows](workflows.md) · [Formats](formats.md) · [Delivery](delivery.md)

Status: target architecture; existing implementation is described in the linked documents.
This contract governs the next implementation stages, not an assertion of support.

## Ownership and dependency direction

| Layer | Owner and responsibility |
|---|---|
| Source codec | Existing lossless ordered JSON parser and compiler; preserve raw tokens, duplicate members and unknown fields |
| Workspace | Versioned project, immutable import, working revisions, history, asset references, recovery |
| Plugin adapter | Identity, parameter metadata, capabilities, known navigation/action semantics, ownership constraints, device compatibility |
| Common editor | Single mutation engine, stable references, undo/redo, validation and export; no plugin-specific branches outside adapters |
| Presentation | Flutter document view, artboard, inspector, workflow wizard and assistant |
| AI | Optional proposal producer using the same capability views and transaction APIs as manual editing |

Python owns document semantics; Dart owns interaction, transient selection and provider
orchestration. C++ owns existing plugin-drawn scenes. Native TUI remains authoritative
for exported layout; project metadata is not a second native layout representation.
Do not add a runtime dependency to the MPC plugin to support the editor.

## Workspace format

Proposed project directory `.skinproject` (not a deployable `.skin` archive):

| Entry | Purpose |
|---|---|
| `project.json` | Version, UUID, title, adapter ID/version, plugin identity/evidence, source digest, target profile, current revision, selected variant |
| `source/` | Immutable imported recognized files, exact relative layout and hashes |
| `revisions/` | Immutable native or modular source snapshots, indexed by content digest |
| `assets/` | Approved additional assets keyed by content hash; manifest maps logical slot to expected native resource path |
| `history/` | Immutable history objects: revision parent links, variant heads, redo cursors, brief and approval references |
| `drafts/` | Unapproved candidate manifests and isolated snapshots; not included in export |
| `cache/` | Disposable projections, thumbnails, retrieval index, derived diagnostics; never authoritative |

No API keys, machine paths, runtime binaries, hidden provider reasoning or unrelated
data in project files. Project-relative paths only; import is an explicit copy, not
a writable alias to the installed skin. External changes invalidate an open revision;
offer reload/new branch, never silent overwrite. Workspace version is independent
of native schema and bridge protocol versions. Unknown future project version opens
read-only; migrations use a staged copy with verification, not in-place conversion.
The initial on-disk implementation may use full snapshots; deduplication is an
optimization after recovery tests, not a new source of truth.

Save records the complete next head only after all staged content and manifests are
verified; use durable atomic replacement appropriate to the OS, retain the previous
head until commit. On restart validate head and referenced hashes, recover the last
complete revision and report discarded incomplete work. Single writer per project;
second session is read-only or opens an independent copy. Explicit Save, Save As,
reopen, branch, compare and export; autosave on committed editor events, not polling.
Undo/redo moves the head, retains branches until explicit cleanup; rejected drafts
may be discarded without touching accepted revisions. Project export excludes cache,
history, AI chat, credentials and draft files from native/plugin packages.

### Persistence and identity decisions

The project manifest is the single commit pointer. Store immutable history/index
objects by hash and reference the selected history object from the manifest;
the history object is not an independently mutable head file. A commit must not
require two mutable files to become visible at once.
The native content digest remains the existing `skin_document.revision` result;
the project revision additionally covers the stable-ID map, adapter settings and
asset slot assignments. Two branches with identical native bytes can therefore
retain different project identities. No derived thumbnail, timestamp, view state
or AI chat changes the document digest.

Proposed manifest shape (illustrative values, not an implemented serialization):

```json
{
  "formatVersion": 1,
  "projectId": "opaque-uuid",
  "title": "Performance dashboard",
  "adapter": {"id": "generic", "contractVersion": 1},
  "plugin": {"identity": "unresolved", "evidence": []},
  "sourceDigest": "sha256-of-import",
  "historyDigest": "sha256-of-history-object",
  "head": "project-revision-digest",
  "targetProfile": null,
  "selectedVariant": "main"
}
```

Revision manifest references the native digest, source format, relative snapshot,
stable-ID map, asset manifest and parent revision(s). The selected variant points
to a revision; undo moves that variant's head while other variants remain intact.
Use immutable object paths derived from validated hashes, never names from AI or
imported metadata. Before publishing a head, check all reachable objects exist and
match their digests. If the head is damaged, restore the most recent verified head
from the retained previous pointer; do not choose an arbitrary newest file by mtime.
History cleanup computes reachability from all retained branches and approved
exports; require explicit user cleanup, never delete source or accepted data on
cache eviction. Export a self-contained project copy only after validating it can
reopen without any original machine path.

## Plugin adapter interface

One interface with a generic implementation and SynthyBoy specialization. Select
by verified manifest/profile or explicit user selection; ambiguous identity remains
generic. A later plugin-specific adapter follows the same contract and has its own
evidence fixtures, not a copied editor. Imported code is never run.

| Operation | Input/output contract |
|---|---|
| `identify` | Source manifest and trusted metadata → plugin ID, confidence, reasons |
| `inspect` | Ordered source and import graph → supported format/layout features, unresolved references |
| `parameters` | Metadata/observed handles → stable plugin-qualified identities, type/range/unit/default/choices only when known |
| `capabilities` | Source revision → function, control, display and asset projections, ownership and supported operations |
| `navigation` | Existing positions/actions → known references and explicit opaque references; remap only understood payloads |
| `validate` | Proposed source and profile → structured plugin-specific diagnostics, independent of generic validation |
| `preview` | Known component ID/state/rect/theme → labelled rendering or unsupported |
| `compatibility` | Source and target identity/fingerprint → evidence status and concrete blockers; no installation side effects |

Generic adapter uses only imported source, SDK semantics and supplied parameter
metadata. SynthyBoy adapter exposes canonical component factory, parameter registry,
theme, native list/marker/overlay ownership and verified device contracts. Never use
its IDs, palettes or parameter ranges as defaults for other plugins. Unknown data is
represented explicitly (`unknown`, `unresolved`, `opaque`), not guessed.

### Import capability negotiation

Return a per-feature capability result rather than a single `supported` boolean.
The import review lists each input, inferred identity evidence, detected tab
format, missing dependency, original index continuity, and permitted operations.
Explicitly distinguish these cases:

| Input | Initial access | Unlock condition |
|---|---|---|
| CompleteDescription inline v1 with all resources | Inspect; edit only verified generic operations | Generic schema/resource validation and round-trip test |
| Named root v2/v3 | Inspect root/scale without flattening | Native codec preserves named-root ownership and coordinate transforms |
| PartialDescription | Read-only template/observed handles | Verified repeated offset expansion and target semantics |
| Missing Q-Links | Inspect layout; disable Q operations | Import matching rows or explicitly author new rows only with known target contract |
| Missing imports/images | Partial inventory with placeholders | Resolve exact dependencies; no replacement by unrelated built-ins |
| Unknown widget/action/schema | Preserve source and show opaque occurrence | Verified adapter capability for the particular operation |

An imported package does not select the SynthyBoy adapter just because a filename
or label says so. Validate identity, expected host-map evidence and adapter version
before exposing plugin-specific controls. On adapter change invalidate catalogue
and active approvals, recompute inventory, show ID mapping conflicts; do not
reinterpret a stored parameter index. Unknown target profile permits offline
exploration but not deployment.

## Stable graph and inventory

Derived graph per revision: plugin → groups → screens → occurrence → definition;
occurrence → binding/action → function; definition → definition/asset references.
Project IDs are opaque and stable across position/name edits; original source
coordinates remain provenance, not identity. Import assigns IDs once; copy gets a
new occurrence ID, move keeps its ID, new screen gets a new screen ID. Native
position map is derived at compile. Versioned sidecar maps IDs to source locations
without writing editor IDs into exported JSON. Missing source or ambiguous match
is a conflict, never automatic reassignment.

Separate catalogue views of the same graph:
- Function: plugin-qualified parameter or action identity, role, label, evidence,
  type/range, all occurrences, conditional visibility and required/optional status.
- Control: reusable actual definition or occurrence template; bindings, actions,
  dependencies, size constraints, preview, asset slots and portability.
- Display: actual preview backend, state inputs, interaction, owner and placement
  capability; do not present a simulated waveform as a plugin function.
- Asset: content identity, source path, all referring slots, dimensions, alpha,
  frame/orientation/state contract or unknown, ownership, provenance.

Resolve through the existing import/remap machinery. Indexed/repeated controls
retain instance context. A compound control may cover multiple functions; grouping
does not flatten or lose bindings. Unknown widgets are preserved as opaque source
nodes with explicit placeholders. Exact metadata wins over inferred labels;
inferred category/name is display-only and cannot authorize a binding.

Function drag resolves compatible templates by known parameter type, actual binding
contract, supported target and dependency closure. Prefer an existing bound instance;
offer alternatives when more than one works. If no verified template exists, show
the reason and permit only a nonfunctional concept placeholder, never export as a
working control. For a generic opaque function, preserve/copy its existing complete
binding context only if demonstrably portable; unverified actions stay read-only.

### Projection fields and binding resolution

Use one versioned inventory response with document revision, adapter ID/version,
capability digest, completeness report, groups/screens, and separate arrays of
function/control/display/asset records referencing stable IDs. Large responses
support scope and pagination; query result includes total matched and omitted count.
All handles retain raw value, source occurrence, resolved value if known, ordered
alias chain and evidence (metadata, SDK, observed or unknown). Never turn unknown
range/type/default into zero, boolean or an invented unit. A parameter-qualified
function identity is scoped to the plugin and its verified parameter map version;
for undocumented handles use source-qualified opaque identity rather than a guessed
global name. If two bindings resolve the same number with conflicting metadata,
report ambiguity. Read-only indicator and writable control are different roles;
coverage must distinguish them.

Derivation order: lossless import graph → screen root and instance expansion →
ordered remap and repeat context → handle/action resolution → dependency/asset
closure → function grouping. Reuse existing resolver; one traversal feeds native
preview and inventory. Detect cycles, bound expansion and return incomplete status
with exact affected roots on limit, instead of dropping remaining controls silently.
Cache by source and adapter capability digest; invalidate on committed change only.

## Command and approval contract

All workflows issue the same typed command envelope: `schemaVersion`, `projectId`,
`baseRevision`, `adapterId`, `capabilityDigest`, `operation`, scoped payload. Only
document engine assigns resulting revision and native indices. Operations cover
existing instance editing, screen/group create/move/rename/reorder/delete, cross-screen
move/copy with dependency closure, palette/style and asset-slot edits. Implement
missing operations through existing lossless transactions; no arbitrary JSON/file
write from AI. Expert native JSON proposal requires import/ownership validation.

### Command protocol and lifecycle

Keep existing JSON-lines bridge v1 for the implemented snapshot tools. Introduce
workspace commands as a negotiated extension; capabilities response advertises
supported command/schema versions, and clients must not call absent operations.
The application assigns project/screen/function IDs and injects revision/digest
fields. A provider returns a scoped proposal, never a project filesystem path.
Illustrative typed command:

```json
{
  "schemaVersion": 1,
  "projectId": "project-id",
  "baseRevision": "revision-id",
  "adapterId": "generic",
  "capabilityDigest": "catalogue-digest",
  "operation": "moveOccurrence",
  "payload": {
    "occurrenceId": "occurrence-id",
    "destinationScreenId": "screen-id",
    "rect": [24, 32, 120, 56]
  }
}
```

Result envelope includes request ID, status, candidate ID/hash, base/current
revision, affected stable IDs, diagnostics and optional preview IDs. Error codes
distinguish unsupported operation, stale/conflict, validation failure, missing
dependency, cancellation and internal error; no partial mutation on error.
Prepare is repeatable for identical inputs; final commit checks candidate hash,
base/head and capability digest again. User approval is a separate app action
with candidate identity and reviewed scope. No production command exists for
model-directed installation. Request cancellation and late completion are scoped
to request ID; an already published revision is undone via history, not deleted.

Operations are granular, composable and bounded by the document engine:
create/reorder groups and pages; insert/clone/move/reorder/remove instances;
bind known parameters/actions; set geometry/label/style; assign Q-Link;
approve asset slot; compose an atomic batch. A cross-screen move retains
occurrence ID and does not remove source until destination dependencies validate.
A clone creates a new occurrence ID, preserves or explicitly remaps bindings,
and refuses incompatible source context. Shared definition edits are a distinct
operation returning all affected IDs. No arbitrary shell or file-write operation.

Prepare → stage → validate → compile → diff/preview → approve → revalidate → commit.
Approval is bound to source/capability digest and candidate content hash, never to
model prose. Multi-screen operations publish together or not at all. Manual edits
while an AI draft is pending invalidate approval; offer rebase or regenerate with
explicit conflict review. Reject unknown operations, invalid IDs, missing assets,
unsupported target combinations and generated-owner edits. Cancellation discards
uncommitted work; completed history is undoable, not retroactively mutated.

Functional coverage compares resolved parameter/action identities, context and
availability, not counts or label strings. Track required features, all original
occurrences, reachable states, lost/moved/added/duplicated bindings and Q-Link rows;
unknown semantics are separate from verified coverage. Removing a required feature
blocks approval until user changes the brief; device validation remains independent.
Front insertion uses the position mapping in [workflows](workflows.md), with no
silent reindexing of opaque navigation or overlay assumptions.

## Compatibility evidence and diagnostics

Keep distinct axes: import completeness, structural/schema validity, resources,
functional coverage, adapter compatibility, preview fidelity and hardware evidence.
Each diagnostic has code, severity, scope, source location/stable ID, evidence and
optional safe fix. Unverified is not compatible. Approve an exploratory design
without authorizing deployment; export a clearly labelled draft separately from a
verified release package. Generic plugins never use the SynthyBoy install gate.
Use [delivery](delivery.md) as the single deployment and release authority.

### Operation gating and diagnostic semantics

Expose operation-scoped availability, not one workspace-wide lock. Each record
contains operation, scope (project/screen/occurrence/slot), `availability` enum
(`available`, `draftOnly`, `readOnly`, `blocked`), reason codes and evidence IDs.
An unknown widget can remain unchanged while unrelated verified controls are edited.
The UI and AI broker consume the same availability records; the Python engine
rechecks them on every mutation and commit. A generic inspection result never
authorizes a SynthyBoy-specific operation.

Validation result separates `valid`, `invalid`, `unverified`, `notApplicable`
per axis (syntax, structure, assets, bindings, coverage, navigation, runtime,
device). Severity is independent of status: warning explains an allowed draft;
error blocks the affected operation. Invalid syntax or unsafe resource resolution
blocks materialization. Unknown interpretation permits byte-preserving inspection
or passthrough only, unless an isolated design operation has explicitly been
qualified as draft-only. A user may acknowledge a subjective warning but cannot
convert unverified runtime behavior into compatible. The install action requires
the distinct release gate in delivery.md; never derive it from a visual score.

Diagnostics are generated by the owning validator, with stable codes and structured
locations (relative file, ordered key occurrence, screen/occurrence ID when known).
Do not infer error categories by parsing human-readable console strings. A fix
suggestion includes an ordinary editor command or an explanation; fixes require
the same review path as other edits.

### Import boundaries and resource identity

The importer enumerates the selected root and referenced dependencies before
publishing a workspace; preserve relative paths and raw bytes of recognized
source files, verify that references resolve within the selected root. Explicitly
reject ambiguous case-folded paths, path collisions and unsupported file types;
report missing/unknown assets without inventing replacements. Do not copy plugin
binaries, unrelated project data or executable generators into the editor workspace.
An archive first uses the shared package verifier or a generic checked reader,
never extracts directly into an active plugin directory. Bound input count,
expanded size, image decode and resolver depth through a central tooling policy;
report limits before partial publication. Generic imports must not depend on the
global SynthyBoy component directory for resolving local definition names.

Project revision hashes use canonical relative paths and file bytes with the
existing native digest method. Sidecar manifests use deterministic serialized
objects and explicit schema version; hash includes field boundaries and type,
not concatenated ambiguous text. Preserve ordered native source separately.
IDs generated by the project are never native parameter numbers; maintain
explicit ID-to-source-location map and update it in the same transaction as a move.
After external import changes, create a new baseline or reconcile explicitly;
do not match solely by label or filename. A new source import can never overwrite
an accepted revision simply because its native address happens to match.

## Acceptance gates

Native/modular round trip with known and opaque fields; named-root and partial
formats either faithfully supported or read-only; actual generic fixture with
foreign IDs; missing metadata/resources; nested/repeated remaps; stable ID moves and
copies; asset sharing; stale revisions; interrupted save/reopen; concurrent writer;
undo/redo and branch export; independent plugin adapters; navigation/Q mapping and
coverage before/after; no plugin-specific identity leakage into generic workspace.
Automate these before dashboard/refactor release. Use real platform filesystem tests
and actual target evidence for release claims.
