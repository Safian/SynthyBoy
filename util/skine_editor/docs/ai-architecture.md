# AI Design Assistant architecture

The assistant is optional and runs in Skin Studio. [Approval scope](ai-design.md) and [verification](ai-acceptance.md) apply to all proposals.

## Capability catalogue and RAG

[`skin_ai_context.py`](../skin_ai_context.py) projects native catalogue IDs, fixed GPU regions, host parameters, colors and relevant UI contracts from existing sources. It can include the current document's reusable instance variants. Local lexical ranking selects facts and proposes context without executing imported code. The capability digest changes with the registry or document inputs.

## Tools and transactions

`aiRegistry` and `aiContext` are read-only. `aiDraft` checks the catalogue digest, exact source revision and allowed edit operations before using the [snapshot editor](project-contract.md#command-and-approval-contract). The backend accepts one to eight distinct-screen batches. A structural operation must be the only edit in the final batch; the current UI targets one screen.

`createScreens` appends at most eight native page shells or approved reusable instance layouts. `aiNewScreens` performs the same operation as a candidate, preserves existing screen positions and verifies the catalogue digest. New pages receive no invented overlay routing. AI previews and diagnostics precede explicit approval; the apply action writes one undoable history entry.

## Provider API

In the sparkle-button dialog set the text and image endpoints and exact model identifiers separately. A configured bearer key is session-only. Accepted origins are HTTPS and explicitly selected HTTP loopback. Requests do not follow redirects or fall back to another provider.

- Text uses OpenAI-compatible `chat/completions`, with streaming disabled and bounded output.
- Image candidates use OpenAI-compatible `images/generations` with a base64 reply, or Stable Diffusion WebUI `sdapi/v1/txt2img` with a selected checkpoint and the API enabled. Set the API base including `/v1` for compatible endpoints and the server root for WebUI. WebUI Basic authentication is not supported.
- Cancel closes the local connection. Provider-side cancellation is not confirmed by that action.

[`ai_provider.dart`](../app/lib/ai_provider.dart) owns the transport and request limits. The client sends the prompt, recent dialogue and selected canonical component/GPU context, plus reusable instances when opted in. It does not configure or install a provider.

## Image pipeline

The image dialog decodes bounded candidate data and can save the result as a standalone PNG. It cannot replace a skin asset. See [visual and asset constraints](design-system.md) and [offline C++ preview](preview.md#preview).
