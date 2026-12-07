# Design system, assets and guided workspace

[Product](README.md) · [Project contract](project-contract.md) · [Workflows](workflows.md)

Status: target design; the existing component and palette systems remain authoritative.

## Visual identity and tokens

Separate editor chrome (desktop usability) from exported instrument appearance.
The instrument should feel like a purpose-built synthesizer or audio tool, not a
web dashboard. Design profiles express material, finish, contrast, density and
accent preferences rather than fixed screen templates. Offer original neon, metal,
wood, porcelain and custom concepts, without copying third-party interfaces.
Light/dark changes must preserve legibility and distinct enabled/disabled states.

| Design dimension | Authoritative representation |
|---|---|
| Colors | Existing shared roles and palette for SynthyBoy; imported role mappings for generic skins |
| Geometry | Existing native size tokens and supported component variants; plugin adapter constraints |
| Typography | Actual font assets and native text capabilities; editor chrome uses platform text |
| Material/texture | Approved graphic asset slot and style brief, not baked control functionality |
| States | Existing control definition/filmstrip contract, binding and enabled/disabled behavior |
| Graphs | Existing display owner and preview capabilities, not AI-generated static substitute |

Do not copy canonical token values into a Studio catalogue. Generic role mapping
records explicit source literals and asset usage; ambiguous mapping requires manual
selection rather than global replacement. Theme drafts record role overrides and
approved asset references; resolution happens through existing compiler/recipe owner.
New component sizes are supported only if the actual definition and hit region can
represent them. A style profile must not silently alter functional geometry.

## Asset-slot lifecycle

Each candidate binds to one known slot or explicit set of shared slots, not an
arbitrary path. Slot contract: stable ID, owner, native relative path, references,
pixel dimensions, format, alpha/orientation, state/frame count and layout, allowed
transforms, protection, and provenance. Unknown contract means concept-only.
Preserve original image bytes until explicit approval; shared replacement lists all
affected occurrences. Protected markers, detection pixels and infrastructure cannot
be regenerated. Trusted native generators are preferred for stateful controls.

1. Resolve slot and dependencies from the project inventory; preview original.
2. Compose a brief describing style, intended state and allowed dimensions. Send
   only user-authorized visual references to the selected image provider.
3. Generate one or more candidates in quarantine. Decode and bound dimensions,
   normalize supported image format/alpha, remove unnecessary metadata, store hash.
4. For image editing, send the selected asset and an optional user mask via an
   explicitly supported image-edit adapter; preserve untouched regions where the
   provider can guarantee it, otherwise show full-image difference. No implicit
   remote upload, background replacement or generation fallback.
5. Validate frame ordering and state semantics. If coherent frames cannot be
   generated, keep a concept-only image or use a trusted deterministic recipe.
6. Show original/candidate and actual screen usage; approve the slot explicitly.
   Publish asset and reference edits with the same revision transaction.

Image generation must never produce a flattened image of controls replacing actual
native controls, parameter text, hit areas or dynamic graph state. Background
validation checks cropping, transparency, contrast against foreground controls and
the target viewport. Asset provenance records provider/model, prompt reference,
source/reference hash, candidate hash and approval; user can remove local history.

### Graphic contracts by slot type

| Slot | Generation and review contract |
|---|---|
| Background | Native viewport dimensions/crop and alpha, no baked controls or text; verify foreground contrast on every intended screen |
| Static icon | Recognizable function, existing icon/hit contract, correct transparent bounds and scaling |
| Rotating pointer/dial | Existing recipe or known layer stack; keep centre, rotation range, track and pointer alignment; do not replace data state with painted values |
| Filmstrip | Exact frame geometry/orientation/count and state mapping from the owner; review minimum, midpoint, maximum and disabled state; no invented frames |
| Button/switch/list | Preserve normal/focused/active/disabled roles, state contrast and label readability; don't change actual action or touch area |
| Dynamic graph | Existing native display or C++ scene; only approved background/style assets can change |
| Protected/unknown | Never overwrite protected; unknown remains concept-only until contract established |

Asset comparison includes a checkerboard alpha view, actual-size crop, scaled
screen context and state/contact-sheet preview. A generated asset must not be
accepted merely because its decoded dimensions match. Use the existing component
renderer to check whether the asset actually fills the expected slot. Transform
only an approved candidate into a new derived object, leaving original and
candidate hashes available for review. Shared slot replacement is explicit; a
single-occurrence override needs a distinct resource reference and verified
definition ownership. Missing state information blocks functional acceptance.

