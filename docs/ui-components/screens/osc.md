# Osc screen (`oscScreen`, `oscScreenTop`)

**Tabs:** Osc A (`osca`), Osc B (`oscb`), Osc C (`oscc`), Osc D (`oscd`), Noise (`oscnoise`). Osc A..D use `oscScreen` and `oscScreenTop`. Noise uses `oscNoiseScreen`. Tabs also have per-tab items: the marker squares (`Overlay Marker osca left/right` ...), the instance picture (`Overlay Instance osca`), `Native Osc Missing Page`, `Native Osc Message` and the background sentinel (1274 2). The marks stand after the screen layer in the clear strip over the header faces, at the places of every other page, where the frame of a Q-Link bank does not come: a mark under the frame hides the page from the plugin (`find_marker_frames` in `scripts/validate_synthyboy_skin.py`). **Pictures:** `../../screens/osc.jpg`, `noise.jpg`.

## What it shows

`oscScreen` (Osc A..D, below per-tab items) holds the modulation editor and targets title/keyline (`Native Targets Keyline`, `defs_osc.json`), `oscNativeSurface` (`0 0 1280 628`), the per-form settings (`oscNativeSettingsLayer`), the detail pages (`oscNativeDetail`: one layer for each page), and the shared TUNE fields with the TRACK switch (`oscNativeTune`). `oscNoiseScreen` holds Noise's own surface (`oscNoiseSurface`) without the Osc A..D tune and detail layers. `oscScreenTop` (Osc A..D, above per-tab items and above `Overlay Background Sentinel osc*`) holds `Native Osc Detail Title` (gated by `IndexedEnabling/1/2/` on `kTextGate + 1`, the gate of `nativetext::OscDetailTitle`, so it never steals header taps when empty).

