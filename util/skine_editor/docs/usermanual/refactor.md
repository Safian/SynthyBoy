# Tutorial — Refactor a TUI

Status: planned guided workflow. Existing compiler and visual editor support
native/modular editing, but generic full-function inventory and whole-layout
refactor are pending.

Goal: reorganize an instrument without losing functionality.

1. Import TUI.json and dependencies. Missing data or unknown actions are flagged.
2. Analyze and split into editable screens; check that compiling without edits
   preserves the original native semantics.
3. Browse all known functions and per-screen functions. Choose a new grouping or
   ask AI to reorganize the controls around your musical workflow.
4. Review each screen, conditional states, shared components, Q-Links and
   navigation. Compare required functions before and after the redesign.
5. Approve the draft, export native or modular sources and verify compatibility
   with the actual plugin/device before installation.

See [refactor contract](../workflows.md#workflow-b--tui-refactor).
