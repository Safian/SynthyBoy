# Skin creation and customization

![SynthyBoy Skin Studio — manual skins, editor coming soon](../assets/skin-studio-banner.svg)

Make the instrument fit your workflow. A skin describes what you see and touch, separately from the sound engine. Give a compatible MPC plugin a new visual identity, offer several designs for the same plugin engine, or bring the controls you use most on a track together on a focused dashboard.

SynthyBoy's native skin source is available today. You can edit it without a graphical editor. **Skin Studio — coming soon** is intended to make these workflows easier; it is not required to follow this guide.

## What can be customized?

- **Reskin:** change artwork, fonts, colors, control appearances and arrangements.
- **Alternative interfaces:** package different designs against the same compatible engine and parameter contract.
- **Workflow dashboards:** design a screen around the exposed controls you need, such as cutoff, resonance, envelope amount, macros and effect mix, rather than duplicating an entire instrument interface.

These are design possibilities, not a universal skin installer. For another plugin you need its compatible native MPC skin format, exposed parameter map, and permission to modify or distribute its assets. This guide and its validation tools target SynthyBoy; arbitrary desktop VSTs, private plugin parameters and third-party custom graphics are not automatically supported. Changing a skin does not add DSP features, automate a track, or reach parameters of other plugins. A dashboard belongs to its target plugin; new views and custom live graphics may require plugin-side work.

## Files and ownership

Start from a checkout of [the source](../../README.md) or a matching release's skin. Keep an untouched copy of the installed package and use the source version matching your plugin binary.

| File or folder (source tree) | Purpose |
| --- | --- |
| [skin/TUI.json](../../skin/TUI.json) | Tabs, function-key/sub-tab positions, component instances and replacement strings |
| [skin/defs_common.json](../../skin/defs_common.json) and other `defs_*.json` | Shared and screen-specific component definitions |
| [skin/](../../skin/) | PNG artwork, backgrounds and animation filmstrips |
| [skin/Q-Links.json](../../skin/Q-Links.json) | Hardware Q-Link mapping |
| [components/colors.json](../../components/colors.json) | Shared color tokens |
| [components/sizes.json](../../components/sizes.json) | Shared dimensions, layout and style tokens |
| [components/native/skin-sync.json](../../components/native/skin-sync.json) | Registry of generated definitions and assets |
| [shell-mpc/host_list.inc](../../shell-mpc/host_list.inc) | Exposed host parameter order |
| [shell-mpc/overlay/overlay_layout.json](../../shell-mpc/overlay/overlay_layout.json) | Plugin-drawn view regions, tab identity and markers |

In an installed package the skin lives in `Plugin Skins/`; the two token files live in `Content/`. The engine binary is in `VST/`. See the [package layout and build guide](../MPC.md). Do not mix skins and parameter mappings from incompatible versions.

## Native skin format

