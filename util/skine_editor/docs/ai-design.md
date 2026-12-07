# AI Design Assistant — product contract

[Studio specification](README.md) · [Implementation architecture](ai-architecture.md) · [Acceptance](ai-acceptance.md)

Status: initial capability registry, local lexical retrieval, advisory chat,
concept image requests, selected-screen editable proposals and new pages implemented in source;
desktop runtime verification requires the Flutter SDK.

## Objective

An optional active designer for the desktop editor, usable by a beginner without
knowledge of MPC, JSON or prompting. It asks useful questions, explains its design
process, creates editable alternatives, previews them, learns the user's preferences
within the project and revises them on feedback. The manual editor works offline
without a model or account. The agent never becomes an MPC runtime dependency.

## Creative freedom

The agent may design tab/screen decomposition, hierarchy, positioning, supported
sizes, density, visual composition, navigation, grouping, labels, palette, control
choice, bindings and graph placement. No fixed templates, mandatory knob count,
or single aesthetic. Offer suggestions rather than enforcing taste. Use the canonical
native component library; compose existing definitions and recipes, not copies of
their implementation. Use shared colour roles and size tokens; new named roles and
supported size variants require a reviewed owner-level change. Use actual parameter
symbols, not invented numbers. The existing native JSON grammar remains available:
expert proposals may contain complete native screen JSON, compiled and checked in
an isolated draft against the same catalogue and ownership rules as structured edits.
Native JSON is not an alternate source of truth or permission to rewrite generated
definitions, protocol markers, host bindings or C++ files arbitrarily.

The modular format remains tab*/screen*.json plus the existing common files and
resources. Native documents stay native unless the user chooses conversion. The
compiler owns native ordering and indices. The agent can explore layouts that require
future binary changes; distinguish design-valid, schema-valid, reference-compatible
and hardware-verified. Never equate a beautiful preview with installation approval.

## User experience

Add a collapsible assistant pane; keep canvas, inspector and manual edits available.
On narrow desktop windows switch to a drawer. The pane shows conversation, current
brief, questions, plan, alternatives, changes, validation, model and consumption.
Use native accessible controls (radio choices, free text, skip, revise, back); the
user can answer in their own language. Preview variants as selectable cards with
real render output, not fabricated screenshots. Highlight proposed placements and
changed bindings on the artboard. Offer apply selected, apply all, reject, compare,
cancel, undo and regenerate. Applying a proposal is one revisioned history entry.

| Mode | Behavior |
|---|---|
| Guided | Discover missing requirements in natural language; explain choices without technical jargon. |
| Creative | Offer distinct viable compositions, explain tradeoffs, refine selected option. |
| Expert | Use explicit requirements directly; ask only on material ambiguity. |
| Redesign | Preserve current functional reachability unless explicitly asked to change it. |
| Theme | Change palette and approved artwork without altering functional contract. |
| Review | Locate actionable visual, accessibility, binding and compatibility problems; propose fixes. |

## Active questioning and design workflow

1. Read current screen, project goals, lock state, available components and target
   device. Summarize the request in plain language and explain the next steps.
2. Classify intent: new screen, redesign, theme, review or whole instrument. Build a
   typed brief distinguishing confirmed requirements, inferred preferences, unknowns
   and conflicts. Ask at most three material questions at a time, prioritizing the
   answer that changes the design most. Never re-ask confirmed answers. Offer a
   recommended default and an explanation, accept free text and “decide for me”.
3. Understand tasks and frequency, primary versus advanced functions, performance
   versus sound-design use, target hardware, navigation, physical Q-Link priorities,
   graph interaction, visual style, accessibility and preservation requirements.
   Do not force every question; use catalogue/parameter facts instead of asking a
   novice for implementation identifiers. Resolve contradictions before applying.
4. Present a concise brief and plan: information architecture, component choices,
   GPU graph recommendations, parameter and Q-Link coverage, theme and rationale.
   When intent is sufficient, proceed to drafts without another confirmation.
