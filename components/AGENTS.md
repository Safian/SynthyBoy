# components/

## Images
- Generate previews, controls and filmstrips in `components/native/<name>/img/` with `<name>.py`. Update images in place with the component.
- Link docs and catalogue to these originals. Keep package and comparison copies temporary.

## Tests

Follow the [alpha policy](../AGENTS.md#build-and-check) for components, bindings and skin edits.

## Style and distribution
- Native colours come only from `components/colors.json`, sizes and local layouts only from `components/sizes.json`. Native builders and image generators read them through `components/style.py`. No copied hex/RGB/RGBA colour, hard-coded pixel size or fallback palette. Versions, parameter ids, sample counts and normalised ratios are not style data.
- Ship each `components/native/<name>/<name>.py`, its `img/`, optional `catalog.json` and all native dependencies with their images. Share one copy of `style.py`, `colors.json` and `sizes.json`. Compose controls through public APIs without copying implementations.
- Follow the [native component library](../docs/ui-components/README.md) for catalogue metadata and reference artwork.

## Skin generation from components
- `components/native/skin-sync.json` lists the registered components. `scripts/sync-skin-from-components.py` writes their registered definition keys (`componentDefinitions.localComponentDefinitions` entries in the target file, e.g. `skin/defs_fx.json`) and images into `skin/`. `choice_list` yields the shared `nativeListOverlay` definitions and popup gate strings ([shared list contract](../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists)).
- `"kind": "tabs"` (`components/native/tabs/tabs.py`) generates the repeating tabs of `skin/TUI.json` (LFO, RND, Env, Osc, Noise, Filter, Note, Velo): a tab is replaced by its `tabName`, the order stays; one builder per shape, one table row per tab.
- Definition families (number fields, list cells, dials, buttons, switches, panels) are generated the same way: the `*.skin_*` tables of `components/sizes.json`, builder = the drawing component's module, registered as `"builder:defs_x.json"`. Hand-kept shapes: `python3 scripts/skin-shapes.py --hand`. Never edit generated parts by hand; the source is the component.
- After changing a registered component run `python3 scripts/sync-skin-from-components.py` and commit the component and the regenerated skin together. `--check` writes nothing, prints a unified diff and exits non-zero on a difference (`scripts/tests/test_skin_sync.py` runs it); hand-placed instances (e.g. the `Band lane` and `Mod Native Normal/Scroll Row` instances in `skin/TUI.json`; registry key `"in"`) are compared with the component's `expected` function.
- Style is never table-row data. A `*.skin_*` row holds only what differs between members (definition name, size, title, handle and alias names, skin file, structural variant, placement). Every look value (colours, text sizes, case, image names, label boxes) comes from the builder and the tokens; a deliberately different look is a named variant (`*_variants` table).
  - The disabled (Off) cell is DERIVED from the enabled one (`name_value.disabled_cell_definition`, `button.disabled_button_cell`, `selector.header_member`), never a separate row.
  - Action lists come from one function per cell kind in `components/style.py`: `toggle_actions`, `list_open_actions`, `number_actions`, `action_button_actions`.
  - A handle number comes from its C++ symbol: `host_params.resolve("{symbol}")`.
  - Images are drawn by the builder at real size under one naming rule.
  - A byte-equal definition is deleted (`merged_definitions` in the registry; `scripts/skin-shapes.py --equal`).
  - Guard: `TestSkinTableGuard` in `scripts/tests/test_skin_sync.py` (allowed row keys per table; generated colours only from token values).
- Unregistered components and definitions are edited by hand in `skin/defs_<family>.json`. A new registration: the builder (`function(skins_dir) -> {key: definition}`) must reproduce the current skin byte for byte (or the difference is intended and named in the commit message); then add it to the registry.

## Native UI parameter numbers: `components/native/host_params/host_params.py`
- `Parameter N` indexes `shell-mpc/host_list.inc`, one entry per parameter used by skin, Q-Link or plugin-host communication. Native handles map via `hostmap::internalToHost(hostmap::kNativeUiBase + nativeui::<offset>)`.
- Resolve each handle individually with `host_params.parameter("kTextEditKey")`, `parameters(...)`, `parameter_numbers(...)` or `offset(...)`. The C++ probe reads the headers and host list. Add missing handles first. Never hard-code indices or assume consecutive values.
- Append only. Preserve order and run `python3 scripts/host-list-lock.py update`. The `synthyboy_py_host_list_lock` test rejects index changes against `shell-mpc/host_list.lock` and, after [release freeze](../docs/RELEASE.md#host-parameter-index-freeze) (`host-list-lock.py release`), removals too.
- Remove obsolete entries with their consumers. `tools/host-param-map/host_param_map.py doc` generates `docs/dsp-knowledge/host-parameters.md`. The `host_parameters_doc` test checks every entry has a consumer. This keeps skin indices below the XL limit of 4096.

## Parameter type -> UI kit component
- `int` / numeric (integer or continuous): never a dropdown (`selector_face` with an arrow is forbidden). Use a numeric value field (`name_value_box` / stepper, no arrow) or a dial (`dial`).
- `list` / chooser (`enum`, discrete options): dropdown (`selector_face` with arrow, opening the list container), or a dial, or a radio button group (`choice_grid`). For new radio groups use the LED radio of the Play LFO timing (`led_layout` `vertical_large` or `vertical` in `button.skin_radio_rows`): a small LED dot and a label, the options stacked in a column, no framed buttons and no horizontal rows (a long group may wrap into columns with `columns`). A group still drawn as framed buttons switches to the LED radio when its page is next rearranged.
- For new dials, stack caption, knob and plain bold value using `dial.vertical` for row sizes, gaps and glyph sizes in px. Retain existing compact layouts only where required by their screen contracts. `level.vertical_cell` supplies geometry and text style. Rows specify width only.
  - Applies to `level.skin_labelled_dial_variants` (`vertical`), `level.skin_stacked_dials` (`width`), `level.skin_card_dials` (centred in card `size`), `level.skin_pair_panels` (`vertical`), `fx_dial_pill.cell_width` and the Macro card. `python3 scripts/list-vertical-dials.py --check` lists violations.
- One dial per cell. Hardware focus marks the enabled dial controlled by the wheel. `level.with_dial_focus_rings` adds missing `Focus` rings to generated definitions, preserving custom `focus` rectangles. Disabled dials have no ring.
- `level.split_dial_cells` puts each dial stack in a `Yes` cell. The `Children` panel retains its fill and title.
- Controls that belong together form a group: a caption and, under it, a keyline (`nativePanelKeyline`) that starts at the caption and ends at the right edge of the group's last control; groups stand apart by a wider gap than their own cells (the Env page: ADSR, SHAPE, TIME). Two switches of one group stand one under the other in one cell. A page of groups is one row of `panel.skin_group_pages` (`panel.group_pages`; a header alone: `panel.group_header_parts`); a block whose controls are placed on the tab is a `group` row of `panel.skin_block_cards` (`panel.group_card_definition`: the header alone, no card); hand-kept instances are placed with `scripts/skin-place.py` (`--group-caption` gives a hand-kept label the caption style).
- `bool` / switch: toggle button (`active_text` / power / pill).
- `string` / editable text: native keyboard (`native keyboard overlay`, `ng/kbd`).
