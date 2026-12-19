---
name: synthyboy-skin-lists-ui
description: SynthyBoy skin and native UI work for the MPC: skin JSON (skin/TUI.json, skin/defs_*.json, Q-Links), native controls and components, dropdowns, dial labels, the two list containers (host popup / in-page panel), native keyboard (TextEdit *), skin validation and format scripts, and the 10-point page-loading pattern. Use before editing any skin file, native component, list, text entry or screen load behaviour.
---

# SynthyBoy skin, native controls, lists and page loading

See [native component ownership](../../../components/AGENTS.md) and the [screen layout map](../../../docs/ui-components/screens/README.md). Close a UI change through the [hardware photo workflow](../mpc-screen-photo/SKILL.md).

## Skin editing
- The skin is split with the host's `importFiles`. `skin/TUI.json` keeps tabs, info and replacementStrings; definitions live in `skin/defs_<family>.json` (common, env, filter, fx, lfo, macro, master, mixer, mod, osc, play, tuning, voice), listed in its `importFiles`. A definition used by several families lives in `defs_common.json`; keys are unique across all files. After an edit run `python3 scripts/skin-format.py` (one element per line, lossless, keeps duplicate keys).
- Edit the shared screen definition for repeating tabs, not a local copy. The [screen layout map](../../../docs/ui-components/screens/README.md) lists the definitions and instances.
- Generated parts, never hand-edited (change the component or the table row, run `python3 scripts/sync-skin-from-components.py`; `--check` verifies; rules in [components/AGENTS.md](../../../components/AGENTS.md)): the components of `components/native/skin-sync.json`; the repeating tabs of `skin/TUI.json` (LFO 1..10, RND 1..4, Env 1..6, Osc A..D, Noise, Filter 1/2, Note, Velo; builders and instance tables in `components/native/tabs/tabs.py`); the definition families, one table in `components/sizes.json` per shape, read by one builder of the component that draws the control. `python3 scripts/skin-table-keys.py` lists the tables and their row keys; `python3 scripts/skin-shapes.py --hand` lists the hand-kept shapes. Every other definition is edited directly in `skin/defs_<family>.json` / `skin/TUI.json`. Do not add a tool that rewrites skin definitions from another description.
- The header faces `skin/hdr_*.png` are committed pictures nothing redraws: when the look of a header cell changes (token, size, Button or Selector recipe), update its `hdr_*.png` by hand in the same commit (draw the face with the recipe the cell uses, without text).
- Every skin change passes `scripts/validate_synthyboy_skin.py` (JSON Schemas `schemas/skin-tui.schema.json`, `schemas/skin-qlinks.schema.json` plus semantic checks, run before every install; `--schema-only` runs the schemas). It fails (ERROR) on a definition no tab reaches and on a skin PNG no reachable definition names: delete a screen's definitions and pictures together with its generator. A new host finding about the skin format (the host accepts or silently drops a shape) becomes a schema rule in the same commit; see "Skin install checks" and "Skin format schema" in [docs/MPC.md](../../../docs/MPC.md). A warning is not a pass on a device: prove warned forms on the device first.

## Control look and components
- Dropdowns (Selector): dark blue fill with a subtle vertical gradient (thin highlight line at the top, the lower half darkening slightly) and a lighter blue border; never a flat fill. The colours and the gradient parameters are tokens (`selector.dropdown.top`, `.bottom`, `.border`, `selector.dropdown.chevron_gap`), never literals. Theme tokens live only in `components/colors.json` + `components/sizes.json`, are shipped in `Content/` of the package and read by the plugin at start; a package without them is rejected.
- Dropdown layout: title left aligned above the box, value centred inside; a value that does not fit is left aligned, cut with an ellipsis, and never touches the chevron. Dropdowns replace left/right steppers and carousels on every screen.
- Use a native Button radio group (`components/native/button`) for two to four short options. The optional `columns` count wraps longer labels onto a second row. Other enumerated choices can use a dropdown (`components/native/selector`). Integer controls use a number field or dial.
- A screen never draws a control face with its own code: buttons, dropdowns, selectors, fields, radios, dials and sliders come from their component recipe (`components/native/<name>`). Test: change the component's tokens loudly and rebuild the skin images; every control of that kind on every screen must change. One that does not bypasses the component: fix it. A needed variant is added to the component and its catalogue entry, not to a screen file.
- A dial cell with caption and value beside the knob aligns BOTH labels left at the same x. This is a rule of the component, never overridden by a screen. Dials with labels above or below the knob stay centred.

