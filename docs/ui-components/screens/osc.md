# Osc screen (`oscScreen`, `oscScreenTop`)

**Tabs:** Osc A (`osca`), Osc B (`oscb`), Osc C (`oscc`), Sub (`oscsub`), Noise (`oscnoise`). Each tab holds `Screen` (`oscScreen`) and `Screen Top` (`oscScreenTop`) plus per-tab items: the marker squares (`Overlay Marker osca left/right` ...), the instance picture (`Overlay Instance osca`), `Native Osc Missing Page`, `Native Osc Message` and the background sentinel (1180 2). **Pictures:** `../../screens/osc_a.jpg`, `osc_b.jpg`, `osc_c.jpg`, `sub.jpg`, `noise.jpg`.

## What it shows

`oscScreen` (below per-tab items) holds the modulation editor and targets title/keyline (`Native Targets Keyline`, `defs_osc.json`), `oscNativeSurface` (`0 0 1280 628`), the per-form settings (`oscNativeSettingsLayer`), the detail pages (`oscNativeDetail`: one unified `oscDetailGrid` 8 columns repeated × 4 rows at `y = 172 + 116*r`, tile height 92, blend dials, BACK/LOAD actions), and the shared A/B/C tune card (`oscNativeTune`). `oscScreenTop` (above per-tab items and above `Overlay Background Sentinel osc*`) holds `oscNoteMask` (twelve notes, `640 404 474 120`), `Native Osc Detail Title` (`IndexedEnabling/1/2/Parameter 3901` so it never steals header taps when empty) and keyline, `Native Osc Graph Frame` (`drawNativeBlock_1272x200`, `4 68 1272 200`), and `Native Osc Block 0..7` (`y = 156, 272, 388, 504`).

The oscillator display (`OscDisplay`, `osc_display.h`) is drawn by the plugin under the native controls (`osc_page.h`). On the Osc A / B / C root page for multi-frame wavetables, a pill toggle (`wave3dToggleRect`, `>= 56 x 56`, sized for the widest `OscDisplay::waveViewName` + theme spacing inside `kDisplay`) cycles `kWaveViewCycle`: **2D** (`0`), **STACK** (`1`), and **3D** (`2`, perspective waterfall; `tabView(kTabViewWaveView)`). The 32-bit ARM build (`Key 61`) offers **2D** and **STACK** only. When a list popup opens inside `MenuOverlay`, the host dims/blurs the page and takes the overlay display plane off while the popup stays open.

On Osc A / B / C (`oscmodel::abcpage`), controls sit in five zones:

- **Header (`oscHeaderAbc`, `1280 x 56`)**: `OSC A/B/C` title (`67 px` slot), `POWER`, `TYPE` (`220`), `SOURCE` (`580`; tapping `Table` or `Source` opens the wavetable or content browser directly—no separate `BROWSE` cell), `OPTIONS` (`83`), `DETAIL` / `UNISON` (`76`), and the Filter selector route cell (`filterSelectorRoute_150x40`, `150`; see [../../filter_selector.md](../../filter_selector.md)). Focus follows the header rules in [../../dsp-knowledge/skin-host-behaviour.md](../../dsp-knowledge/skin-host-behaviour.md) (`ignoreMousePresses: true` on header forms, `acceptsHWFocus: "Children"` on instances).
- **Left column (`kLeft 8 64 252 200`)**: read-only `LEVEL` (`8 64 122 64`) and `PAN` (`138 64 122 64`) 56 px dials above `oscNativeTune` (`8 138 252 126`, 2×2 grid of `122 x 48` fields: `OCT`, `SEM`, `FIN`, `CRS`).
- **Display (`kDisplay 268 64 636 428`)**: waveform / spectrum / sample view (`OscDisplay`), empty-state `LOAD SAMPLE` / `LOAD INSTRUMENT` / `LOAD A/B/C` buttons where applicable, and the bottom-right wave view toggle on multi-frame wavetables.
- **Bottom row (`kRows 8 500 1264 120`)**: four `310 x 120` `DialBlock` slots (`blockAt(0..3)`, 8 px gap; [../../dial_block.md](../../dial_block.md)):
  - *Wavetable / Multisample / Sample / Spectral*: `UNISON` (`DETUNE`, `BLEND`, `VOICES` list), `PHASE` (`PHASE` + `RAND` on Wavetable, `PHASE` on Sample/Spectral, `RAND` on Multisample), `WARP 1` (`AMOUNT`, `PHASE`, type list), `WARP 2` (`AMOUNT`, `PHASE`, type list; disabled types use `_off` blocks).
  - *Granular*: `GRAIN` (`DENS`, `LENGTH`), `RANDOM` (`OFFSET`, `DIR`), standalone `WARP` type choice (`blockAt(2)`), standalone `PITCH` dial (`blockAt(3)`).
