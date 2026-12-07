# components/

Applies to this folder and every subfolder.

## Images
- A component's images (previews, control images, filmstrips) live only in its own `img/` folder, e.g. `components/native/level/img/`.
- When a component changes, update its images in the same change, at their existing paths. The previous look is in git.
- The image generator (`components/native/<name>/<name>.py`) writes the final image straight into the component's `img/`. Documentation and the catalogue link there. Copies made for a package build or a comparison are temporary output.

## Tests
- Changing one component: run its isolation test and the targeted test of the affected behaviour. LEVEL: `python3 scripts/tests/test_native_component_isolation.py level`; for another component pass its folder name. Do not rerun a test that already passed on an unchanged commit.
- Screen binding and `skin/TUI.json` edits are checked together when they change too (`skin/TUI.json` and unregistered definitions are edited directly; the skin part of registered components is written by the generator, see below).
- No tests or builds in the middle of a UI rewrite (removing overlay controls, moving pages to native cells); the compile of the integration round is the check.

## Style and distribution
- Native colours come only from `components/colors.json`, sizes and local layouts only from `components/sizes.json`. Native builders, image generators and the catalogue HTML read them through the small loader `components/style.py`. No copied hex/RGB/RGBA colour, hard-coded pixel size or fallback palette. Versions, parameter ids, sample counts and normalised ratios are not style data.
- A portable native component is `components/native/<name>/<name>.py`, its `img/` and optionally `catalog.json`, plus the ONE shared `style.py`, `colors.json`, `sizes.json` in `components/`. Components may use each other's public API; a composite component uses the existing base components and never copies their implementation. When distributing, ship the used native dependencies and their images. No per-component copy of a token file.
- The catalogue page `docs/ui-components/native-katalogus.html` is hand-maintained (no generator). Pick images and variants in the component's own metadata; derive size captions from a shared token or the image size.

## Skin generation from components
- `components/native/skin-sync.json` lists the registered components. `scripts/sync-skin-from-components.py` writes their registered definition keys (`componentDefinitions.localComponentDefinitions` entries in the target file, e.g. `skin/defs_fx.json`) and images into `skin/`. `choice_list` also yields the base list definitions and `nativeListPanel` (instanced as the LAST element of every tab through its `tab_instance` key).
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
- The skin's `Parameter N` is the HOST INDEX: the position in the host parameter list `shell-mpc/host_list.inc` (one line per parameter, only what something uses: skin, Q-Link, or the plugin talking to the host). The host index of a native UI handle is `hostmap::internalToHost(hostmap::kNativeUiBase + nativeui::<offset>)`. A component never copies the number: `host_params.parameter("kTextEditKey")` (or `parameters(...)`, `parameter_numbers(...)`, `offset(...)`) compiles the headers in a small probe program (`c++`), so the headers and `host_list.inc` are the only source. A handle that is not on the list is an error: add its line first. Handle numbers are not necessarily consecutive: no `first + field` arithmetic; ask for each handle.
- Append rule: a new host parameter goes at the END of `shell-mpc/host_list.inc`, never between lines or reordered, so skin numbers never move. Whatever leaves the list is deleted together with its user (`docs/dsp-knowledge/host-parameters.md` is generated by `tools/host-param-map/host_param_map.py doc`; the `host_parameters_doc` ctest checks that every line has a user). The XL limit of 4096 for a skin index is not reachable this way.

## Parameter type -> UI kit component
- `int` / numeric (integer or continuous): never a dropdown (`selector_face` with an arrow is forbidden). Use a numeric value field (`name_value_box` / stepper, no arrow) or a dial (`dial`).
- `list` / chooser (`enum`, discrete options): dropdown (`selector_face` with arrow, opening the list container), or a dial, or a radio button group (`choice_grid`) for 2 to 4 short options.
- `bool` / switch: toggle button (`active_text` / power / pill).
- `string` / editable text: native keyboard (`native keyboard overlay`, `ng/kbd`).
