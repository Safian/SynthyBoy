# Play screen

**Tab:** Play (`play1`, function key Play, first sub-tab): one tab body, no screen family. **Picture:** `../../screens/play.jpg`.

## What it shows

Three panels side by side (`shell-mpc/overlay/play_view.h` draws the oscillator cycle, the envelope curve with the live dot and the LFO shape with the live cursor of the instances the three selectors name; the controls are native components):

- **Oscillator panel** (left third): the header selector (`playOscHeaderSelectorRoutedW288` beside `playOscRouteHeader`), per source (Osc A, Osc B, Osc C, Osc D, Noise) a power button, the type / noise sound field, the pan and level dials (`playOscPan56`, `playOscLevel56`), the source / waveform / filter field, and the route header (`playOscRouteHeader`). The controls of the five sources occupy the same place; the plugin publishes the set of the source `Play Osc` selects, and each field is a `NativeActive` / `NativeInactive` pair gated by that source's power handle (`IndexedEnabling` on the power parameter).
- **Envelope panel** (middle): the header selector (`playEnvHeaderSelectorW388`) and the Attack, Decay, Sustain, Release dials (`compactNativeDial56`).
- **LFO panel** (right): the header selector (`playLfoHeaderSelectorW396`), the shape / style, rate, division, sync (HZ, BPM, KEY buttons or the sync field), stereo, rise and smoothing controls; the LFO display frame (`drawNativeBlock_396x328`, 864 74 396 328). The set of controls depends on the LFO kind (LFO or random) and on the sync mode (rate or division); smoothing has an `Off` readout twin.

Texts: `Native Osc Missing Compact` (a source that is missing) and `Native Osc Message`.

## Definitions

`skin/defs_play.json` (41 definitions: the header selectors and the titled `play*Titled` fields (the oscillator's ONE dropdown is `playOscSourceTitled`, 408 px: the source name large, the type name as the caption above it, bound by the instance alias `TypeName` to the type's handle; the former `playOscTypeTitled` is gone), each list field opening `nativeListOverlay` (in `defs_common.json`) via `Show Overlay` and a "list open" Button (`ListOpen`, `buttonId` = list code, isolated in `playOctaveListTrigger` on `playOscNumberField116`), the 56 px dials `compactNativeDial56`, `compactNativeRiseDial56`, `compactNativeSmoothWithIndicator56`, `compactNativeSmoothReadout56` and their NativeActive/NativeInactive pairs).

## Data

The three selector parameters `Play Osc`, `Play Env`, `Play LFO` and the 24 Play proxies (the legacy prefix, [../../MPC.md](../../MPC.md), "Parameter order" and "Play selectors and proxies"); blocks of `shell-mpc/native_ui_params.h`: `kPlayOsc` (`native_play_osc.h`), `kPlayEnvLfo` (`native_play_env_lfo.h`), `kPlayLfoStandard`, `kPlayLfoStandardSync`, `kOscPower`, `kNativeText`, `kPlayList` ("Play List", Parameter 3902), the list cells (`kModBoardControl`, `nativeui::modboard`), list flags (`kListState`, `kListCurrent`) and the list names (`setNativeListText`). The Play page keeps its own selection, independent of the Env, LFO and Osc tabs.

### Lists: popup overlay, immediate auditioning

Every Play choice list opens inside the shared `MenuOverlay` popup (`nativeListOverlay` in `skin/defs_common.json`: 426 px drawer under the 110 px host title bar naming the list (one generated popup per title, `components/native/choice_list`), 10 rows a page (9 on a deeper level, below the back arrow row), row arrows, the current row in SemiBold, the pager row (`‹ PREVIOUS` / `NEXT ›`) below the rows, each half only when that page exists; see [AGENTS.md](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists-owner-2026-11-28-popup-decision-2026-11-29)). Alongside `Show Overlay`, a radio Button writes the list code into "Play List" (`shell-mpc/native_choice_list.h`: stepped integer 0..14, not automatable, never stored, getParameter 0, empty display; 250 ms debounce). `PlayView` (`openList`, `publishList`, `applyListRow`) opens the list on the page of the current row and stays active via `Controller::pumpPopupList` while `MenuOverlay` hides the display plane: a final row tap writes the value at once, updates the current-row mark and keeps the popup open; a tap beside the drawer lets the host close `MenuOverlay`, which `Controller` detects when page markers return (or after the open guard timeout).