5. Generate a small set of meaningfully different proposals (default two for creative
   mode, one for a precise request). Describe tradeoffs, not arbitrary cosmetic churn.
   Compile, validate and render each proposal. Run bounded correction passes using
   actual diagnostics; show unresolved findings instead of disguising them.
6. User selects or combines variants; apply only the approved changes. If the source
   revision changed, rebase against current context or regenerate, never overwrite.
7. Iterate using preview feedback and the current revision. Offer manual control at
   every step. Explicit user decisions outrank inferred preferences.

Example: “I want a filter screen” → ask whether live performance or detailed sound
shaping is primary, whether graph editing is desirable, and which controls need
immediate access. Recommend the existing GPU filter response with native compatible
controls; expose advanced features on a secondary screen only if it helps the task.
Select actual registered filter parameters and explain why each Q assignment is useful.
Show the resulting native layers and the GPU surface with truthful preview fidelity.

## Native versus GPU design decisions

Use native widgets for interactive controls, labels, lists, selectors, toggles and
ordinary values. For changing waveforms, curves, live meters and spectra, prefer the
existing plugin display implementation rather than static generated artwork.
The authoritative inventory and rules are [UI contract](../../../shell-mpc/ui/AGENTS.md),
[component documentation](../../../docs/ui-components/README.md), and [screen owners](../../../docs/ui-components/screens/README.md).

| Intent | Existing capability | Required behavior |
|---|---|---|
| Oscillator waveform | `shell-mpc/ui/display.h`, overlay oscillator owner | Use real waveform display for the chosen oscillator state. |
| LFO waveform/shape | `lfo_display.h`, `shape_editor.h`, `lfo_model.h` | Recommend live curve and existing editing actions when applicable. |
| Envelope | `env_graph.h`, `time_ruler.h` | Use actual envelope model and supported handles/time display. |
| Filter response | `filter_display.h`, `overlay/filter_geometry.h` | Use actual response and supported interaction; not a decorative curve. |
| Effects, voice, note/velocity, PZ curves | Existing display/editor owners in UI contract | Query supported state and bindings; never invent an implementation. |

Native controls remain native even next to a GPU surface. Respect component minSize,
real touch targets, conditional enable/disable behavior, power/expand placement where
supported, no duplicate controls for the same value, shared theme and Q-group policy.
Read the current rules rather than copying tolerances into prompts. Respect marker,
instance detection, aperture, touch routing and tab/full-screen coordinate transforms.
For fixed overlay regions, show a locked current placement or a speculative relocation
requiring an overlay contract change. No GPU placeholder may be marketed as a live graph.

## Image design

An optional image capability, potentially using a different provider/model, produces
concept boards, textures, backgrounds, icons and artwork for existing component slots.
The agent first queries the authoritative slot size, alpha, frame count, states,
and ownership; it proposes an asset rather than silently replacing a source file.
For filmstrips and controls, prefer deterministic shared recipes so all states are
consistent. Generated assets are staged, decoded and checked against the slot contract,
reviewed on a real preview, and accepted separately. Never generate fake parameter
labels, static substitutes for live curves, protocol images, marker colours or hit
regions. Imported references/images are optional context; disclose transmission and
keep provenance (provider/model, prompt, asset hash, approval) locally. No copied
third-party proprietary interface or unlicensed artwork is a target.

## Preferences

Store explicit per-project aesthetic, workflow and question preferences separately
from skin output. The current project brief and selected variants are editable and
resettable. Global opt-in preferences may be shared locally across projects; never
store credentials, hidden reasoning or unrelated conversation data in a project.

## Non-goals

No autonomous hardware installation, arbitrary shell/program execution, generated
DSP, replacement component library, online account requirement, automatic fine-tuning,
or guaranteed hardware equivalence from a model response.
