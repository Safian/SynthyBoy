# HEADER (design proposal v0; the oscillator screens use it)

The full-width top row of a page or of a Play third. The oscillator screen family (Osc A/B/C, Sub, Noise), Env 1-6 and LFO 1-10 / RND 1-4, the Note / Velo curve screens, the Mod matrix page, FX, and Master, Tuning, Voice and Macros use it (see "Skin: the oscillator headers", "Skin: the Env and LFO headers", "Skin: the curve and Mod headers", "Skin: Master, Tuning, Voice, Macros" and "Skin: the FX header" below); Play does not and will not ("Play: no Header"). The catalogue (`kepes-katalogus.html`) shows twenty examples. Source: `components/native/header/header.py`, examples: `components/native/header/catalog.json`, test: `scripts/tests/test_native_header_catalog.py`.

## Geometry (tokens in `components/sizes.json`)

| Token | px | Meaning |
|---|---|---|
| `header.height` | 56 | the row |
| `header.padding` | 8 | the one margin, the same on all four sides (left, right, top, bottom); the content row is `height - 2 * padding` = 40 px (`height.intermediate`) |
| `header.gap` | 8 | between components |
| `header.page.width` | 1280 (`screen.width`) | a page; the display tab area is 1280 x 628 |
| `header.panel.width` | 400 | a Play third |
| `header.dropdown.min_width` | 220 | width of a fixed dropdown, minimum width of the flexible (fill) one |

## Zones

Order in a page header: [title] [POWER] [page controls] ... [common buttons].

