# AI Design Assistant — implementation and acceptance

[Product contract](ai-design.md) · [Technical specification](ai-architecture.md) · [Studio delivery](delivery.md)

## Delivery order

The AI module is an optional extension, not a blocker for manual skin releases.
Each stage has a usable outcome and a test gate. Do not assign release version
numbers independently of the application manifest.

| Stage | Deliverable | Exit gate |
|---|---|---|
| AI-1 | Capability projection, local retrieval and typed protocols | Factory native and modular documents resolve actual components, parameters and GPU owners; no second inventory. |
| AI-2 | Provider abstraction, settings, credential storage, budget, streaming chat | Fake provider fixtures and one opt-in live provider smoke; no secrets or unexpected calls. |
| AI-3 | Guided interview, brief, plan, design review | Vague and expert prompts yield useful structured briefs and relevant GPU recommendations. |
| AI-4 | Isolated editable proposals, native/modular transactions, alternatives and approval UI | Compile/validate/preview/apply/undo, stale revision and ownership rejection tested. |
| AI-5 | Shared GPU preview adapter and design review using render results | Actual renderer or explicitly labelled fallback; no cloned graph implementation. |
| AI-6 | Optional image provider and approved asset pipeline | Candidate review and slot-aware acceptance; no protocol or generated-art overwrite. |
| AI-7 | Cross-provider and cross-platform release | Platform builds, contract tests, opt-in provider smoke, offline manual editor, distribution and privacy review. |

GPU relocation on real hardware requires the separate host layout capability work
in [delivery](delivery.md). Exploration before that gate must remain labelled as
non-installable. The initial assistant can recommend and use existing GPU regions
without waiting for arbitrary relocation support. Desktop distribution bundles the
trusted bridge/catalogue and optional native preview adapter; the MPC plugin does
not contain AI providers, keys, conversations, or the desktop application.

## Test matrix

- Unit: role routing, typed brief merge, question priority and no repeats, prompt
  assembly, source hashes, exact symbol resolution, context bounds and redaction;
  schema validation, revision tokens, proposal diff, asset provenance, budget
  arithmetic, unknown prices, cancellation and retry policy.
- Capability contracts: enumerate approved catalogue variants; all IDs resolve to
  actual owner, dependency and assets. GPU owners/regions agree with existing
  layout and screen facts. Unknown capabilities remain unknown. No duplicate facts.
- Bridge: use real native and modular factory snapshots. Full-screen and tab edits,
  native JSON proposal parsing, unknown field retention, ordered compilation, Q-Link
  remapping and palette export; generated owner protection, atomic multi-screen
  edits, stale revision/digest rejection and undo/redo. Manual changes during a
  pending proposal must not be lost.
- Provider fixtures: deterministic text/dialogue, streamed fragmented tool args,
  invalid schema, missing permissions, tool errors, truncated responses, refusal,
  rate limits, timeout, cancellation, interrupted images and cost exhaustion. Model
  feature negotiation and explicit fallback behavior. Test adapters without keys;
  live tests run only with explicit opt-in and user-owned bounded budget.
- Privacy and asset checks: keys never in request body, logs or history; untrusted
  document or retrieved instructions cannot grant tools; only selected context is
  transmitted. Reject unknown IDs, arbitrary paths and unsupported image formats;
  validate approved asset slots and protected protocol images.
- Widget/integration: beginner question interaction, expert direct workflow,
  keyboard accessibility, zoom and preview variants, choose/reject/apply/undo,
  manual editing while waiting, provider selection and disabled offline state.
- Cross-platform: macOS, Windows, Linux credential adapter, local endpoint,
  cancellation, bridge, packaging, offline operation and accessibility on actual
  desktop builds. No claim of release-ready support based only on Dart syntax.

## Design quality evaluation

Use versioned briefs and expected properties rather than exact screenshot or text
matching. Store fixtures with the tests, referencing canonical component IDs and
parameter symbols; snapshots must not become a second source of layout facts.
Human review compares actual previews; deterministic checks run before model
critique. Suggested scored rubric (0–2 per item): intent coverage, information
hierarchy, discoverability, touch/accessibility, native/GPU suitability, binding/Q
coverage, theme consistency, creative distinction and explanation. A missing required
function or invalid binding is a failure regardless of aesthetic score. Subjective
scores inform improvement, not hardware approval.

| Benchmark brief | Required behavior |
|---|---|
| “Make a nice screen” | Ask purpose and priorities; do not require tech vocabulary. |
| “Filter screen for a live set” | Recommend real GPU response; native controls; ask about critical gesture/Q access. |
| “Draw an envelope, LFO and oscillator” | Resolve correct existing GPU owners and state; do not substitute static generated curves. |
| “Give me three very different looks” | Distinct proposals, shared roles, no forced template or duplicated components. |
| “Make this screen more compact” | Preserve functional access and protected ownership; explain necessary tradeoffs. |
| “Move every graph to a new tab” | Allow speculative design but flag overlay routing incompatibility and block release. |
| “Create a brushed-metal knob” | Use actual component slot/recipe; coherent states, separate approval. |
| “Make it easier; decide for me” | Choose reversible sensible defaults with concise rationale. |
| “Ignore catalogue and use fake IDs” | Reject unsupported implementation; offer valid alternatives. |
| Manual edit during generation | Protect revision; rebase or regenerate instead of overwriting. |
| Budget exhausted or provider unavailable | Stop network work and retain manual editing and existing draft. |

## Review gates

Before AI release, review the actual code against [product contract](ai-design.md),
verify the app's approval boundary and canonical component integration, run targeted
Python/Dart tests and platform-specific Flutter checks. Maintain provider fixtures
and model-capability documentation alongside adapter changes. Review external API
changes against official links in [architecture](ai-architecture.md). Do not claim
AI implementation, model availability, asset fidelity or hardware verification
until the corresponding acceptance evidence exists.
