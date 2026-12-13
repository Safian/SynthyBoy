# Skin Studio document contract

## Ownership and dependency direction

Flutter owns gestures, selection and the order of app commands. The Python bridge owns layout interpretation and document mutations. The source format belongs to the [compiler](formats.md#lossless-compiler); the current edit model is not a new layout format.

## Workspace format

An open native or modular folder is the document's initial snapshot. A revision digest identifies the relative paths and file content. The controller tracks the active snapshot, selection and undo/redo history. An edit writes a new snapshot; the original folder is not modified. Temporary snapshots support recovery during development. Export an explicit copy to keep the result.

The artboard uses native integer coordinates irrespective of zoom. Pointer movement previews a local draft; a completed gesture submits one edit batch. Escape and pointer cancellation discard that draft.

## Import capability negotiation

Use [generic inspection and editing](workflows.md) for foreign skins. Do not execute code or generators from an imported document. Unknown native widgets and generated protocol-owned elements remain opaque to layout edits. Shared-definition instances retain their original definitions and remaps.

## Command and approval contract

Each edit names the exact occurrence and source revision. Same-name instances can be different occurrences. Validate the base revision, relevant compatibility and permitted operations before writing a candidate. The snapshot is published to a new path only after the backend validates it. The controller rechecks draft revision and approved catalogue data before applying an AI change, then records one undoable history entry. Cite the [bridge operation table](formats.md#bridge) for the concrete API.

## Compatibility evidence and diagnostics

A staged edit, native export, schema pass and device approval are separate. A skin's declaration cannot grant parameter or hardware access. See the [package and compatibility contract](formats.md#package-and-compatibility) and [delivery gates](delivery.md).
