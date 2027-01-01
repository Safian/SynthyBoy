---
name: synthyboy-skin-lists-ui
description: Use for MPC skin JSON, Q-Links, control components, list containers, text input and page loading.
---

# SynthyBoy skin, native controls, lists and page loading

See [native components](../../../components/AGENTS.md), the [screen layout map](../../../docs/ui-components/screens/README.md) and [requested photos](../mpc-screen-photo/SKILL.md).

## Skin editing
- `skin/TUI.json` holds tabs, info, replacement strings and `importFiles`. Keep definitions in `skin/defs_<family>.json` with globally unique keys. Shared definitions belong in `defs_common.json`.
- Follow the [component generation rules](../../../components/AGENTS.md) for registered definitions, repeating tabs and families. Edit the shared screen once. Edit other definitions directly. Do not introduce another skin source.
- Run `python3 scripts/skin-format.py` after edits. Plain JSON round trips lose duplicate keys.
- The header faces `skin/hdr_*.png` are committed pictures nothing redraws: when the look of a header cell changes (token, size, Button or Selector recipe), update its `hdr_*.png` by hand in the same commit (draw the face with the recipe the cell uses, without text).
- Remove unused definitions, pictures and generators together. Add host findings to the [skin schema](../../../docs/MPC.md#package-layout) in the same commit. Verify warnings during requested device checks.

## Control look and components
- Dropdowns (Selector): dark blue fill with a subtle vertical gradient (thin highlight line at the top, the lower half darkening slightly) and a lighter blue border; never a flat fill. The colours and the gradient parameters are tokens (`selector.dropdown.top`, `.bottom`, `.border`, `selector.dropdown.chevron_gap`), never literals. Theme tokens live only in `components/colors.json` + `components/sizes.json`, are shipped in `Content/` of the package and read by the plugin at start; a package without them is rejected.
- Dropdown layout: title left aligned above the box, value centred inside; a value that does not fit is left aligned, cut with an ellipsis, and never touches the chevron. Dropdowns replace left/right steppers and carousels on every screen.
- Use native LED radio groups for two to four short options (in the effect panel header three names in a row without dots, `text_row`). Wrap long groups into columns. Other choices use a dropdown or dial. Integers use a number field or dial.
- Add variants to the component recipe and catalogue. A token change must reach every instance after regeneration.
- Follow [dial layout and control grouping](../../../components/AGENTS.md#parameter-type---ui-kit-component).

## Lists
Every list opens in the host `MenuOverlay` popup (`nativeListOverlay`, component `components/native/choice_list`, `build_popup_definition`): a full-screen `MenuOverlay` (`0 0 1280 800`) with `Focus Lost`, opened by `Show Overlay` (`Mouse Down` and `Enter Pressed`, `handleName: "Data"`, `additionalData: "nativeListOverlay"`; `list_open_actions` in `components/style.py`) next to the `ListOpen` Button. The host draws the title bar (the name of the gate handle, `Select`), dims and blurs the page and takes the plugin's display plane off while the popup is open. The rows are the plugin's own (`nativeListRow_426x62`): the host draws no item names for an external VST2.
- Geometry: tokens `choice_list.*` in `components/sizes.json` (drawer, ten rows of 62 px, pager row, back-arrow row).
- Gate: the `MenuOverlay` is bound to the plugin's handle `Parameter <kChoiceListOpen>`, which has `replacementStrings` `["-","List","-"]` (3 steps): the host closes a popup at a tap beside it only for a handle that has `replacementStrings`. Never bind the popup to the field's own parameter. The plugin names the handle `Select` (`listcontainer::kGateName`).
- Close: a leaf row applies the value but the host keeps the popup open, so the overlay controller injects ONE tap beside the drawer (`shell-mpc/host_popup_close.h`, `overlay/touch_linux.h`), only while no page of ours is on screen. A choice-list session ends when the page markers return, or after `kPopupOpenGuardMs` when the popup never appeared (`listcontainer::endedByScreen`). A view-owned list is followed by the controller (`PopupSurface`, `shell-mpc/overlay/list_surface.h` / `list_surface_popup.h`): the page keeps running under the popup. Tests: `list_path_host`, `choice_list_host`, `host_popup_close_host`, `theme_loader_host`, `touch_host`.
- Opener pattern: `Data` is the shown value (the data wheel steps it on the closed field), `ListOpen` opens. The definition holds `list_opener_button` (a Button over the whole cell that writes `ListOpen`) and `list_open_actions` (Enter Pressed toggles `ListOpen`, a tap or Enter Pressed shows `nativeListOverlay`). A menu without a value binds `Data` as `FromGesture/Parameter N`. The instance whose `Data` is `Parameter N` maps `ListOpen` to `ResetOnGestureEnd/Parameter <slot opener>`, the slot being the index of `N` in `kSlotTable` of `shell-mpc/choice_list_slots.h` (reserve a retired slot with a negative offset and remove its skin bindings; keep the other opener indices). The plugin (`choiceListPoll`, display thread) opens the paged list with the names the host display of that handle uses and applies final taps with `applyChoiceSelection`. Screen-owned lists (Play, Osc browsers and LOAD, `+ ADD`, Mod, the Env / LFO / Filter / Macro pickers) use the same popup; an opener without a slot is a `nativeui::screenlist` handle (`kScreenOpener`), its field a stepper (`stepperOf`). `scripts/validate_synthyboy_skin.py` (`check_choice_lists`) requires a matching skin opener for every host-bound slot and every `kScreenOpener` handle and rejects openers bound to reserved slots. The shared first empty row opens the LFO and RND add slots internally. Header cells get the variant from `components/native/header` (`"list": true`).
- Keep close requests on the originating instance (`mpckit::ListClose`). A leaf commits once, even when reselecting the current value. Groups, back and paging navigate. Closing never writes the opener's field.
- Reject stale requests on replacement, tab or preset change. While a drawer opens or is visible, cancel any graph drag and suppress graph touch and wheel input.
- Multi-level lists have group rows with an arrow and leaves; a single-level list has leaves only (`ChoiceList::Data.allRowsOpenLevel` / `rowOpensLevel`). A list opens on the group and page of the current leaf and marks it. The oscillator source list is one list (TYPE and SOURCE): level 1 the six types, level 2 categories / roots and folders (Sub: the six waveforms), level 3 the tables or files; moving through levels writes nothing, a final row writes `oscN.type` (when it differs) then the source (`OscUi::selectPickedType`) and ends the list.
- Long texts (`shell-mpc/host_strings.h`): a title that does not fit shows its end (`putElided`, the open folder of a path); a row name that does not fit keeps its start and its end around three dots (`putElidedMiddle`), so two names that begin alike stay apart.
- Data wheel: dead in an OPEN list on the Key 61 (see `skin-host-behaviour.md`); on the closed field it steps the value.
- Reference: `components/native/choice_list/choice_list.py`; `shell-mpc/native_choice_list.h` (`ChoiceList`), `shell-mpc/native_ui_params.h` (`nativeui::modboard`, `nativeui::liststate`); tests `shell-mpc/tests/choice_list_host.cpp`, `scripts/tests/test_skin_label_overlap.py`.

## Skin rules measured on the device
Details and evidence: [docs/dsp-knowledge/skin-host-behaviour.md](../../../docs/dsp-knowledge/skin-host-behaviour.md).
- An instance with a non-empty `handle remapping` must map `Data`, or the host hides the whole instance.
- A definition uses plain alias names only (in `handle remapping` values and `additionalInvalidatingHandles`); every modifier (`FromGesture/`, `IndexedEnabling/`, `RangedEnabling/`, `WithName[]/`, `ResetOnGestureEnd/`) is written on `Parameter N` in the instance remap.
- Gate on exact 0/1 handles with `IndexedEnabling/1/2/`, on a "not zero" step handle with `RangedEnabling/1/<last>/<steps>/`; `NonZero/` hides nothing on a device and the validator rejects it.
- A `Label` or `Image` above a control in paint order takes its touch even when empty or `acceptsHWFocus: "No"`: gate it off when inactive or draw it below.
- A `Focus` (`WhenFocussed`) part must sit above any opaque face `Image` and labels in `componentsData` and below the transparent `list_opener_button()`, otherwise the opaque face hides the focus outline.
- Preserve duplicate `version` keys with the [skin formatter](#skin-editing).

## Text input is the native keyboard
Only Macros and LFO 1–10 use the [native text entry contract](../../../docs/dsp-knowledge/native-text-entry.md).

## Page-loading pattern: every screen loads the same way
The fast Key 61 page-load pattern (Voice, Master, FX card switch) applies to EVERY screen; a screen that breaks a rule is a defect. Measured facts: [docs/dsp-knowledge/mpc-display.md](../../../docs/dsp-knowledge/mpc-display.md).
1. **Compact tab tree:** keep each tab at about 450 expanded components, never above 1,000; measure by expanding `skin/TUI.json` + `skin/defs_*.json`. COUNT `repeats`: a definition with `"repeats": N` costs N times its nodes. A closed (hidden) layer costs the same. Find the cost with a bisect (empty one layer in the installed package, 3 samples), not by guessing.
2. **Retarget, do not duplicate:** one shared `<family>Screen` per repeating tab family and one retargeted slot bank instead of per-state, per-item, per-source or per-model copies.
3. **No blank-at-0 root gates:** bind standalone tab roots to direct engine params or always-valid cached handles, never a zero-default or cross-tab view gate; gate text-owned cells only on 0/1 `kTextGate`. The host paints a new page with the values it has, before the plugin knows of the page: tab families that share a slot bank but not a layout (A .. D and Noise, Filter and NOTE / VELO, LFO and RND) each have a view handle of their own that keeps its last value while the other family is open.
4. **Lean artwork:** plain `backgroundData` colour (`surface.canvas` from the active skin palette, `image: ""`) and shared control filmstrips; no large hidden modals (e.g. the keyboard) embedded across repeating tabs.
5. **Ordinary root frame:** `setUiFullOpen(false)` at every native root and on `leftTab()`; assert Frame 24 only for true plugin-drawn modals.
6. **Read-only cache on exit:** on `leftTab()` / `onHidden()` call `suspend()` (disarm writes, keep display state readable) and `renewInputRevisions()` on return; never reset layout/view handles or text lines to `0` / empty.
7. **Cold pre-population:** seed read-only display banks before host exposure and after every `effSetProgram` / `effSetChunk`, without claiming gestures or Q groups.
8. **Ordered batched writes:** in `native*Poll()` report cell values, kinds and texts BEFORE the layout/view gate, suppress unchanged values via `nativeUiReported`, force-report only on rebind, ack or format change.
9. **Names follow the page:** call `requestNativeControlNames()`, never bare `requestProxyNames()`; the refresh is sent by the display tick after the one that raised the request, there is no timer.
10. **Event-driven metadata refresh:** coalesce all `audioMasterUpdateDisplay` triggers onto `pageSwitchNamesPending` (one refresh per display tick), send Q 1..16 values immediately, set `statusDue_ = true` on view change.

A measured win on any screen is written back into this list in the same commit.

Resolve host parameter indices using the [component parameter rules](../../../components/AGENTS.md#native-ui-parameter-numbers-componentsnativehost_paramshost_paramspy).

## Skin tools (`scripts/`, each has `--help`)
| Tool | Arguments | What it does |
|---|---|---|
| `skin-format.py` | `[path ...]` | Rewrites `skin/*.json` one element per line (lossless). |
| `skin-archives-rebuild.sh` | none | Regenerates the skin and rebuilds `mpc-package/skins/*.zip`; also settles a merge conflict in the archives. |
| `skin-replacement-strings.py` | `[--skin FILE] [--remove KEY...]` | Lists every `replacementStrings` entry (key, number of strings, the first three) or removes the named ones. |
| `push-develop.sh` | `[--dry-run] [--merge-only] [--full-check]` | The one way to develop: merges develop and every other worktree branch and pushes; `--full-check` adds the full check. |
| `session-build-photo.sh` | `DEVICE VIEW PHOTO` | Merges the session branches, builds and installs for the device, opens a view and photographs it. |
| `merge-branch-rebuild-skins.sh` | `[--keep PATH]... BRANCH...` | Merges each branch with one commit and rebuilds the skin archives from the merged skin. |
| `skin-overlay-depth.py` | `[--under-focus-stop] [SKIN_DIR]` | Where every definition with a `Show Overlay` action is instanced; with the option, the openers inside a focus stop (exit 1). |
| `skin-def.py` | `KEY... [--full]`, `--instances TYPE...` or `--openers TAB...` | Inspect definition parts, gates and remaps. Use `--full` for all part data. Select `--file FILE` for one definition file (required for instances). For tab hit boxes, centres and instance paths use `--openers` on a complete skin. The default directory is `skin/`, configurable with `--skin-dir DIR`. |
| `sync-skin-from-components.py` | `[--check] [--skin-dir DIR]` | Writes (or with `--check` compares) the generated definitions, tabs and pictures. |
| `validate_synthyboy_skin.py` | `[--schema-only] SKIN_DIR` | Schema and semantic checks of the skin. |
| `skin-shapes.py` | `[--min N] [--hand] [--vary KEY] [--equal]` | Shape families of the definitions; the hand-kept ones; byte-equal groups. |
| `skin-images.py` | `[SKIN_DIR] [--top N] [--groups N] [--max-count N] [--max-rgba-mb N]` | Picture count, decoded size, byte-identical copies, unnamed pictures. |
| `skin-contact-sheet.py` | `OUT.png PATTERN... [--columns N]` | One picture of the skin pictures that match the globs, with name and size. |
| `skin-picture-diff.py` | `A.png B.png [A2.png B2.png ...] [--sheet OUT.png] [--crop-a "X Y W H"] [--rows]` | Pixel comparison pair by pair; exit 1 when a pair differs. |
| `skin-picture-runs.py` | `PICTURE (--row Y \| --col X)... [--min N]` | Colour runs of a picture along rows and columns (edges of panels, boxes, lines). |
| `host-param.py` | `EXPRESSION... [--offset] [--list-open]` | The skin handle number of a C++ symbol (`host_params`). |
| `host-param-name.py` | `N...` | The host list line (kind and C++ expression or engine key) of a skin `Parameter N`. |
| `skin-picture-history.py` | `REV [--glob PATTERN]... [--list]` | The skin pictures of the working tree against git revision REV: RGB and alpha difference and box per differing picture. |
| `skin-picture-replacements.py` | `REV [--all] [--pair OLD NEW]...` | The pictures a definition shows now against those it showed at REV, when the picture name changed. |
| `curve-host-frame.py` | `OUT.png WIDTH HEIGHT [--radius N] [--border N]` | Writes one frame picture for a trial. The skin's frames come from `panel.window_pictures` (sizes.json) through the sync. |
| `skin-picture-ink.py` | `PICTURE... [--dir DIR]` | Per picture: size, box of the non-transparent pixels, most frequent opaque colour. |
| `render-recipe.py` | `OUT.png MODULE:FUNCTION 'JSON-KWARGS' [--then MODULE:FUNCTION 'JSON-KWARGS']...` | Calls a component picture recipe and saves its picture. |
| `skin-tab-place.py` | `TAB [--file FILE] [--set "NAME=X Y W H"]... [--shift "REGEX=DX DY"]... [--retype "OLD=NEW"]... [--list [REGEX]]` | Moves, resizes or retypes the instances placed directly in a hand-kept tab of `skin/TUI.json` (lossless; `--list` prints them). |
| `check-skin-overlap.py` | `SKIN_JSON [TAB...] [--size WxH] [--list \| --tree \| --stacks \| --active]` | Bounds and partial overlaps. List leaf boxes or instances. Use `--stacks` alone for same-type sibling boxes across definitions and tabs. Use `--active` for input conflicts after expanding bindings and gates. Independent gates require review. |
| `skin-clone-node.py` | `FILE DEFKEY SOURCE [--new NAME] [--after NAME] [--type KEY] [--map K=V]... [--bounds "X Y W H"] [--handle ENTRY]...` | Edits one child part of a hand-kept definition, or inserts a copy of it. |
| `skin-table-keys.py` | `[--table NAME [--values KEY...]]` | Row count and key use of the `*.skin_*` tables of `components/sizes.json`. |
| `skin-tab-nodes.py` | `[--skin-dir DIR] [--tabs NAME...] [--defs KEY...] [--children KEY...]` | Expanded component count per tab (page-loading rule 1) and per definition or child part. |
| `skin-colour-uses.py` | `COLOUR\|any [--by-definition] [--keys REGEX]` | Where a colour literal appears in the skin JSON. |
| `skin-recolour.py` | `FROM TO FILE TARGET...` | Changes a Label text colour in hand-kept definitions. |
| `skin-picture-users.py` | `PATTERN [--skin DIR] [--paths]` | The definitions and tabs that name a picture. |
| `host-renumber-after-delete.py` | `INDEX FILE... [--check] [--doc]` | After a line left `shell-mpc/host_list.inc`: moves every later `Parameter N` of the files up by one. |
| `host-handle-shift.py` | `BASE [--removed N]... FILE... [--check]` | After a handle without a host list entry left a native block: moves every later `BASE + n` of the files down by one. |
| `host-renumber-verify.py` | `OLD_DIR NEW_DIR [INDEX...]` | After a merge that met a renumbering: compares the `Parameter N` numbers of two skin folders per file, with the deleted indexes applied to the old side; a number on one side only is a line left at its old number or a real change. |
