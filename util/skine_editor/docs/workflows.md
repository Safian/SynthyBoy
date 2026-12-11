# Skin Studio workflows

## Generic inspection and editing

`inspectGeneric` accepts a native skin directory, TUI.json, or complete modular source. It reports screens, root versions, imports, known image references, Q-Link rows, missing resources and reference-schema differences. A missing Q-Link file stays missing.

`openGeneric` stages editable drafts for complete inline layouts matching the supported schema. Named-root or partial layouts remain inspection-only. Known controls can move, resize, duplicate, reorder and reuse native instances; editable labels and backgrounds accept direct ARGB edits. Append pages without changing original screen indices. Original parameter bindings are preserved. Foreign documents do not get SynthyBoy IDs, palette/package validation, AI edits or GPU routing.

## Workflow A — Dashboard for an existing plugin

The editor can append a page and reuse exposed native instances with their definitions and bindings. It has no guided dashboard or automatic front insertion. See [manual dashboard](usermanual/dashboard.md).

## Workflow B — TUI refactor

The [native and modular compiler](formats.md#lossless-compiler) supports split and compile with ordered data. Existing layout edits use [snapshot transactions](project-contract.md#command-and-approval-contract). There is no full-layout function-coverage wizard. See [manual revision](usermanual/refactor.md).

## Workflow C — Skin / UI variations

Palette edits and generated artwork work with the [reference assets](preview.md#palette). Review concept images separately. The app does not replace arbitrary artwork slots or batch-generate installable variants. See [manual variants](usermanual/variations.md).