`OscDisplay` draws below native controls. On multi-frame wavetables, `oscWaveViewButtons` presents two 79 × 32 segments for 2D and STACK. `oscWaveViewHit` covers the 56 px slot. See [wave view controls](../display.md#touch-and-knob-behaviour) for gating and [animation](../display.md#the-two-wave-views-and-the-switch-animation) for blending.

The root pages stand on the [page grid](../../../components/AGENTS.md): the wave window at the upper left, one cell per control, and groups that are a caption with a keyline (`oscBlock_*`). `shell-mpc/overlay/osc_model.h` (`abcpage`) holds every place for the touch areas, the display and the Q frames; `oscNativePanels` holds the windows and the captions. Layouts below use tab coordinates.

- **Header (`oscHeaderAbc`, `1280 x 56`)**: `OSC A..D` title, `POWER`, ONE dropdown for the type and the source (`131 8 892 40`: the source name in the middle, the type name as the caption at its left edge like the model of the Filter header, `Type name` Label bound by the alias `TypeName` = `HdrType`; the same `Source` cell opens the list for every oscillator type. Both states of its host toggle queue a fresh open through `SettingsBank::postSourceOpener` and wake the display thread, including after a tab or type change. The first level holds the six types Wavetable, Multisample, Sample, Granular, Spectral, Sub, level 2 the wavetable categories / the content roots and folders / for the type Sub the six built-in waveforms Sine, Rounded Rect, Triangle, Saw, Square, Pulse (stored as the unmodulated frame 0, 20 .. 100 %), level 3 the tables or files; the list opens on the parent of the current table or file; a type, category or folder row only navigates, a final row writes `oscN.type` first and then the source), ONE `SETUP` button (`1031 8 83 40`, active on all six types including Sub) and the Filter route cell (`150`). Focus rules: [../../dsp-knowledge/skin-host-behaviour.md](../../dsp-knowledge/skin-host-behaviour.md).
- **LEVEL and PAN**: the vertical cells `oscNativeOutputDial_level` (976 60) and `_pan` (1130 60), 142 × 168. Power off selects read-only twins.
- **TUNE** (caption 976 232): OCT and SEM at y 266, FIN and CRS at y 326, fields of 144 × 60. A tap opens the number menu.
- **Window** (`8 60 720 338`; Sub `8 60 956 552`): the host draws the frame picture, the plugin the wave 2 px inside it. `oscRootLoadAction` and the wave view buttons stand in the window.
- **Position column** (x 752): FRAME, SCAN, TIMBRE or POSITION (`oscRootDial_uni` / `_bi`, 787 60), and under it two rows of two buttons (96 × 56, y 268 and 328). First row: MAP (Wavetable), ENV and OVERRIDE (Multisample), REGION and SLICE (Sample), GRAIN and WINDOW (Granular), SPECTRAL (Spectral). Second row: TRACK, and LOOP on Granular. While the oscillator is off, `osc_off_veil.png` dims this column and the bottom row.
- **Bottom row** (captions y 416, dials 130 × 168 at y 451: 10 px under the window): UNISON with DETUNE, BLEND and the PHASE and RAND dials the type has; its VOICES field closes the caption row. Multisample adds VELOCITY with VEL TRACK. WARP 1 and WARP 2 are one list each (`oscWarpType`, 348 wide, the name inside the face) over AMOUNT and VAR; the two dials are read-only while the type is None. Granular has GRAIN (DENS, LENGTH, LEN RAND, OFFSET, VOICES), RANDOM (PITCH, DIR, PAN, LEVEL) and WARP with its list.

**Type Sub (the Sub is an oscillator TYPE, the last entry of `TYPE`, selectable on every oscillator A .. D; settings view `osc::SettingsSubType` = 8, `IndexedEnabling/8/9/` on `kOscSettingsView`).** The engine renders it on the cheap one-voice path (no unison, no warp, a static frame). Active: `POWER`, the type / source dropdown (the six Sub waveforms), `ROUTE`, `LEVEL`, `PAN`, `OCT`, `CRS` (side by side at y 442, the `tune_oct_sub` and `tune_crs_sub` twins of the `oscNativeTune` fields, gate `TuneSubGate`), `PHASE` (under `LEVEL`) and `MONO` (under `PAN`, the Active Text switch `oscActionMono_142x56`, handle `OscX18` = `kOscSettings + osc::kAbcExtraSlot[osc::ExtraMono]`, the oscillator's `lowest_only`, effective only for this type). The controls the engine ignores for this type are not on the page: no FRAME dial (the frame parameter selects the waveform and the source dropdown replaces it), no `MAP`, no `TRACK`, no `SEM` or `FIN` (only `OCT` and `CRS` tune it), no `RAND`, no `WARP 1` / `WARP 2`, no UNISON; the window takes the place of the bottom row. `SETUP` opens the Sub options.

A type list is a cell of its own beside the dials, never inside another focus stop ([why](../../dsp-knowledge/skin-host-behaviour.md)). `oscNativePanels` is the first entry of `oscNativeSurface`, so it lies under everything.

**Detail pages:** ten pages on the [page grid](../../../components/AGENTS.md), each with BACK and its title in the header, the window at the upper left, the choices in the two side columns and the dials in groups below. One table describes them all: `shell-mpc/ui/osc_detail_layout.h` holds the place, the parameter, the Q group and two conditions of every control. `show` says whether the control is on the page for this oscillator, `live` whether it works now; a control that does not work keeps its place, shows its value dimmed and takes no edit. `components/native/osc_detail/osc_detail.py` builds the native cells from the same table, and `shell-mpc/overlay/osc_detail_pages.h` holds the conditions and the windows.

| Page | Opened by | Window | Controls |
|---|---|---|---|
| SETUP: VOICE | SETUP | the key and velocity zones with four handles, and the notes that sound | ENVELOPE, PITCH, PHASE, FRAMES SMOOTH; KEYS LOW / HIGH with FEED WARP and FOLD, VELOCITY LOW / HIGH, NOTES with the FIXED pitch or BEND, RATIO TO |
| SETUP: UNISON (not Sub) | the tab | every voice at its detune and pan place | DETUNE law, REPEAT, STACK; RANGE, WIDTH, CURVE; VOICE SPREAD of the warps and FRAME, or of SPAN for a file |
| SETUP: SNAP (Wavetable) | the tab | the [piano](../note_mask.md) of the notes that stay | SCALE; PLAY THE SCALE from the hardware keys, SNAP PLAYED NOTES, ROOT |
| SAMPLE: REGION | REGION | the file with the region, the loop and its crossfade, four handles | LOOP mode, REVERSE, NORMALIZE; START, END, FADE, LOOP START / END / XFADE, EXIT ON RELEASE, ROOT |
| SAMPLE: SLICES | SLICE | the file with every cut and the key of each slice | SLICES, PLAY, SCAN RANGE; THRESHOLD, FIRST KEY, SLICE, TEMPO with FIT TO BPM and BEATS |
| GRAINS: CLOUD | GRAIN | the file with the grains of the set density and length | DENSITY, LENGTH, SPAWN; the density and the length in the unit of the mode, MAX, JUMP, PLAY HEAD MANUAL and KEY TRACK, loop XFADE; RATE with PER TIME (`gran.length`) while GRAINS and PERCENT are chosen together |
| GRAINS: WINDOW | WINDOW | the curve of one grain and its random limits | SHAPE; AMOUNT, SKEW and their random amounts |
| GRAINS: WARP | the tab | the file with the grains, wide | WARP 1 and WARP 2: the type list, AMOUNT, VAR and RANDOM; a dial the type does not read (`warpReads`) or whose modulator is silent (`signalrules::warpSilent`) is dimmed |
| FRAME MAP (Wavetable) | MAP | the frame, and the remap curve with the present position | CURVE, REMAP; FRAME GLIDE RISE / FALL, SPECTRAL MORPH with its list, AMOUNT and SPREAD |
| ENVELOPE (Multisample) | ENV | the graph of the Env page, wide, with its fit button | USE THIS ENVELOPE; DELAY, ATTACK, HOLD, DECAY, SUSTAIN, RELEASE |
| SPECTRAL | SPECTRAL | the spectrum with the band and the filter curve, two handles | MANUAL, KEY TRACK, PHASE LOCK, TRANSIENTS, FILTER TABLE with its switch and list; LOW, HIGH, SHIFT, SMOOTH, AFTER WARP, OFFSET, MIX, FRAME |

A tab in the header takes the place of its page, so BACK always leads to the oscillator. A page closes when the oscillator is switched off or its new type has no such page. The pages of the file types offer LOAD in the window while no file is there; no marker is drawn then. A list has no caption of its own: the title of its group names it. `scripts/check-osc-detail-text.py` measures that captions keep apart. The names of the groups and the texts of the choices are in the table and in `RADIO_TEXTS` of the builder.

**Control Modulations:** Holding an oscillator control opens the native modulation page. **ADD SOURCE** opens the grouped picker. The button occupies the first row on an empty page or the row after the last route. It is hidden when all modulation slots are in use. Holding the same control again shows its current modulation routes.

**Lists:** The dropdowns of the detail pages use the shared list opener on their own value handle. The source and WARP browsers add navigation levels. The active skin selects the host popup or the in-page list panel. The host popup keeps the selected row visible and closes on an outside tap.

## One component, two forms

Noise views 1 and 2 share the ENVELOPE group, KEY TRACK, SEM, FIN, BLEND and one off veil gated by the Noise power. While it is off, BLEND is a readout under the veil: the bank publishes its value without a target. Only the sound-specific controls and headers change. The A–D power veil belongs to the oscillator screen only.

Noise uses the same grid with a 956 px window. The ENVELOPE group (`oscNoiseEnvButtons`) selects OFF or ENV 1–4. `noise.env` controls amplitude on Effects and Direct Out. Through a filter, the filter's ENV 1 switch decides. KEY RANGE in the right column, on the line of the bottom captions, holds LOW and HIGH (`noise.map.key_low`, `key_high`; the TUNE number fields, note names); they have no Q-Link. Both kinds have the RANDOM switch (Active Text, 132 × 56); Sample mode adds START and the loop-mode radio (`oscNoiseLoopButtons`: ONE-SHOT, FORWARD, PING PONG). START is dimmed while RANDOM is on.

`kOscSettingsView` identifies the A–D layouts 3–8 (Sub = 8) and keeps its value on the Noise tab; `kOscNoiseView` identifies the Noise layouts 1–2 from `noise.type` alone. The view index is 1–5 for A–D and Noise, the layer source ID 0–4. `kOscPower` gates disabled variants.

Osc A..D share ONE `oscNativeAbcSettings` instance, ONE `oscHeaderAbc` instance, and ONE `oscNativeTune` hierarchy (retargeted via the aliases `OscAbc0..16` = the handles `kOscAbcSettings + N`, N the ordinal of `osc::AbcSetting`; the four after them are Tune SEM/FIN/CRS/TRACK, then the title `kOscAbcTitle`; the shared header uses `kOscPower + 1` and `kOscRoutingBySource + 1`, while Noise uses `noise.on` and `kOscRoutingBySource + 4`, MONO `kOscSettings + osc::kAbcExtraSlot[osc::ExtraMono]`; `SettingsBank::publish` bumps revisions on source switch so in-flight gestures from the previous oscillator are rejected). The skin number of a handle: `python3 scripts/host-param.py "<symbol expression>"`. OscUi id `115` is reserved (`shell-mpc/overlay/osc_ui.h`).

The Granular VOICES field uses the same integer list as Unison. In the Noise header the two 20 px radio rows and their 6 px gap occupy a 46 px container in both power states.

| Part | Osc A .. D | Noise |
|---|---|---|
| Header | `oscHeaderAbc` (`oscHeaderSource`, `oscHeaderSetup`, `filterSelectorRoute_150x40`) | `Noise Header` (`oscHeaderNoise`: `KIND` radio + `oscHeaderSound` in `HdrSound`) and `Noise Sample Header` (`oscHeaderNoiseSample`: `KIND` radio + `oscHeaderSample` in `HdrSource`, opening the shared content browser for `kNoiseSampleOsc` and showing the loaded sample name / `"NO SAMPLE"`) |
| Settings / groups | `oscNativeAbcSettings`: position, buttons, UNISON or GRAIN, WARP or RANDOM; views `3 .. 8` | `noise.*`: KIND (two radio buttons in both headers), SOUND (`noise.sample`, preserved across `KIND` switches), SEM, FIN, KEY TRACK, KEY RANGE (LOW, HIGH), ENVELOPE with BLEND and, for generated noise, TONE with COLOR (`noise.filter`), STEREO and RANDOM; for a sample PLAYBACK with COLOR (its playback rate), START, RANDOM and the LOOP radio (one-shot, forward, ping-pong) |
| Tune area | `oscNativeTune`: OCT, SEM, FIN, CRS and TRACK | SEM and FIN (`oscNativeTuneField_144`), KEY TRACK |
| Missing Page / Message bounds | 10 62 716 48 / 10 252 716 40 (inside the display) | 10 62 952 48 / 10 252 952 40 |
| BLEND | in UNISON (not on Sub and Granular) | `noise_blend` in ENVELOPE for both kinds |

The LEVEL and PAN output dials appear in that order on every tab. Routing uses `filterSelectorRoute_150x40` on A–D and `oscHeaderRoute` on Noise. It is a dropdown, since the seven outputs do not fit as a radio in the header row.

## Data

The position dial and its caption read the same `AbcPosition` slot. `kOscPositionPolarity` selects hidden (0), unipolar (1, Wavetable / Spectral / Granular) or bipolar (2, Sample / Multisample). The centered dial uses `AbcDensity` for PHASE on Sample and Spectral and RAND on Multisample. Wavetable retains two independent dials. A type, preset or power change that invalidates a held dial disarms its slot until release.

Handles by block (`shell-mpc/native_ui_params.h`): `kOscBase` (source, routing, visibility; `shell-mpc/native_osc_controls.h`), `kOscPower`, `kOscRoutingBySource`, `kOscSettingsView`, `kOscSettings`, `kOscAbcSettings`, `kOscWarp1Enabled` and `kOscWarp2Enabled`, `kOscDetail` (`native_osc_detail.h`), `kOscRootLoad` (one control follows the selected oscillator), `kModTargets` (the targets pages), `kNoteMask`, and the text lines `kNativeText` / `kDrawText` / `kTextGate` (titles, missing-page and message labels). The engine parameters of the oscillators (`osc1.*` .. `osc4.*`, `noise.*`) are bound directly by the cells.

## Q groups

One bank per visible group, at most four, built by `buildFullGroups` in `shell-mpc/overlay/osc_ui.h`. A hidden control is no member. The header controls of a bank stand outside its frame.

- **Osc A..D:** `Main` [LEVEL, PAN, OCT, SEM], `Tune` [position, FIN, CRS, ROUTE], `Unison` [DETUNE, BLEND, PHASE, RAND], `Warp` [WARP 1 AMOUNT, VAR, WARP 2 AMOUNT, VAR]. Multisample has RAND and VEL TRACK as the last two of `Unison`; a type with one phase knob takes VOICES into the free place. A warp whose type is None leaves its two knobs empty.
- **Granular:** `Main`, `Tune`, `Grain` [DENS, LENGTH, LEN RAND, OFFSET], `Random` [PITCH, DIR, PAN, LEVEL].
- **Type Sub:** `Main` [LEVEL, PAN, OCT, CRS], `Voice` [PHASE, MONO, ROUTE].
- **Noise:** `Output` [LEVEL, PAN], `Tune` [SEM, FIN, KEY TRACK], `Envelope` [choice, BLEND], then `Tone` [COLOR, STEREO, RANDOM], or for a sample `Playback` [COLOR, START, RANDOM, LOOP].
- **By touch only:** TRACK, VEL OVR, the granular LOOP and the WARP types.
- **Frames:** the host draws the frame of the active bank on its area of the tab (`page.q_zones` in `components/sizes.json`). A detail page draws its own (`groupFrames`): one per block, never around a control of another bank.
- **Free knobs:** a knob without a member has an empty name, so its display stays blank.
- **Knobs (`QSlots::publish`):** bank n is always on Q 4n-3..4n on both devices; a touch of a control or the Q-Link button selects the bank on the four-knob device. On a detail page the four knobs hold the touched group (`publishTouched`).
- **Detail pages:** the `q` column of the table: at most four groups in reading order. A dimmed member keeps its knob empty, a group with no working member is left out.

## C++ owners

`shell-mpc/overlay/osc_ui.h` (rows, Q tables, native bridge, `prepareStandaloneRoot`), `osc_model.h` (cells and rectangles), `osc_page.h` (page of the tab), `osc_detail_pages.h` (conditions and windows of the detail pages), `osc_marks.h`, `osc_display.h`, `osc_presets.h`, `wavetable_browser.h`, `play_osc.h` (source numbering); `shell-mpc/native_osc_controls.h` (`osc::Bank`, `osc::SettingsBank`), `native_osc_detail.h` (`oscdetail::Bank`).

## Leave / enter and cold pre-population (AGENTS.md page-loading rules 6, 7, 9)

- **Cold pre-population (rule 7):** `PluginInstance::preparePlayPresentation()` (startup, `effSetProgram`, `effSetChunk`) seeds the Osc A root presentation (`nativeOsc`, `nativeOscSettings`, `nativeOscWarpMask`/`nativeOscSourceLabel`, `nativeOscDetail`) suspended (`interactive = false`) without claiming gestures or Q groups, and signals `preparedOscTabDue`/`preparedOscSettingsDue`/`preparedOscDetailDue` so the display pollers publish the initial read-only values once.
- **Leave (`OscPageUi::leftTab`, rule 6):** Closes popups/modulations/note-mask (`setNativeActionPopup(-1)`, `hideNativeModulations`, `hideNativeNoteMask`, `dropGesture`) and suspends input via `suspendNativeOsc()` (or `suspendNativeOscRoot()` if leaving from a detail subpage or switched source), disarming `post`/`take` and renewing input revisions while keeping the last published root handles readable by host `getParameter`/`effGetParamDisplay`. While suspended, `nativeOscPoll`, `nativeOscSettingsPoll`, and `nativeOscDetailPoll` return without emitting zero bursts.
- **Enter (`OscPageUi::update`, rule 9):** Re-arms all three banks (`interactive = true`) and publishes fresh values. `nativeOscSettingsPoll`/`nativeOscDetailPoll` request metadata refreshes via `requestNativeControlNames()` on `kOscBase + kVisibility`, `kOscBase + kSource`, and `kOscSettingsView` changes (`0 -> visible` and `visible -> visible`); the name refresh follows in the next display tick.
