# SynthyBoy Skin Studio — User manual

Desktop skin editor for MPC instruments. Create new looks, arrange controls and
use the optional AI design assistant. The editor is separate from the installed
instrument; your source skin remains unchanged until you explicitly export a copy.

## Start here

See [installation and developer checkout instructions](../../app/README.md).
The current source build requires a Flutter desktop environment and trusted
local tool runtime. Standalone desktop installers are not yet available.

## Current editor workflows

Use **Inspect generic MPC skin** or **Edit generic MPC draft** for a [foreign plugin](../workflows.md#generic-inspection-and-editing).

1. Open a folder containing TUI.json and Q-Links.json or a modular layout.json.
   For a verified SynthyBoy `.skin` archive, use the Packages menu.
2. Select a tab and screen in Pages. Inspect layers, select an editable instance,
   move or resize it and use the Kit tab to insert an existing reusable instance.
   Generated/protocol-owned instances are read-only.
3. Use New tab or New screen to append a blank page. Assign Q-Links in the editor;
   choose approved palette roles and export generated artwork for the reference skin.
4. Open AI Design Assistant using the sparkle button. Configure separate text and
   image endpoints/model IDs, optionally including local servers. Ask for advice
   or request an editable draft; examine the preview and warnings before approval.
   Image generation currently produces standalone concept PNGs, not inserted assets.
5. Use the GPU scene preview button for real C++ component fixture renders. These
   are not full hardware page composites or live DSP states.
6. Use Validate and export a new source/native directory or compatible `.skin`.
   Undo/Redo manages editor snapshots; export before closing to keep your work.

## Tutorials

- [Create a personal dashboard for a plugin](dashboard.md)
- [Refactor an existing TUI](refactor.md)
- [Generate alternative skins and complete missing artwork](variations.md)

See [delivery and compatibility](../delivery.md) before using any exported skin on hardware.