## Lists
Every list of the plugin is shown in ONE container, chosen by ONE token: `list.container` in `components/sizes.json` (`panel` | `popup`; committed: `popup`). The plugin reads the token from `Content/sizes.json` at start (one binary serves both) and the skin carries the same container; each container is complete in its own mode and absent in the other: a popup skin has no `nativeListPanel` and no panel handle binding, a panel skin has no `nativeListOverlay`, no `MenuOverlay` and no `Show Overlay`. `scripts/validate_synthyboy_skin.py` checks the rules of the container the skin declares (a package whose token and skin disagree is refused); `scripts/tests/test_list_container.py` pins both.
- Swap: edit the token and run `python3 scripts/sync-skin-from-components.py` (`--list-container panel|popup` overrides the token), or build one package with the other container without touching the repository: `scripts/build-mpc.sh --list-container panel` (through `build-xl.sh` / `build-k61.sh`: `-- --list-container panel`).
- C++: both containers sit behind one interface chosen once from the token: `shell-mpc/list_container.h` (`ListContainer`: gate name and steps, how a session ends) and `shell-mpc/overlay/list_surface.h` (`PanelSurface` / `PopupSurface`). Rows, models, cell banks and opener slots are shared; only open, close and "is the list on screen" differ. Tests: `list_path_host`, `choice_list_host`, `host_popup_close_host`, `theme_loader_host`, `touch_host`.
- Opener pattern (both containers): an opener definition holds a transparent `ListOpen` Button and no other open action; a cell without one toggles `Data` on a tap (`list_open_actions (toggle=True)`). The instance whose `Data` is `Parameter N` maps `ListOpen` to `ResetOnGestureEnd/Parameter <slot opener>`, the slot being the index of `N` in `kSlotTable` of `shell-mpc/choice_list_slots.h` (reserve a retired slot with a negative offset and remove its skin bindings; keep the other opener indices). The plugin (`choiceListPoll`, display thread) opens the paged list with the names the host display of that handle uses and applies final taps with `applyChoiceSelection`. Screen-owned lists (Play via `kPlayList`, Osc browsers and LOAD, `+ ADD`, Mod, the Env / LFO / Filter / Macro pickers) use the same container. `scripts/validate_synthyboy_skin.py` (`check_choice_lists`) requires a matching skin opener for every active slot and rejects openers bound to reserved slots. Header cells get the variant from `components/native/header` (`"list": true`).
- A list ends one way (`shell-mpc/list_end.h`): a leaf row applies the value and ends the list (group rows, the back arrow and the pager only navigate); the container's own close path (popup: a tap beside the drawer; panel: `List Close`); a tab change (panel). Closing never writes the opener's field.
- Multi-level lists have group rows with an arrow and leaves; a single-level list has leaves only (`ChoiceList::Data.allRowsOpenLevel` / `rowOpensLevel`). A list opens on the group and page of the current leaf and marks it. The oscillator source list is one list (TYPE and SOURCE): level 1 the six types, level 2 categories / roots and folders (Sub: the six waveforms), level 3 the tables or files; moving through levels writes nothing, a final row writes `oscN.type` (when it differs) then the source (`OscUi::selectPickedType`) and ends the list.
- Long texts (`shell-mpc/host_strings.h`): a title that does not fit shows its end (`putElided`, the open folder of a path); a row name that does not fit keeps its start and its end around three dots (`putElidedMiddle`), so two names that begin alike stay apart.
- Data wheel: dead in both containers on the Key 61 (see `skin-host-behaviour.md`); no wheel navigation is built.
- Reference: `components/native/choice_list/choice_list.py`; `shell-mpc/native_choice_list.h` (`ChoiceList`), `shell-mpc/native_ui_params.h` (`nativeui::modboard`, `nativeui::liststate`); tests `shell-mpc/tests/choice_list_host.cpp`, `scripts/tests/test_skin_label_overlap.py`.

