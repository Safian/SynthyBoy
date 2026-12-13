# Skin Studio architecture

Skin Studio is a desktop editor for native MPC skins and modular layout sources. It is an optional tool, independent of the MPC plugin runtime. Start from the [user guide](usermanual/README.md) or [development checkout instructions](../app/README.md).

The Flutter workspace handles the canvas, selection, editing, Q-Links, diagnostics and explicit approvals. Its Python bridge delegates parsing, compilation, previews and packaging to the shared repository tooling. The C++ preview executable renders the existing display components for offline review. Loose layouts and archive edits use the same [document transaction](project-contract.md).

| Subject | Authoritative reference |
| --- | --- |
| Source formats, bridge and commands | [Formats and tools](formats.md) |
| Generic inspection and editing scope | [Workflows](workflows.md) |
| Components, palette, native and C++ previews | [Preview and Q-Links](preview.md) |
| Display and asset constraints | [Design system](design-system.md) |
| Archive and device gates | [Delivery](delivery.md) |
| Optional provider and proposal system | [AI architecture](ai-architecture.md) and [approval scope](ai-design.md) |

Native layout grammar lives in the [TUI schema](../../../schemas/skin-tui.schema.json) and [Q-Link schema](../../../schemas/skin-qlinks.schema.json). The [host parameter map](../../../docs/dsp-knowledge/host-parameters.md) and [core metadata](../../../docs/params.json) own SynthyBoy IDs. The [GPU display architecture](../../../docs/dsp-knowledge/mpc-display.md) owns runtime plane behavior.
