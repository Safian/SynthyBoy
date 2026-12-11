# Skin Studio

Inherit the [repository rules](../../AGENTS.md).

- Product and contracts: `docs/README.md`; user instructions: `docs/usermanual/README.md`.
- Workflow contracts: `docs/workflows.md`. Do not claim planned functionality as implemented.
- Project/adapter ownership: `docs/project-contract.md`; design, asset and guided
  UX rules: `docs/design-system.md`; release gates: `docs/delivery.md`.
- `app/` owns desktop UI, interaction, provider configuration and orchestration.
  Python bridge owns ordered JSON, compiler, revisioned transactions, validation,
  and packaging. Use existing component and host parameter owners; no second inventory.
- Generic imported plugins must use their own parameter identities and asset
  definitions, not SynthyBoy indices. No invented parameters or undocumented
  runtime compatibility. Never execute imported code or recipes.
- AI suggestions are staged drafts; user approves changes. Keep source immutable,
  preserve unknown fields and use explicit native/overlay compatibility diagnostics.
- C++ preview uses existing product scene generators and CPU reference renderer;
  distinguish fixtures from real DSP and full hardware rendering.
- Use event-driven updates; no routine polling. Keys/credentials never enter
  documents, prompts or logs. Use existing component tokens and trusted tools.
- Tests live in `tests/` and `app/test/`; run a targeted Python file from repository
  root with `python3 scripts/tests/run_py_test.py util/skine_editor/tests/test_skin_studio.py`.
  For the host renderer use [preview setup](docs/preview.md#preview).
  Flutter verification: `flutter analyze` and `flutter test` in `app/` when SDK available.
- Update the matching documentation and tests with behavior changes. Keep only current
  facts, no copied limits or source history. Every source file has the project licence.
