# Play screen

**Tab:** Play (`play1`, function key Play, first sub-tab): one tab body, no screen family. **Picture:** `../../screens/play.jpg`.

## What it shows

Three panels side by side, each 408 px wide with one header, display and dial line (`ui::playrows::third`) (`shell-mpc/overlay/play_view.h` draws the oscillator cycle, the envelope curve with the live dot and the LFO shape with the live cursor of the instances the three selectors name; the controls are native components):

- **Oscillator panel** (left third): the selector (`playOscHeaderSelectorRoutedW288`), route header (`playOscRouteHeader`), power button, one source dropdown and two output dials. Each source uses its own `.on` key to gate its active and inactive faces. The source name stays readable, dimmed, while the oscillator is off. The inactive dial is a passive image containing the pointer. `playOscSourceTitled` reads `kPlayOscSource` under the `kPlayOscType` caption. For Noise it shows the selected sound and opens NOISE SOUND. The left dial always shows LEVEL. The right bipolar dial (`playOscPanDial`) reads and writes PAN for A–D and COLOR for Noise. The `kPlayOsc` view's display string supplies its caption. The modulation arc follows that same target. The source selector sits above both output dials.
- **Envelope panel** (middle): the header selector (`playEnvHeaderSelectorW408`) and the Attack, Decay, Sustain and Release dials (`playVerticalDial`). ADSR, LEVEL, PAN and the compact LFO share the caption, knob and value stack of `dial.vertical`. The overlay uses the same standard diameter to align the output dials’ live markers with the native rings. See [Play output modulation](../../dsp-knowledge/mpc-display.md#play-output-modulation) for the readout path.
- **LFO panel** (right): the header selector (`playEnvHeaderSelectorW408`), the shape / style, rate (hertz or, in BPM, the division; dim in KEY), sync (a vertical [LED radio group](../button.md#radio-groups) with HZ, BPM and KEY centred between RATE and RISE for shape LFOs, or a dropdown for random LFOs), stereo, rise and smoothing controls; the LFO display frame (`playLfoDisplayFrame`, 864 60 408 304). The set of controls depends on the LFO kind (LFO or random) and on the sync mode; the SMOOTH switch is the title above its standard Osc-sized dial, with the time below. Its `Off` readout keeps the title tappable.

Texts: `Native Osc Missing Compact` (a source that is missing) and `Native Osc Message` (also the reason when the graphics layer is off).

## Definitions

`skin/defs_play.json` defines header selectors, titled list fields, dials and readouts. `playOscSourceTitled` (408 px) shows the source below the `TypeName` caption. `ListOpen` buttons use the codes below. `playVerticalDial`, `playSmoothDial` and `playSmoothReadout` supply the compact LFO cells. A single RATE dial covers proxy states 1–6.

## Data

Play LEVEL and the matching oscillator page use the same engine key. For example, Play with Osc A selected, Osc A LEVEL and Mixer share `osc1.level`. Choose **Osc A Level** in automation. Choosing Osc B on Play leaves this lane assigned to A. See [Key 61](../../measurements/README.md#m-1049) and [XL](../../measurements/README.md#m-1050).

Use `python3 scripts/host-param.py osc1.level osc1.pan noise.filter` to resolve names to the current MPC handles. The [host table](../../dsp-knowledge/host-parameters.md) lists names and keys. Edit `play_osc_controls` in `components/native/tabs/tabs.py` and regenerate the skin. Route and source lists keep their menu-specific actions.

The three selector parameters `Play Osc`, `Play Env`, `Play LFO` and the envelope and LFO controls that follow the selection (`shell-mpc/host_param_map.h`, `shell-mpc/play_params.h`); blocks of `shell-mpc/native_ui_params.h`: `kPlayOsc` (`native_play_osc.h`), `kPlayEnvLfo` (`native_play_env_lfo.h`), `kPlayLfoStandard`, `kPlayLfoStandardSync`, `kNativeText`, the list cells (`kModBoardControl`, `nativeui::modboard`), list flags (`kListState`, `kListCurrent`) and the list names (`setNativeListText`). The Play page keeps its own selection, independent of the Env, LFO and Osc tabs.

### Lists: the list panel

Play uses the [shared list container](../../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists). Its radio opener writes a code to Play List (0–`ChoiceList::kLastPlayCode`, 250 ms debounce). The handle is transient and non-automatable, reads zero and displays no text. `PlayView` opens at the current row through `openList`, `publishList` and `applyListRow`.

| Code | List (title) | Rows, names from | Applied through |
|---|---|---|---|
| 1 | Source (the ONE list of the oscillator: TYPE and SOURCE are one dropdown) | three levels: level 1 the six types (every row opens a level), level 2 the wavetable categories, the content roots / folders, or (Sub) the six waveforms, level 3 the tables of a category or the files of a folder; the title is TYPE, the type name, the category or folder | `OscUi::openCompactSourceList` / `chooseCompactSourceRow` / `compactSourceUp`: a type, category or folder row only navigates; a final row writes `oscN.type` first (only when it differs), then the table, the file request or the Sub waveform (`OscUi::selectPickedType`) |
| 2 | LFO / RND (SELECT LFO) | LFO 1..10, RND 1..4 (fixed names) | `uibind::chooseLfo` |
| 3 | LFO MODE | the `sync_type` choices of the shown LFO | `LfoUi::applyCompactNative` (Retrig) |
| 4 | LFO SHAPE | the shape choices of the standard LFO | `LfoUi::applyCompactNative` (Shape) |
| 5 | SELECT LFO | LFO 1..10 (fixed names) | `uibind::chooseLfo` |
| 6 | OSCILLATOR | Osc A, Osc B, Osc C, Osc D, Noise (fixed names: "Play Osc" has no choice list) | `IInstanceView::setPlaySelection (0, row + 1)` = `playSetSelector`, the selector write of `setParameter` |
| 7 | ENVELOPE | Env 1..6 (fixed names) | `uibind::chooseEnv` = `playSetSelector (1, ...)` |
| 8 | ROUTE | the seven `oscN.destination` / `noise.destination` choices | `OscUi::applyCompactNativeField` (Route: destination index) |
| 9 | LFO STYLE | `rlfoN.style` choices | `LfoUi::applyCompactNative` (Style) |
| – | NOISE SOUND | `noise.sample` choices; opened by the Source field while the Noise is shown | `OscUi::applyCompactNativeField` (Noise First) |

The codes are `ChoiceList::PlayCode` (`shell-mpc/native_choice_list.h`); each list has its own opener handle (`nativeui::screenlist`, `kScreenOpener`). The division of an LFO in BPM mode has no list: the RATE dial sets it (`LfoUi::applyCompactNative`, Rate).

`PlayView::fieldListParam` opens lists only for active fields. `OscUi::compactFieldParam` requires power for Source (A–D), Route (A–D and Noise) and Noise sound. SYNC and KEY are switches (`playLfoSyncButtons`, see [lfo.md](lfo.md)), VOICES is a radio (`playRndVoicesButtons`); MODE is a dropdown, since six rows do not fit beside the dials. Style requires RND, Shape requires a standard LFO. `playoscui::Bank::listOnly` and `playenvlfo::listOnly` reject direct host writes. Selecting a leaf applies the choice and closes the list. Back restores the parent page. An outside tap, preset change, oscillator or LFO selection change, or tab change closes the list.

## Tab exit and page loading

Play uses a read-only suspension pattern on exit (`suspendNativePlayOsc`, `suspendNativePlayEnvLfo`), disarming input while keeping compact oscillator, envelope, and LFO parameter bindings valid for host paint. On startup and after every program or chunk restore, `preparePlayPresentation` (`synthyboy_mpc_native_report.inc`) pre-populates these read-only bindings before host exposure, eliminating cold-load widget arrival lag.

## Q groups

See [Play Q-Link assignments](../../usermanual/en/controls.md#play-q-link-assignments). `PlayView::publishQ` maps the three compact panels and `extraTargets` into four groups. With the oscillator off, the oscillator group keeps only Power and the selector group drops its second assignment.

## C++ owners

`shell-mpc/overlay/play_view.h`, `play_osc.h`, `play_env_lfo.h`, `osc_ui.h` / `env_ui.h` / `lfo_ui.h` (their compact views), `shell-mpc/play_params.h`, `shell-mpc/native_play_osc.h`, `native_play_env_lfo.h`, `native_choice_list.h` (the Play List codes 1..9, their titles, the fixed row names and the request port; `IInstanceView::takePlayListRequest`), `play_osc_native_contract.h`.