## Variants and reusable templates

Each alternative branches from the same verified base revision and brief. A variant
has name, revision, theme overrides, asset manifest, functional diff, diagnostics
and preview references. Compare identical page/state/device profile side by side;
highlight changed asset slots, palette, geometry and bindings, not an ungrounded
AI quality score. Select one, reject or combine explicitly compatible changes into
a new draft. Conflicts require review; no silent blend or apply.

Reusable user library stores versioned template manifests referencing canonical
native definitions or explicit approved portable asset dependencies. Include plugin
identity, binding requirements, compatible adapter/profile, licence/provenance and
preview. No executable recipes in shared packs. Unresolved dependencies remain
unavailable until imported through the existing resolver. A generic template never
assumes a parameter index belongs to another plugin. Share a template/brief, not
credentials or project-private assets by default. Defer marketplace/cloud service.

## Workspace and guided journeys

Welcome screen offers Create Dashboard, Refactor Interface, Create Skin, Design
with AI, Open Project. Each enters the same document editor after a short guided
import; no independent editor engines. Resume recent projects only from user-owned
local metadata. Empty workspace offers open/import and an optional tutorial,
not a network or model requirement.

Common workspace: toolbar (project, undo/redo, validation, export, preview); left
navigation and searchable function/control/display/asset library; centre artboard;
right inspector; bottom diagnostics/history/Q-Link panel; optional assistant drawer.
On narrow windows collapse secondary panes before shrinking the artboard. Zoom
changes presentation, not source coordinates. Keep structure and controls accessible
without colour or drag alone; keyboard insertion/move, focus order, labels, screen
reader, zoom and visible focus. Show read-only boundaries and why a control cannot
be installed. Manual edits remain available during AI work on isolated drafts.

| Journey | Guided steps | Finish condition |
|---|---|---|
| Dashboard | Import → purpose → functions → layout/theme → review | First-page draft, original coverage and navigation map shown |
| Refactor | Import → completeness/coverage → restructure → review | Verified compile and coverage report, reviewed exceptions |
| Skin | Import → mode/style → candidate generation → slot review | Independent approved variants, functional diff and export |
| AI | Intent → questions/defaults → plan → alternatives → review | Explicit approval through shared transaction |

Workflow wizard state is transient until a brief or draft is saved. Every step
shows what will happen, why and what remains; Back preserves answers. Skip optional
questions; do not demand technical vocabulary. A beginner can accept recommended
defaults, expert can bypass guidance. Long operations show progress, cancellation and
recoverable state; no modal lockout for unrelated manual work. Error messages point
to the exact source/function and safe next action. In-app tutorials use the manual's
same workflow IDs, steps and acceptance criteria; do not maintain separate prose
that drifts. Tutorial uses a disposable copy of an example project and works offline
or with mock AI; no real model billing or device install required.

### Interaction details

Library uses four tabs (Functions, Controls, Displays, Assets) with search,
category filters, origin screen, availability labels, and selected-item preview.
Selection in the canvas, layer tree and inspector tracks the same stable ID.
Function card offers drag, keyboard Insert and an explicit template choice;
show bound parameter and action context before committing. Unsupported items
show explanation and a link to missing metadata rather than an inert button.
The inspector groups geometry, appearance, bindings, actions and ownership;
show original value, current value, reset and whether edits affect shared or
single instance. Multi-selection changes only fields common to all selected
occurrences. Group drag is transient; one gesture yields one history entry.

Variant review has synchronized zoom, page and normalized state across two
previews, a list of changed slots/controls and an explicit structural/visual
fidelity label. The user can accept one variant, choose safe subsets through a
new staged draft, or return to the brief. Diagnostics remain visible even when
assistant drawer is closed. Show a persistent distinction between draft, saved
workspace, exported package and hardware-verified release.

## Quality policy

Deterministic checks run first: bounds, hit target and device rules, overlaps
(intentional grouped/overlay overlap explicitly allowed), clipping, text fit,
contrast for essential text and controls, aligned groups/snap, repeated controls,
binding type/range, state visibility and Q-Link completeness. Use actual token and
component contracts, not copied universal constants. Unavailable measurements are
marked unverified. Then optional model review of actual render and brief: hierarchy,
discoverability, density, consistency, creative distinction, workflow fit and
suggested reversible fixes. Hard functional errors cannot be outweighed by aesthetic
scores. User can override subjective style suggestions, not compatibility gates.
Evaluation rubric and AI fixtures live in [AI acceptance](ai-acceptance.md).