- **Right column (`kRight 912 64 360 428`)**: position dial at top (`1096 64 176 64`: `FRAME` / `TIMBRE` / `SCAN` / `POSITION`), `MAP` (`1096 136 128 48` on Wavetable), `TRACK` (`1096 192 125 48` on Wavetable, `1096 136 125 48` on other types), per-type detail page buttons (`ENV` on Multisample; `REGION`, `SLICE` on Sample; `FILTER`, `SCAN` on Spectral; `GRAIN`, `WINDOW` on Granular), and right-column controls (`OVERRIDE`, `VEL TRACK` on Multisample; `VOICES`, `LOOP`, `LEN RAND`, `PAN RAND`, `LVL RAND` on Granular).

**Remaining pages and how they are reached:** `OPTIONS` (header button `OPTIONS`), `DETAIL` / `UNISON` (header button `DETAIL` / `UNISON`), `MAP` (Wavetable right column), `ENV` (Multisample right column), `REGION` / `SLICE` (Sample right column), `FILTER` / `SCAN` (Spectral right column), `GRAIN` / `WINDOW` (Granular right column), per-control Modulations (long press), and popup choice/browser lists (`nativeListOverlay`).

**Lists ([AGENTS.md](../../../AGENTS.md#lists-owner-2026-11-28-popup-decision-2026-11-29)):** Every choice list, the two-level WARP list, the wavetable/content browsers (`oscHeaderTable` / `oscHeaderSource`, `LOAD` / `LOAD A/B/C`) and modulation `+ ADD` open in the shared host `MenuOverlay` popup (`nativeListOverlay`: 110 px host title bar, 426×690 drawer, seven `nativeListRow_426x72` rows). Tapping a final choice applies or loads it at once while the popup stays open with the current row marked for auditioning; tapping beside the drawer closes it.

## One component, three forms

The five tabs run the same component. The plugin binds the oscillator by the view index (1 Sub, 2 A, 3 B, 4 C, 5 Noise) and publishes which settings layout is live; the layouts in `oscNativeSettingsLayer` are gated by `kOscSettingsView` (`IndexedEnabling/<k>/9/`) and the source power handle (`kOscPower`) using disabled control variants when off.

Osc A/B/C share ONE `oscNativeAbcSettings` instance, ONE `oscHeaderAbc` instance, and ONE `oscNativeTune` hierarchy (retargeted via `Parameter 3004..3021` `OscAbc0..17`, `Parameter 3022..3025` Tune SEM/FIN/CRS/TRACK, `Parameter 3026` `kOscAbcTitle`, `Parameter 2965` power, `Parameter 2999` routing; `SettingsBank::publish` bumps revisions on source switch so in-flight gestures from the previous oscillator are rejected). Parameter `3006` (`AbcReservedBrowse`) and OscUi id `115` remain reserved under the append-only rule.

Detail pages share ONE `oscDetailGrid` (gated `RangedEnabling/3/5/6/Parameter 3334` for `Plain`, `Graph`, `GraphWithLoad`):
- `Plain` (`OPTIONS`) uses unified rows `0..3` (`block / 2`) and `Native Osc Block 0..7`.
- `Graph` pages keep the graph display (`4 68 1272 200`, `kLoadY = 196`) above and map block rows to unified rows `1..3` (`block / 2 + 1`) and `Native Osc Block 2..7`.
- Per-row tile definitions carry only the menu kinds reachable in that row: row 0 `oscDetailTileNoMenu` (`{}`), row 1 `oscDetailTilem0m1m2m4m7m8` (`{0,1,2,4,7,8}`), row 2 `oscDetailTilem5m6m9` (`{5,6,9}`), row 3 `oscDetailTilem3` (`{3}`).

| Part | Osc A / B / C | Sub | Noise |
|---|---|---|---|
| Settings / blocks | `oscNativeAbcSettings` (TYPE, SOURCE, position dial, MAP, PHASE/RAND, UNISON/WARP/GRAIN/RANDOM/PLAYBACK blocks, right-column type buttons & controls) | `sub.*`: WAVEFORM menu (693×72), OCT, CRS, PHASE, ENV 1, MONO, FREE RUN | `noise.*`: KIND (417 beside SOUND, or 838 alone), SOUND, PITCH, FINE, KEY TRACK, FILTER, STEREO, ENV 1; sample variants add START, RANDOM, LOOP, BOUNCE (107 px cells) |
| Tune area | `oscNativeTune` (`8 138 252 126`: OCT, SEM, FIN, CRS; TRACK in right column) | none (OCT and CRS are in the settings) | none |
| Missing Page / Message bounds | 84 72 826 48 / 8 210 978 40 (the right column stays free) | 84 116 1112 48 / 8 234 1264 40 | 84 116 1112 48 / 8 234 1264 40 |
| Detail blend dial | `BLEND` in UNISON block | `sub_blend` | `noise_blend`, `noise_sample_blend` |

Read-only `LEVEL` / `PAN` (`oscNativePanLayer`, `oscNativeLevelLayer`: left column on A/B/C, bottom right on Sub/Noise) and routing (`filterSelectorRoute_150x40` in `oscHeaderAbc`, `oscNativeRoutingLayer` on Noise/legacy) bind to the shown source.

## Data

Handles by block (`shell-mpc/native_ui_params.h`): `kOscBase` (source, routing, visibility; `shell-mpc/native_osc_controls.h`), `kOscPower`, `kOscRoutingBySource`, `kOscSettingsView`, `kOscSettings`, `kOscAbcSettings`, `kOscWarpLayout`, `kOscDetail` (`native_osc_detail.h`), `kOscRootLoad`, `kModTargets` (the targets pages), `kNoteMask`, and the text lines `kNativeText` / `kDrawText` / `kTextGate` (titles, missing-page and message labels). The engine parameters of the oscillators (`osc1.*` .. `osc3.*`, `sub.*`, `noise.*`) are bound directly by the cells.

## Q groups

Per form (`buildFullGroups` in `shell-mpc/overlay/osc_ui.h`): A/B/C: Basic [TYPE, SOURCE, position], UNISON [VOICES, DETUNE, FIN] (Spectral: [VOICES, DETUNE]) and WARP [WARP 1 TYPE, WARP 1 AMOUNT, WARP 2 TYPE, WARP 2 AMOUNT] + PHASE [BLEND, W1 PHASE, W2 PHASE] (Multisample adds Velocity [OVERRIDE, VEL TRACK]; Granular uses GRAIN [DENS, LENGTH, WARP], PLAYBACK [OFFSET, DIR, PITCH, FIN], Velocity [VOICES], Random [LEN RAND, PAN RAND, LVL RAND, LOOP]); Sub: Basic [WAVEFORM, OCT, CRS, PHASE], BEHAVIOUR [ENV 1, MONO, FREE RUN]; Noise: Basic [KIND, SOUND, FILTER, STEREO], TUNE [PITCH, FINE, KEY TRACK, ENV 1], PLAYBACK [START, RANDOM, LOOP, BOUNCE] for samples. Hidden controls are no members and the group closes up. `LEVEL`, `PAN`, and `ROUTE` have no Q slots here (Mixer owns them).

## C++ owners

`shell-mpc/overlay/osc_ui.h` (rows, Q tables, native bridge, `prepareStandaloneRoot`), `osc_model.h` (cells and rectangles), `osc_page.h` (page of the tab), `osc_spec_page.h` (detail pages of the types), `osc_display.h`, `osc_presets.h`, `wavetable_browser.h`, `play_osc.h` (source numbering); `shell-mpc/native_osc_controls.h` (`osc::Bank`, `osc::SettingsBank`), `native_osc_detail.h` (`oscdetail::Bank`).

## Leave / enter and cold pre-population (AGENTS.md page-loading rules 6, 7, 9)

- **Cold pre-population (rule 7):** `PluginInstance::preparePlayPresentation()` (startup, `effSetProgram`, `effSetChunk`) seeds the Osc A root presentation (`nativeOsc`, `nativeOscSettings`, `nativeOscWarpMask`/`nativeOscSourceLabel`, `nativeOscDetail`) suspended (`interactive = false`) without claiming gestures or Q groups, and signals `preparedOscTabDue`/`preparedOscSettingsDue`/`preparedOscDetailDue` so the display pollers publish the initial read-only values once.
- **Leave (`OscPageUi::leftTab`, rule 6):** Closes popups/modulations/note-mask (`setNativeActionPopup(-1)`, `hideNativeModulations`, `hideNativeNoteMask`, `dropGesture`) and suspends input via `suspendNativeOsc()` (or `suspendNativeOscRoot()` if leaving from a detail subpage or switched source), disarming `post`/`take` and renewing input revisions while keeping the last published root handles readable by host `getParameter`/`effGetParamDisplay`. While suspended, `nativeOscPoll`, `nativeOscSettingsPoll`, and `nativeOscDetailPoll` return without emitting zero bursts.
- **Enter (`OscPageUi::update`, rule 9):** Re-arms all three banks (`interactive = true`) and publishes fresh values. `reportNativeValue()` arms `nativePagePaintUntil` (`kNativePaintWindowMs = 150 ms`) on `kOscBase + kVisibility`, `kOscBase + kSource`, and `kOscSettingsView` for both `0 -> visible` and `visible -> visible` transitions, and `nativeOscSettingsPoll`/`nativeOscDetailPoll` request metadata refreshes via `requestNativeControlNames()`.