The plugin area is 1280 × 628 pixels on the documented SynthyBoy layout; the MPC draws the surrounding header and tab bar. See [the screen overview](en/introduction.md#the-screen).

The host reads the TUI JSON and renders the declared native controls. The root contains `pageData`, whose `componentDefinitions` imports the definition files and whose `tabs` array describes the screens. Each reusable definition has a unique key. A screen instantiates a definition by its component type, remaps the definition's handles to real parameters, and sets its bounds. Nested definitions allow a change to one control family to affect many screens.

Imported files use the wrapped `componentDefinitions` object, as in the existing definition files. Keep image paths relative to the file that declares them; the current flat skin folder keeps imports and assets together. Bounds describe four values (x, y, width, height); retain the existing bounds mode when moving a control. Colors in TUI use AARRGGBB (or `0` where allowed), unlike the shared RGB color tokens.

The machine-readable [TUI schema](../../schemas/skin-tui.schema.json) defines required fields, versions, coordinate and handle syntax, widget data and permitted actions. The [Q-Link schema](../../schemas/skin-qlinks.schema.json) defines its separate map. Use existing entries as working examples rather than assuming all SDK-documented widgets are available to third-party plugins.

### Components

The [native component catalogue](../ui-components/README.md) describes reusable controls, their pictures, states, sizes and recipes. The proven native types include Label, Image, Button, Knob, Meter, Focus, MenuOverlay, NumericOverlay and Slider. Reuse shared component definitions; do not paint a different control face on every screen. Filmstrips must match their declared frame count.

For source changes, edit the relevant component recipe or token for generated parts; do not edit their generated JSON by hand. Unregistered definitions can be edited directly. The [component maintenance rules](../../components/AGENTS.md) explain ownership and generation.

### Binding controls and Q-Links

A native control's appearance is separate from what it controls. Its `Data` alias binds to a host parameter, with other handles supplying actions or visibility when required. Preserve the complete remapping of a working control, including `Data`, and use the target binary's actual parameter indices.

SynthyBoy's `Parameter N` uses the host list index, not the DSP parameter index. Resolve symbolic handles through the existing host parameter tools instead of guessing numbers or calculating offsets. See [component parameter rules](../../components/AGENTS.md) and [parameter documentation](../params.json).

Q-Link entries map tab/sub-tab positions to host parameters. SynthyBoy uses proxy parameters and plugin-side banks; simply moving a knob or changing its graphic does not change the bank's logical assignment. Keep the map and page logic consistent, and test both touch and hardware interaction. Existing projects may retain a snapshot of the old Q-Link mapping; see [installation](INSTALL.md).

### Live graphics and tabs

Live waveforms, envelopes, LFO curves, spectra, filter graphs and similar displays are drawn by SynthyBoy's plugin-side GPU layer, not generated by the TUI alone. The [display contract](../../shell-mpc/ui/AGENTS.md) and [screen reference](../ui-components/screens/README.md) describe existing components and their owners.

When changing a layout, preserve page markers, instance identity, drawing regions and interaction apertures. Do not cover the page markers with opaque artwork or place passive images and labels over touch targets. A new native-only arrangement can reuse compatible exposed handles; a new page identity, moved live graph or changed Q-Link behavior must be checked against the corresponding plugin-side layout/bindings. A skin cannot instantiate arbitrary new GPU functionality.

The [theme reference](../ui-components/theme.md) explains the GPU's shared token files and its currently registered Neon, Aurora and Plasma looks. Changing the native artwork alone does not change GPU colors. The token files are read at plugin startup; a new named GPU look requires registration in the current plugin implementation.

## First manual skin modification

1. Back up the complete installed plugin package and save a copy of the original skin. Work on a separate source branch.
2. Start with one existing control or artwork change, keeping all bindings, tab identifiers and image dimensions intact.
3. For a shared color or size change, edit the corresponding token and regenerate affected native assets. Fixed or hand-kept backgrounds and artwork must be updated separately where appropriate.
4. Inspect the generated changes; format and validate before packaging.

From the repository root, with the project's Python dependencies installed:

```sh
# When changing generated components or shared style
python3 scripts/sync-skin-from-components.py
# For direct JSON edits as well
python3 scripts/skin-format.py
python3 scripts/sync-skin-from-components.py --check
python3 scripts/validate_synthyboy_skin.py --schema-only skin
```

The schema check also checks semantic rules, such as definition and asset reachability, handle shape and tab positions. It is not a hardware test. The formatter preserves special duplicate keys in the existing overlay data; avoid a generic JSON load-and-save formatter.

To stage the skin without rebuilding C++, use the documented skin-only build:

```sh
scripts/build-mpc.sh --skin-only --out build/skin-preview
```

This stages skin files and validates the skin-only package; it is not a complete standalone plugin installation. For a complete custom package, follow the [MPC build guide](../MPC.md), using the matching architecture and including the corresponding theme token files. Keep the list-container token and generated skin in agreement.

Use the [installation instructions](INSTALL.md) to test a complete package. Restart the MPC after changing skins if required. Check the plugin opens without blank screens, every changed control is readable and operable, disabled controls behave correctly, lists open and close, graphs align, and Q-Links work. Verify saved projects and sound behavior. Test on each intended hardware generation before distributing a skin; a validator pass does not guarantee host compatibility. Restore the untouched package if the result fails.

## Skin Studio — coming soon

The planned visual editor will focus on skin design without requiring hand-editing of raw JSON. Its tutorial topics will include:

- Redesign an existing compatible plugin's skin.
- Create different visual identities for one plugin engine.
- Build a focused dashboard from a plugin's frequently used exposed controls.

These are planned tutorials, not features claimed to be available now. The manual workflow above is the current entry point.

## Technical references

- [MPC SDK UI reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md) — upstream format and widgets.
- [SynthyBoy host behavior](../dsp-knowledge/skin-host-behaviour.md) — measured device behavior, exceptions to SDK behavior, import rules and visibility.
- [MPC build and validation](../MPC.md) — packaging, schema and semantic checks.
- [Native component catalogue](../ui-components/README.md) and [screen reference](../ui-components/screens/README.md) — available building blocks and their bindings.

Back to the [User Manual](README.md).