### Popup container (`popup`, default)
- Every list opens in the host overlay `nativeListOverlay` (component `components/native/choice_list`, `build_popup_definition`): a full-screen `MenuOverlay` (`0 0 1280 800`) with `Focus Lost`, opened by `Show Overlay` (`Mouse Down` and `Enter Pressed`, `handleName: "Data"`, `additionalData: "nativeListOverlay"`; `list_open_actions` in `components/style.py`) next to the `ListOpen` Button. The host draws the title bar (the name of the gate handle, `Select`), dims and blurs the page and takes the plugin's display plane off while the popup is open. The rows are the plugin's own (`nativeListRow_426x62`): the host draws no item names for an external VST2.
- Geometry: tokens `choice_list_popup.*` in `components/sizes.json` (drawer, ten rows of 62 px, pager row, back-arrow row).
- Gate: the `MenuOverlay` is bound to the plugin's handle `Parameter <kChoiceListOpen>`, which has `replacementStrings` `["-","List","-"]` (3 steps): the host closes a popup at a tap beside it only for a handle that has `replacementStrings`. Never bind the popup to the field's own parameter. The plugin names the handle `Select` (`ListContainer::gateName`).
- Close: a leaf row applies the value but the host keeps the popup open, so the overlay controller injects ONE tap beside the drawer (`shell-mpc/host_popup_close.h`, `overlay/touch_linux.h`), only while no page of ours is on screen. A choice-list session ends when the page markers return, or after `kPopupOpenGuardMs` when the popup never appeared (`ListContainer::endedByScreen`). A view-owned list is followed by the controller (`PopupSurface`): the page keeps running under the popup.

### Panel container (`panel`)
- The list is a PANEL of the page: the definition `nativeListPanel` (component `components/native/choice_list`), instanced as the LAST component of every tab (generated, `tab_instance`) and gated on the plugin's open flag `Parameter <kChoiceListOpen>`; no host popup. Pattern of Open MPC (`wrapper/popup.h`, https://open-mpc.github.io/workflow.html): the flag lives in the plugin, which sets it when a list opens and reports it back to 0 (`audioMasterAutomate`, display thread) when it ends. Measurements: [docs/dsp-knowledge/skin-host-behaviour.md](../../../docs/dsp-knowledge/skin-host-behaviour.md), "In-page list panel".
- The instance maps `Data` to the flag (an instance without a mapped `Data` stays hidden), `showWhenDataModelInvalid: Hide`, gate `IndexedEnabling/1/2/Parameter <flag>`; the flag handle has NO `replacementStrings` entry (the host would quantise it). The list title is the display text of `Parameter <kListTitle>`.
- Layout, back to front: `List Close` (transparent full-screen Button written through `ResetOnGestureEnd/Parameter <kListClose>`: a tap beside the drawer ends the list), the drawer, `Title Deeper` and `Back Arrow` (gated on `kDeeperLevel`), ten rows (`nativeListRow_426x50`), the two pager halves (`kHasPrev`, `kHasNext`), the title bar and the `List Title` Label. Everything must lie inside the tab (screen y 110 .. 738): the tab clips at 628 px. A flat list has ten items a page; a deeper level keeps its back-arrow row as row 0 and holds nine (`modboard::rowsPerPage`). Rows without a published gate (`ListRowGate`) stay hidden and take no touch.
- Current choice by weight, no marker: row names are `Titillium Web` Regular 36, the row whose current flag is 1 Bold 36 (`Value` / `Value current`, gated by `IndexedEnabling/0|1/2/Parameter <flag>`). A command list publishes no flag, so all its rows stay regular.
- A tab change under an open list leaves the panel on screen (measured); while a list is open the controller reads the page by its right marker only (`Detection::rightView`, `page_detector.h`) and requests a list end when that marker is gone or another page is whole (`controller.h`; test `shell-mpc/overlay/tests/list_path_host.cpp`). The plugin plane is off while a list is open.
- Enter key: a focused opener opens on Enter with `Enter Pressed -> Toggle Switch` on its `ListOpen` Button (SDK `ui-reference.md` action table).

## Skin rules measured on the device
Details and evidence: [docs/dsp-knowledge/skin-host-behaviour.md](../../../docs/dsp-knowledge/skin-host-behaviour.md).
- An instance with a non-empty `handle remapping` must map `Data`, or the host hides the whole instance.
- A definition uses plain alias names only (in `handle remapping` values and `additionalInvalidatingHandles`); every modifier (`FromGesture/`, `IndexedEnabling/`, `RangedEnabling/`, `WithName[]/`, `ResetOnGestureEnd/`) is written on `Parameter N` in the instance remap.
- Gate on exact 0/1 handles with `IndexedEnabling/1/2/`, on a "not zero" step handle with `RangedEnabling/1/<last>/<steps>/`; `NonZero/` hides nothing on a device and the validator rejects it.
- A `Label` or `Image` above a control in paint order takes its touch even when empty or `acceptsHWFocus: "No"`: gate it off when inactive or draw it below.
- Skin JSON carries duplicated `version` keys: never round-trip it through a plain JSON load/dump; run `python3 scripts/skin-format.py` and check it prints `rewritten`.