- LEFT: the screenTitle first, at the padding (the Label component's screenTitle: `font.page_title`, `text.value`; its width comes from the text), then the module POWER button (40 x 40; only on pages or panels of modules that can be switched off) one `header.gap` after the title. Modulators (Env, LFO, RND) and Master have no POWER: the header is just the title.
- CENTRE: page-specific controls after one gap (40 px: dropdown, text buttons; all as high as the content row): dropdown (selector recipe), text button (button recipe). The centre contents per page in the catalogue are EXAMPLES, not a decision.
- Flexible control: at most one centre control (the dropdown) is marked `"fill": true` in the catalogue data. It takes all the room between the left and the right group (width = row - side paddings - the other widths - the gaps); `header.dropdown.min_width` is its minimum. Title, POWER and the common buttons keep their size.
- RIGHT: the common buttons, right-aligned, `header.padding` from the edge: MORE, text buttons, dropdowns, labels, or 40 × 40 `IconButton`s (`icon`).
- The header of a Play third is the module selector dropdown at third width (`header.panel.width`); the oscillator's header also holds the POWER button and the ROUTE choice.
- POWER off: the POWER icon is unlit and the centre controls take the disabled look (`style.dim_artwork`, the artwork of `apply_control_state`). Title and common buttons stay; per-slot `icon` entries in the right zone carry their own `state` (`"on"` | `"off"` | `"disabled"`).

## Recipes used (no new look)

The Button and IconButton recipes (`button.render_sample`, `icon_button.render_sample`; look legacy: gradient fill, no flat button anywhere in the header), `label.render_label` (title), `selector.render_dropdown_variant` (dropdown: value only, centred, no label: the Play-third look; placement none, align center) `font.page_title` title text. POWER is an IconButton, MORE is a text Button (no more icon).

## The spec (owner decision 2026-11-28: a spec list, not a growing number of types)

A header is DESCRIBED by one plain JSON spec; the catalogue examples in `components/native/header/catalog.json` ARE such specs; they describe the catalogue pictures (the skin definitions are maintained by hand, see "Skin: hand-maintained"):

```
{"id": "...", "file": "header-x.png", "width": "page" | "panel", "caption": "...", "alt": "...",
 "zones": {"left": [slot, ...], "centre": [slot, ...], "right": [slot, ...]},
 "skin": {"def": "<form definition name>", "page_gate": ["<handle>", ...]}}        <- only for a header that is built into the skin
```

One example per slot kind (`kind`, then the fields; every slot may carry `role` and, for the skin, a `skin` block):

| Zone | kind | Example | Fields |
|---|---|---|---|
| left | `title` | `{"kind": "title", "text": "OSC A", "slot": 67}` | `text`; `slot` = reserved width in px (a family of pages with different titles keeps POWER fixed) |
| left | `power` | `{"kind": "power", "state": "on"}` | `state` on / off (the catalogue picture; the skin always gets both looks from the one slot) |
| centre | `dropdown` | `{"kind": "dropdown", "role": "type", "value": "Wavetable", "width": "header.dropdown.min_width", "fill": true}` | `width` (size token) or `width_px`; `fill` (at most one); `height` token |
| centre | `field` | `{"kind": "field", "role": "oct", "name": "OCT", "value": "+0", "width_px": 112, "box_px": 68}` | name outside, value box inside; `caption` (`"Name"` or `"Value"`): the skin face is blank and the host draws the name in a Label bound by the handle `Hdr<Role>Caption` (the Voice step value shows the selected row's name) |
| centre | `button` | `{"kind": "button", "role": "browse", "text": "BROWSE"}` | `text`; `width_px` (a fixed width); `on_text` (a toggle: its own text while pressed / active, same width; only in a header without POWER) |
| right | `more` | `{"kind": "more"}` | the common MORE button |
| right | `dropdown` | `{"kind": "dropdown", "role": "route", "value": "Filter 1", "width_px": 150}` | as the centre dropdown |
| centre | `segment` | `{"kind": "segment", "role": "modeAll", "text": "ALL", "selected": true}` | one button of a switch group: plain look, and in the skin also the selected look (`action_art` look `active`, the RadioGrid selected button); optional `width_px` fixes the segment width (e.g. `80` px on FX); `selected` only draws the catalogue picture |
| right (or centre) | `button` | `{"kind": "button", "role": "targets", "text": "TARGETS"}` | a page text button; the right zone takes the same text button as the centre (the modulator screens' TARGETS, the curve screens' INIT / UNDO / DEL POINT, the Mod ADD) |
| right | `icon` | `{"kind": "icon", "icon": "trash", "state": "off"}` | one 40 × 40 `IconButton` (`icon` in `power` \| `trash` \| `move_left` \| `move_right`, `state` in `on` \| `off` \| `disabled`, optional `look` `filled` \| `ghost`) rendered via `icon_button.render_sample` |
| centre / right | `label` | `{"kind": "label", "role": "count", "width_px": 180}` | a live value the host draws (Mod slot count): room in the layout, no picture; the skin block is `{"label": {"size", "colour", "justify"}}` |

Another screen is only a spec. Env 1 (title + TARGETS), no POWER:

```
{"id": "env-1", "width": "page", "zones": {"left": [{"kind": "title", "text": "ENV 1"}],
 "centre": [{"kind": "button", "role": "targets", "text": "TARGETS"}]}}
```

and Filter 1 (title, POWER, MODEL dropdown filling the row, MORE): `left` title + power, `centre` one `dropdown` with `"fill": true`, `right` `[{"kind": "more"}]`.

## Skin: hand-maintained (owner, 2026-11-28)

The header definitions and instances of the skin (`*Header*` in `skin/defs_*.json`, the instances in `skin/TUI.json`) and their faces (`skin/hdr_*.png`) are edited directly in the skin, like every other skin definition. No generator writes them. The catalogue examples are the design reference (layout, sizes, looks); a change of a header in the skin follows them and the skin rules in `AGENTS.md`. The faces `skin/hdr_*.png` are updated by hand when the look of a cell changes (rule in `AGENTS.md`, "Skin editing").

## Skin: the Env and LFO headers (owner order 2026-11-28)

`skin/defs_env.json` (`envHeader`) and `skin/defs_lfo.json` (`lfoHeader`, `lfoHeaderWave`, `lfoHeaderStyle`; the shared TARGETS button `hdrTargetsButton` is in `skin/defs_common.json`) follow the examples `env-page` and `lfo-page`. Both are modulators: title only, no POWER.

- One instance per tab (`Env 1 Header` .. `Env 6 Header`, `LFO 1 Header` .. `RND 4 Header`) sits in the tab itself, in place of the caption (`Native Caption env<n> 0`, `Native Caption <view> title`): the title is the Name label `WithName[ENV 1]/Parameter 2934` (LFO: `Parameter 2820`), text 40 px, so the title is a Header title now, not a static caption. The Env title keeps the caption's gate (`IndexedEnabling/0/2/Parameter 3588`, hidden while the list page shows) as `HdrTitleGate`.
- Env: title left, the TARGETS button right-aligned (right zone `button`); the cell keeps the former `envNativeTargets` behaviour (inert definition, inner Button id 1 of 1 on `Parameter 2934`, gate `NonZero/Parameter 2921`, instance focus `Yes`).
- LFO / RND: title (slot 79 px = "LFO 10", so the dropdown never moves), the dropdown filling the row and the TARGETS button right. The dropdown slot holds two alternative cells with the former gates: `Waveform` (`Parameter 2820`, `RangedEnabling/1/3/7/Parameter 2825`) and `Style` (`Parameter 2821`, `RangedEnabling/4/6/7/Parameter 2825`), both opening the plugin list via their `list open` Button (`ListOpen`); the button is the former `LFO 1 Native Action 1` (id 1 of 1 on `FromGesture/Parameter 3662`, gate `RangedEnabling/1/6/7/Parameter 2825`, inert definition as the editor it sat in).
- Geometry follows the Header: 40 px controls 8 px from the top (the former cells were 56 px high); the TARGETS button is the Button recipe at its text width (84 px; it was 160 / 200 px); the dropdown shows the value only (the WAVEFORM / STYLE caption inside the box is gone). The C++ rectangles (`env_ui.h` `geo_.targets`, `lfo_layout.h` `targets` / `namedPicker`) are not drawn or hit in the skin build and were not changed.
- The target tags of the Env row (`envScreenTop`, `Env Native Tag`) are page content between the title and TARGETS, not Header slots; they stay as they are.
- Proof: a script resolved, per tab (Env 1-6, LFO 1-10, RND 1-4), the (handle remap, button id, group, focus, gates, actions) records of the header items before and after: all 116 records match.

## Add an example

Add a spec to `header.examples` in `components/native/header/catalog.json` (format above), then redraw the pictures.

The catalogue pictures are redrawn with the component's own recipe on explicit command (output committed); the catalogue page `docs/ui-components/kepes-katalogus.html` is hand-maintained: edit it directly.

The test checks that every example is 56 px high, content 40 px with 8 px on all four sides (left, right, top, bottom), zones in order without overlap, nothing wider than the room.

## Dropdown height and look

The Header dropdown is the Selector's value-only, centred variant (`selector.render_dropdown_variant`, placement `none`, align `center`) with the Voice selector's contrast: fill `selector.dropdown.top` #141a38 to `selector.dropdown.bottom` #0b0f24, keyline #27306a. It exists at 32 / 40 / 48 px (`selector.dropdown.size.<px>`: value em 18 / 22 / 24, chevron, `pad_x`); an example picks its height with the optional `height` field (a `height.*` token), default `height.intermediate` (40). The skin's dropdowns keep the `neon` look.

## No left/right stepper

The Header has no left/right stepper (arrow selector, carousel): every choice is the dropdown (value centred, 40 px). The Osc A example's SOURCE control is a dropdown; the Header module has no stepper kind. A value that does not fit is left-aligned and cut with an ellipsis, ending `selector.dropdown.chevron_gap` (4 px) before the chevron lane (available width = box - `pad_x` - chevron lane - chevron gap).

## Padding setting: 8 / 40 or 4 / 48

`header.padding` is the only margin token (there is no other margin token) and the header stays 56 px high, so the content row is `56 - 2 x padding`. Two settings are supported: padding 8 / content 40 (current: POWER and the buttons 40 x 40 or 40 high, dropdown 40) and padding 4 / content 48 (the buttons and the dropdown 48 high). Switching is the change of this one token; the Button, IconButton and dropdown recipes have both sizes (`button.size.40|48`, `selector.dropdown.size.40|48`). The tests assert the margin against the token, so both settings keep the same 8-or-4 px all around.

## Skin: the oscillator headers

The skin definitions `oscHeaderAbc`, `oscHeaderSub`, `oscHeaderNoise`, `oscHeaderNoiseSample` in `skin/defs_osc.json` are 1280 x 56 Header instances of the catalogue examples `osc-abc`, `osc-sub`, `osc-noise`, `osc-noise-sample`; each holds BOTH power states (no `...Off` twin). Their layout follows `header.layout()`; the textless faces are `skin/hdr_*.png`. On `oscHeaderAbc`, tapping `Table` (`oscHeaderTable`, `buttonId: 2` of `4`) or `Source` (`oscHeaderSource`, toggle switch) opens the wavetable or content browser directly; there is no `Browse` button (handle `AbcReservedBrowse` / Parameter 3006 is reserved). Everything is bound by handle remap names (`HdrTitle`, `HdrPower`, `HdrOn`, `HdrOff`, `HdrType`, `HdrTable`, `HdrSource`, `HdrOptions`, `HdrDetail`, `HdrRoute`, `HdrWave`, `HdrOct`, `HdrKind`, `HdrSound`, `HdrGate1/2`, `HdrOscGate`); one instance per form sits in `oscNativeSettingsLayer` with the gating of the `Osc A` / `Sub` / `Noise` cells.

- The page title is the header's Name label of the power parameter (`WithName[OSC A]/...`), not a tab caption any more; the three titles OSC A/B/C share one slot (`title_slot` 67 px) so POWER never moves between the pages.
- `oscHeaderAbc` layout (px, row 8 px from top, 40 px high, 8 px gaps): `OSC A/B/C` (`8..75`), `POWER` (`83..123`), `TYPE` (`131..351`, `220 px`), `SOURCE` (`359..939`, `580 px`), `OPTIONS` (`947..1030`, `83 px`), `DETAIL` / `UNISON` (`1038..1114`, `76 px`), Filter selector route cell (`filterSelectorRoute_150x40`, `1122..1272`, `150 px`). Sub: WAVEFORM fills, OCT is a number field (name outside, 68 px value box). Noise: KIND 220 + SOUND fills; with a sample the KIND dropdown takes the whole centre.
- `SOURCE` is a dropdown (value centred, chevron); its hit area is the cell's open trigger (`oscHeaderTable` id 2 of 4 / `oscHeaderSource` toggle).
- Recipe extensions made for it: right-zone `dropdown` (the Filter route), centre `field` (name + number box) and `title_slot`.
- C++: `layoutFull` (`shell-mpc/overlay/osc_model.h`) follows the `TYPE`, `SOURCE`, `OPTIONS` (`abcpage::kOptions`), `DETAIL` (`abcpage::kDetail`), and `ROUTE` (`routingArea`) rectangles of the abc column case. The Sub / Noise rows of that function keep their old generic layout (plain data only).
- The examples 7-11 of the catalogue are new and not yet approved by the owner (`approved` in `catalog.json` stays as it was).

## Skin: the curve and Mod headers (owner order 2026-11-28)

The curve and Mod headers have NO POWER, so the form has no `Power` button and no `HdrOn` / `HdrOff` gates, and no disabled look (the title is `WithName[<title>]/<any always-valid parameter>`; on Mod the title alone follows `HdrTitleGate`). The instances sit in the tab bodies.

- **Note / Velo** (`curveHeader`, one form, two instances `Note Header` / `Velo Header` in the tabs Note and Velo; example `curve`): title FILTER NOTE / FILTER VELO (slot 146 px, the title gate is the list page `IndexedEnabling/0/2/Parameter 3588` as the old caption's), right zone INIT (id 8 of 13), UNDO (9), DEL POINT (10), all on `Parameter 2870`, gated by the curve surface `RangedEnabling/3/4/5/Parameter 2842`. The three ad hoc buttons left `filterNativeCurveSurface`. The buttons are the Button recipe at 40 px (INIT 48, UNDO 63, DEL POINT 94 px wide, right aligned) instead of the 130 / 132 x 56 pictures.
- **Mod matrix page** (`modHeader`, example `mod`, instance `Mod Header` in the Mod tab): title MOD MATRIX (title gate `NonZero/Parameter 3806`), the mode switch ALL / BY SOURCE / BY DEST (`segment`, ids 1..3 of 4 on `Parameter 2936`, the selected one in the RadioGrid selected look), the group dropdown (260 px; the source cell `IndexedEnabling/2/4/Parameter 2936` on `Parameter 2937` and the target cell `IndexedEnabling/3/4/...` on `2938` are alternatives, both open the plugin list through their `list open` Button (ListOpen, `shell-mpc/native_choice_list.h`)), right: the slot count (`label`, `Parameter 3807`) and ADD (`FromGesture/Parameter 2939`); all gated by the matrix page `RangedEnabling/1/3/4/Parameter 2936`. `modNative_mode1/2/3_80x56` and `modNative_group_260x56` (and their pictures) are gone. NOT in the header: the detail page row (BACK, DELETE, SOURCE, TARGET ..., detail title) and the picker row (BACK, GROUPS, title): they are other pages of the same screen with other contents in the same row; the spec describes ONE row.

Proof (per tab Note, Velo, Mod): the resolved records (Buttons and value Labels: handle remap resolved, button id and group, the union of the gates, the enclosing actions) before and after are the same set; the focus flags and the unused `Caption` remaps of the old mode / group cells are not compared.

### Filter 1 / 2: `filterHeader` in `skin/defs_filter.json` (owner order 2026-11-29)

The row is `filterHeader` (`0 16 1280 56` inside `filterScreen`): `FILTER n` (title at x 8, 128 px, `Filter Native Title` / `Off`), the POWER switch (40 x 40 at x 140, `hdr_power_{on,off}_40x40.png`, the same faces as the Osc header; it left the response display), then the rest in a flow from the left at y 0 (tab y 16), 56 px high: the chain selector (x 188), F1 + F2 (x 248), MODEL (x 348, 391 wide), STYLE (x 743, 313) and CLEAN (x 1060, 96). The C++ mirror is `FilterGeometry` (`kHdr*` constants, `filter_geometry.h`); the display keeps only the expand button in its corner (`FilterDisplay::placeGraph`: the power rect is empty, the band of the plot belongs to the expand button).

Multi-parameter roles inside `filterHeader`: a Header-form is not limited to one parameter per role — `filterHeader` holds the per-model STYLE cells (`Filter Native Style *` / `Single Style *`, each bound to its own parameter and gated by `IndexedEnabling/<k>/27/Parameter 2860`), the per-model CLEAN cells (`Filter Native Clean 0` / `7`), and the per-filter disabled twins (`F1 off` / `F2 off`) for MODEL, STYLE and CLEAN. The title shows `FILTER n` only; ON / OFF is the POWER face and the title colour (`Title Off`).

## Skin: Master, Tuning, Voice, Macros (owner order 2026-11-28)

The four screens have no POWER: the header is the title and, on Tuning and Voice, controls. Each is a 1280 x 56 instance of a form in the screen's family file (`skin/defs_master.json` `masterHeader`, `defs_tuning.json` `tuningHeader` + cell `tuningHeaderScale`, `defs_voice.json` `voiceHeader` + cells `voiceHeaderStep`, `voiceHeaderLength`, `voiceHeaderStepValue`, `defs_macro.json` `macroHeader`) (examples `master`, `tuning`, `voice`, `macros`). Every handle, gate, button id and action is the former one (checked: the resolved Button / Label / action records of every tab before and after are identical, label font sizes aside); positions and faces follow the Header (title at 8 px, controls 40 px high in the content row; the old rows were 56 px high at y 4, the old title at x 64).

- **Master**: the title `MASTER` (the former `Native Caption master header 0`, same font and colour, now the Header title slot).
- **Tuning**: `TUNING & MPE` and the scale-input toggle (`Master Scale Input` -> cell `Scale Input`, handle `Parameter 3657`, gated by the Tuning view): a text button, 520 px wide, resting text `ACTIVATE SCALE INPUT` (offImage) and, while the mode is on, `KEY MODE · SELECT ROOT · TAP TO PLAY` (onImage). The old picture separated the three phrases with a small square; the Header's own font draws a middle dot.
- **Voice**: `VOICE CONTROL`, STEP dropdown (220 px, the plugin list through its `list open` Button), LENGTH number field (200 px, box 80, `fx editor number menu`), the selected row's step value (228 px, box 112, name from `FromGesture/Parameter 2961`). All three keep their former gate (`RangedEnabling/0/18/33/Parameter 2675`, bound as `HdrPage`) and are their own hardware focus stops (instance `Children`, cells `Yes`); the old three definitions `voiceNativeStepSelect`, `voiceNativeNumber`, `voiceNativeStepValue` and their faces are gone.
- **Macros**: the title `MACROS`, gated as before (`RangedEnabling/0/18/33/Parameter 2675`, `IndexedEnabling/0/2/Parameter 3835`). The targets sub-page and the picker have their own titles and are page content, not this header.
- **Page markers**: the title now starts at x 8, over the old marker spots (tab y 24), so the markers and the instance picture of these four views moved to tab y 1 (page y 111, the spot Play and FX use; x unchanged): `skin/TUI.json`, `shell-mpc/overlay/overlay_layout.json` and `overlay_layout.h`, `docs/dsp-knowledge/mpc-display.md`. Device check of the detection: open.

## Skin: the FX header

The FX screen (`fxHeader` in `skin/defs_fx.json`, catalogue example `fx-page`) uses the standard 1280 × 56 Header row with no left `POWER` button:

- **Left:** static `EFFECT` title (`font.page_title`, `text.value`).
- **Centre:** 3-segment Rack View Switcher (`MAIN` | `BUS 1` | `BUS 2`, 80 × 40 px `segment` buttons using `skin/hdr_fx_seg_{main,bus1,bus2}_80x40{,_sel}.png`); when inside a splitter band (`InBand == 1`), replaced by `< SPLITTER` (116 × 40 px button, `skin/hdr_fx_seg_splitter_116x40.png`) and the band breadcrumb label.
- **Right:** four 40 × 40 `icon` slots for the selected effect — `<` (`move_left`), `>` (`move_right`), `power`, and `trash` — using `skin/hdr_fx_{left,left_dis,right,right_dis,power_on,power_off,power_dis,trash,trash_dis}_40x40.png`. Per-effect sub-tabs and the rack-move dropdown live inside `fxEffectPanel` below the chain row, not in the screen header.

## Play: no Header (owner decision 2026-11-29)

Play keeps its three column headers; they are not Header instances and the rects below stay as they are. The text that follows is why the spec could not express them.

- **Play** (the three column headers: power 6,10 56 x 56; selector 62,10 360 / 288 x 56 with the 72 x 56 route field; envelope 446,10 388 x 56; LFO 864,10 396 x 56): the order is to keep these rects exactly (they align with the display containers and are mirrored in `shell-mpc/ui/play_rows.h`, `osc_model.h`, `lfo_layout.h`, `play_osc_native_contract.h`). The Header row is 56 high with 8 px padding and 40 px controls, the dropdown sizes are 32 / 40 / 48, and the column x offsets are not a zone flow, so the rects cannot come out of a spec. Needed first: an owner decision between the Header geometry in the Play thirds (rects move, the C++ mirrors change with them) and a Header variant with a 56 px content row, no padding and per-slot x.