| Code | List (title) | Rows, names from | Applied through |
|---|---|---|---|
| 1 | Source (the ONE list of the oscillator: TYPE and SOURCE are one dropdown, owner 2026-12-01) | three levels: level 1 the six types (every row opens a level), level 2 the wavetable categories, the content roots / folders, or (Sub) the six waveforms, level 3 the tables of a category or the files of a folder; the title is TYPE, the type name, the category or folder | `OscUi::openCompactSourceList` / `chooseCompactSourceRow` / `compactSourceUp`: a type, category or folder row only navigates; a final row writes `oscN.type` first (only when it differs), then the table, the file request or the Sub waveform (`OscUi::selectPickedType`) |
| 2 | LFO / RND (SELECT LFO) | LFO 1..10, RND 1..4 (fixed names) | `uibind::chooseLfo` |
| 3 | NOISE SOUND | `noise.sample` choices | `OscUi::applyCompactNativeField` (Noise First) |
| 4 | LFO SHAPE | the shape choices of the standard LFO | `LfoUi::applyCompactNative` (Shape) |
| 5 | LFO DIVISION | the division choices | `LfoUi::applyCompactNative` (Division) |
| 6 | SELECT LFO | LFO 1..10 (fixed names) | `uibind::chooseLfo` |
| 7 | OSCILLATOR | Osc A, Osc B, Osc C, Osc D, Noise (fixed names: "Play Osc" has no choice list) | `IInstanceView::setPlaySelection (0, row + 1)` = `playSetSelector`, the selector write of `setParameter` |
| 8 | ENVELOPE | Env 1..6 (fixed names) | `uibind::chooseEnv` = `playSetSelector (1, ...)` |
| 9 | (retired) | was the TYPE list of the oscillator, now level 1 of code 1; the code stays reserved (the skin radio Buttons carry the codes by number) | |
| 10 | ROUTE | the seven `oscN.destination` / `noise.destination` choices | `OscUi::applyCompactNativeField` (Route: destination index) |
| 11 | LFO STYLE | `rlfoN.style` choices | `LfoUi::applyCompactNative` (Style) |
| 12 | LFO SYNC | `rlfoN.sync` choices | `LfoUi::applyCompactNative` (Sync) |

A list of a field opens only while that field is active (`PlayView::fieldListParam`, the NativeActive gates of the compact cells): the oscillator fields (`OscUi::compactFieldParam`) need the shown oscillator ON and the field present (Source, the one list of Type and Source: A..D; Route: A..D and Noise; Noise sound: Noise), Style and Sync need a random LFO (a standard LFO's mode is its HZ / BPM / KEY cells), Shape a standard LFO. The host's own handles of these fields only show the value: a host write to them is refused (`playoscui::Bank::listOnly`, `playenvlfo::listOnly`). A tap on a final row applies the choice immediately (the Source list: the type and the source in one gesture) and keeps the popup open (the plugin cannot close the host popup: `skin-host-behaviour.md`, "The popup cannot be closed by the plugin"); in a category or folder, the header back arrow goes up one level and restores the page holding the row just left; tapping beside the drawer closes `MenuOverlay` (and any open list also closes on a preset change, when the Play oscillator or shown LFO changes, or when leaving Play). While `MenuOverlay` is open the host dims/blurs the page and hides the plugin display plane.

## Tab exit and page loading

Play uses a read-only suspension pattern on exit (`suspendNativePlayOsc`, `suspendNativePlayEnvLfo`), disarming input while keeping compact oscillator, envelope, and LFO parameter bindings valid for host paint. On startup and after every program or chunk restore, `preparePlayPresentation` (`synthyboy_mpc.cpp:2256-2276,3715`) pre-populates these read-only bindings before host exposure, eliminating cold-load widget arrival lag.

## Q groups

Four groups published together (`PlayView::publishQ`): the oscillator's Basic, the envelope's ADSR, the LFO's RATE, and a fourth [LFO SYNC, OSC POWER, LFO MONO, none] of the shown LFO and oscillator. All are stepped targets. The header dropdowns are not Q members.

## C++ owners

`shell-mpc/overlay/play_view.h`, `play_osc.h`, `play_env_lfo.h`, `osc_ui.h` / `env_ui.h` / `lfo_ui.h` (their compact views), `shell-mpc/play_params.h`, `shell-mpc/native_play_osc.h`, `native_play_env_lfo.h`, `native_choice_list.h` (the Play List codes 1..12, their titles, the fixed row names and the request port; `IInstanceView::takePlayListRequest`), `overlay/native_choice_list.h` (the list cells), `play_osc_native_contract.h`. Retired unreferenced symbols (`85e92dbb`): `compactLabelRect`, 40 dead skin definitions, and 15 orphaned images.