## Text input is the native keyboard
Use the [native text entry contract](../../../docs/dsp-knowledge/native-text-entry.md).

## Page-loading pattern: every screen loads the same way
The fast Key 61 page-load pattern (Voice, Master, FX card switch) applies to EVERY screen; a screen that breaks a rule is a defect. Measured facts: [docs/dsp-knowledge/mpc-display.md](../../../docs/dsp-knowledge/mpc-display.md).
1. **Compact tab tree:** keep each tab at about 450 expanded components, never above 1,000; measure by expanding `skin/TUI.json` + `skin/defs_*.json`. COUNT `repeats`: a definition with `"repeats": N` costs N times its nodes. A closed (hidden) layer costs the same. Find the cost with a bisect (empty one layer in the installed package, 3 samples), not by guessing.
2. **Retarget, do not duplicate:** one shared `<family>Screen` per repeating tab family and one retargeted slot bank instead of per-state, per-item, per-source or per-model copies.
3. **No blank-at-0 root gates:** bind standalone tab roots to direct engine params or always-valid cached handles, never a zero-default or cross-tab view gate; gate text-owned cells only on 0/1 `kTextGate`.
4. **Lean artwork:** plain `backgroundData` colour (`surface.canvas` from the active skin palette, `image: ""`) and shared control filmstrips; no large hidden modals (e.g. the keyboard) embedded across repeating tabs.
5. **Ordinary root frame:** `setUiFullOpen(false)` at every native root and on `leftTab()`; assert Frame 24 (`Parameter 225`) only for true plugin-drawn modals.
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
| `merge-branch-rebuild-skins.sh` | `[--keep PATH]... BRANCH...` | Merges each branch with one commit and rebuilds the skin archives from the merged skin. |
| `skin-overlay-depth.py` | `[--under-focus-stop] [SKIN_DIR]` | Where every definition with a `Show Overlay` action is instanced; with the option, the openers inside a focus stop (exit 1). |
| `skin-definition-parts.py` | `SKIN_FILE KEY...` | The actions and parts of a definition, one line per part. |
| `skin-instances.py` | `SKIN_FILE TYPE...` | Every instance of a component type with its bounds, gates and handle remapping. |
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
| `curve-host-frame.py` | `OUT.png WIDTH HEIGHT [--radius N] [--border N]` | Writes the host curve frame picture (ground and keyline, transparent corners) from the tokens `surface.canvas` and `panel.border`. |
| `skin-picture-ink.py` | `PICTURE... [--dir DIR]` | Per picture: size, box of the non-transparent pixels, most frequent opaque colour. |
| `render-recipe.py` | `OUT.png MODULE:FUNCTION 'JSON-KWARGS' [--then MODULE:FUNCTION 'JSON-KWARGS']...` | Calls a component picture recipe and saves its picture. |
| `skin-def.py` | `KEY... [--full]` | Outline of local definitions: actions, flags, one line per child part; `--full`: every value. |
| `skin-clone-node.py` | `FILE DEFKEY SOURCE [--new NAME] [--after NAME] [--bounds "X Y W H"] [--handle ENTRY]...` | Edits one child part of a hand-kept definition, or inserts a copy of it. |
| `skin-table-keys.py` | `[--table NAME [--values KEY...]]` | Row count and key use of the `*.skin_*` tables of `components/sizes.json`. |
| `skin-tab-nodes.py` | `[--skin-dir DIR] [--tabs NAME...] [--defs KEY...] [--children KEY...]` | Expanded component count per tab (page-loading rule 1) and per definition or child part. |
| `skin-colour-uses.py` | `COLOUR\|any [--by-definition] [--keys REGEX]` | Where a colour literal appears in the skin JSON. |
| `skin-recolour.py` | `FROM TO FILE TARGET...` | Changes a Label text colour in hand-kept definitions. |
| `skin-list-openers.py` | `TAB... [--skin-dir DIR]` | Every `ListOpen` hit button of a tab: rectangle on the page, centre, instance path. |
| `skin-picture-users.py` | `PATTERN [--skin DIR] [--paths]` | The definitions and tabs that name a picture. |
| `host-renumber-after-delete.py` | `INDEX FILE... [--check] [--doc]` | After a line left `shell-mpc/host_list.inc`: moves every later `Parameter N` of the files up by one. |
| `host-renumber-verify.py` | `OLD_DIR NEW_DIR [INDEX...]` | After a merge that met a renumbering: compares the `Parameter N` numbers of two skin folders per file, with the deleted indexes applied to the old side; a number on one side only is a line left at its old number or a real change. |
