# Implementation Plan: Osc D Replaces the Sub

Status: Implementation plan (owner decision 2026-11-28: plan it).
Base branch: `agy/osc4-plan` (merged `origin/develop` onto `agy/osc4-proto`, prototype commits `3ba55e16..debec071`).
Measured baseline (`docs/dsp-knowledge/measurement.md:88-99`, Key 61, 2026-11-28, core 3, tier low, 5 interleaved runs):
- Plain oscillator in sub role vs Sub at 8 voices: `+0.012 ms` per block (`0.095 ms` vs `0.083 ms`, `0.4 %` of the `2.902 ms` budget, spread `0.002..0.005 ms`).
- Heavy patch at 8 voices: Osc 4 as sub matches Sub (`2.942 ms` vs `2.946 ms`, ranges overlap); Osc 4 as a 4th heavy oscillator adds `+0.078 ms` (`+2.6 %`, `3.024 ms`, p99 `+0.18 ms`; at 4 voices `+2.5 %`, `2.014` vs `1.964 ms`). The heavy patch exceeds the `2.902 ms` budget at 8 voices even without Osc 4 (mean `2.95 ms`, p99 `3.3 ms`).
- Gain parity (`core/tests/test_own_sub_table.cpp:54-125`): at default `osc4.unison.spread = 100 %`, Osc 4 plays the `"Sub"` table `-3.0103 dB` quieter than Sub; at `osc4.unison.spread = 0 %`, all six frames match Sub within `0.0000 dB`.

---

## 0. Owner decision after this plan was written: the Sub is an oscillator TYPE (2026-11-28)

The plan below models the Sub as "an oscillator that plays the built-in Sub table". The owner decided the following on top of it; where the two differ, this section wins and the affected sections (1, 2.2, 3.1, 4, 6, decision 1) are adjusted before their packages start.

- "Sub" is an entry of the oscillator TYPE list, selectable on every oscillator (Osc A .. D).
- With the type Sub the screen offers: the six waveforms (in the SOURCE place), PHASE, OCT, CRS, the route (filter routing); LEVEL and PAN stay at the bottom as on every oscillator.
- Every other control of the oscillator screen (BROWSE, FRAME, RAND, MAP, SEM, FIN, VOICES / DETUNE, WARP 1 / 2, the MORE / DETAIL entries that do not apply) shows its disabled, read-only presentation.
- With the type Sub the engine renders on the cheap path (one voice, no warp, a static frame); this is where the simple-state fast path of section 3.1 is guaranteed to apply.
- Consequence for decision 1 (level parity): the type Sub renders at the Sub's level by definition (one voice, no unison spread), so a migrated or imported sub keeps `level` unchanged.
- The built-in "Sub" wavetable stays loadable on a Wavetable-type oscillator (the six shapes with unison and warp).

## 1. Target State

1. **Parameters:** The engine exposes four identical full oscillators `osc1.*` .. `osc4.*` (`core/src/param_table.cpp:1017-1032`, 143 keys for `osc4.*` at positions `2637..2779`, 58 modulatable destinations at `1262..1319`). Legacy `sub.*` positions (`1558..1568`, `1596`, `2051..2052`) remain inert placeholders so host indices and older table positions never shift.
2. **State & Compatibility:** `kStateVersion` increments from `6` to `7` (`core/include/synthyboy/state.h:17`). Loading any v1..v6 state, `.sbpreset`, `.xpl`, or MPC project migrates `sub.*`, `sub` modulation routes/sources, and `content.samples[]` noise indexing (`4 -> 5`) onto `osc4.*` without losing sound or breaking saved Q-Link snapshots (`2703..2718`).
3. **Engine:** `OwnEngine` and `Voice` run four identical `WtOsc` + `LibOsc` slots with full content parity (`ContentSet`, `LiveValues`, `OscCycle`, `VoiceControl`, Mixer meters/solo/mute, 3-of-3 oscillator warp cross-modulation) and retire the separate `Voice::sub` renderer after audio-parity sign-off.
4. **Simple-State Fast Path:** `WtOsc` executes single-voice, unwarped, unmorphed, static-frame oscillators on a dedicated zero-overhead path (avoiding zero-fill + read-modify-write and per-chunk frame-blend branches), proven against the scalar reference under ARMv7 and AArch64.
5. **Tables:** The built-in 6-frame `"Sub"` wavetable (`kWavetableSub = 15`, `Sine / Rounded Rect / Triangle / Saw / Square / Pulse`, `core/engine-own/osc/wavetable_bank.cpp:152-156`) is exposed in `WavetableCatalogue` so any oscillator can act as a Sub when tuned down.
6. **Screens & Skin:** The `"Sub"` tab (`fnKeyIndex 1, fnKeySubIndex 3`, `skin/TUI.json:9745`) becomes `"Osc D"`, a fourth instance of `oscScreen`; tab count stays at `37`. All Sub-only skin definitions, `oscHeaderSub`, and `PanelSlot::Sub*` are deleted.
7. **Play, Mixer, Mod, Voice:** Play Osc selector, Mixer strips, Voice Control target toggles, and Mod Matrix source/destination lists present `Osc A / B / C / D / Noise` uniformly, using the existing append-only `nativeui` handle blocks and a host-index tail for `osc4.*`.
8. **Q-Links:** `skin/Q-Links.json` stays on `2703..2718` (`QRouter::kCount = 16`); `Osc D`, Play, Mixer, and Voice route Q-Link writes to `osc4.*`.
9. **Presets & Content:** All 14 factory `.sbpreset` files with `sub.on = 1` (and their 14 `sub.level` modulation routes) plus `content/mpc-presets/*.xpl` migrate to `osc4.*` (`"Sub"` table, `unison.spread = 0 %`) and pass before/after audio render verification.
10. **Import & Docs:** `core/serum-import/` maps Serum `SubOsc` (`Oscillator4`/`SubOsc4`) directly to `osc4.*`; `docs/params.json`, `docs/PARAMETERS.md`, and the EN/HU user guides document Osc A..D and the `"Sub"` wavetable.

---

## 2. Compatibility Design

> superseded by 7a

### 2.1 Fate of `sub.*` Parameters and Frozen-Position Rules

The parameter table enforces append-only stability across three layers:
- **Table contract (`core/include/synthyboy/params.h:59-60`):** `ParamInfo::id` (`hashKey(key)`) is "stable, never reused or reordered, new ids only appended"; `ParamInfo::key` is "used in state files, never renamed".
- **Golden v2 fingerprint (`core/tests/golden_v2.h:5-9,95-129`, `core/tests/test_new_keys.cpp:180-190`):** hashes positions `0..879` (`kNumKeysV2 = 880`, expected `0xd68cb2e0e67b6fdcull`). `sub.*` sits after `879` (`1558..1568`, `1596`, `2051..2052`), so v2 is unaffected, but every later block is pinned in `append_positions_golden` (`core/tests/test_new_keys.cpp:108-178`).
- **Destination stability (`core/src/modulation.cpp:90-118`, `core/tests/test_new_keys.cpp:303-357`, `core/tests/test_params.cpp:215-228`):** modulation destination choices are stored as integers in `.sbpreset` and host chunks; `sub.octave..sub.bus2_send` occupy choices `432..438` and `sub.phase` occupies choice `904` (`docs/params.json`). Deleting any `sub.*` key shifts every subsequent table index (`1569..2636`), every subsequent host parameter index (`1569..4069`), and every subsequent modulation destination choice (`439..1319`).

**Design rule:** Keep all 14 `sub.*` keys in `core/src/param_table.cpp:901-910,946,959-960` at their exact positions (`1558..1568`, `1596`, `2051..2052`) as **inert legacy placeholders** (same pattern as the 32 retired `Spectrum n` parameters kept in `shell-mpc/spectrum_bands.h` so host indices never move, `TODO.md:5`).
- Keep `kParamModulatable` on the 8 previously modulatable `sub.*` keys (`432..438`, `904`) so `modDestinationChoiceOf` (`core/src/modulation.cpp:138-141`) never shifts `439..1319`. Hide legacy `sub.*` entries from UI destination pickers (`shell-mpc/overlay/ui_bind.h:488-521` `DestIndex::build`, `shell-mpc/overlay/mod_ui.h:397-414`) so users cannot create new routes to dead parameters.
- `core/engine-own/own_support.cpp:60-61` stops reporting `sub.*` as implemented once the `Voice::sub` renderer is removed (after audio-parity sign-off); `Voice` ignores writes to `sub.*` directly because v7 state migration moves them into `osc4.*` at load time.
- **`voicectl.osc.sub` (position `2124`, `core/src/param_table.cpp:990`):** keep key `"voicectl.osc.sub"` at position `2124` (see Open Decision 3: either reuse position `2124` for Osc D with display name `"Voice Control Applies to Osc D"`, or append `"voicectl.osc.d"` at `2780` and migrate `voicectl.osc.sub -> voicectl.osc.d`).

### 2.2 State Version Bump (`6 -> 7`) and Value-by-Value Migration (`sub.* -> osc4.*`)

Bump `kStateVersion` from `6` to `7` (`core/include/synthyboy/state.h:17`) and append `{ 6, migrateV6ToV7 }` to `kMigrations` (`core/src/state.cpp:124-132`). `migrate()` runs sequentially for any document with `version < 7` (all existing v1..v6 states, `.sbpreset`, `.xpl`, and MPC chunks).

**Guard rule:** Migrate `sub.*` into `osc4.*` only when the document does NOT already carry explicit `osc4.*` keys (specifically `!p.has[osc4OnIdx]`), and run the full parameter copy whenever `sub.on >= 0.5` (or any non-default `sub.*` key is present; when `sub.on < 0.5` and no mod slot targets `sub.*`, leave `osc4.on = 0` at defaults). Every migrated `osc4.*` key is marked `p.derived[i] = true` (`core/src/state.cpp:34`) so `LoadResult::applied` counts only keys from the document. After copying, reset legacy `sub.on = 0` in `Parsed` (`derived = true`) so saving writes a clean v7 state with `sub.on = 0`.

| Legacy key (pos, range, default) | Target `osc4.*` key (pos, range, default) | Exact conversion rule & evidence |
|---|---|---|
| `sub.on` (`1558`, 0/1, `0`) | `osc4.on` (`2637`, 0/1, `0`) | Copy `0` / `1` directly. |
| `sub.waveform` (`1559`, 0..5, `0`) | `osc4.wavetable` (`2642`) + `osc4.frame` (`2643`, 0..100%) + `osc4.smooth_interp` (`2719`) | Set `osc4.wavetable = 15` (`kWavetableSub`, `core/include/synthyboy/params.h:107`), `osc4.frame = clamp(round(sub.waveform), 0, 5) * 20.0`, `osc4.smooth_interp = 0`. In `WtOsc::render` (`core/engine-own/osc/wt_osc.h:895-897`), `fpos = (frame/100) * 5 = wf`, selecting exact frame `0..5` in `kSubWaveforms` order (`Sine, Rounded Rect, Triangle, Saw, Square, Pulse`; `core/engine-own/osc/wavetable_bank.cpp:152-156`). |
| `sub.octave` (`1560`, whole `-4..4`, `-1`) + `sub.tune` (`1561`, cont `-48..48 st`, `0`) | `osc4.transpose` (`2640`, whole `-48..48 st`, `0`) + `osc4.pitch_coarse` (`2706`, cont `-48..48 st`, `0`) + `osc4.tune` (`2641`, cont `-100..100 ct`, `0`) | `Voice::tick` computes `round(sub.octave) * 12 + sub.tune` (`core/engine-own/voice/voice.cpp:1521-1522,1536`), spanning `[-96, +96]` semitones with fractional cents. Split `total = round(sub.octave) * 12.0 + sub.tune`: set `wholeSt = clamp(round(total), -48, 48)` -> `osc4.transpose`; set `rem = total - wholeSt`: if `|rem| <= 1.0`, set `osc4.tune = rem * 100.0` and `osc4.pitch_coarse = 0`; else set `osc4.pitch_coarse = clamp(rem, -48, 48)` and `osc4.tune = 0`. Note: when `sub.octave` is omitted from a partial v3..v6 document with `sub.on = 1`, its default `-1` applies (`osc4.transpose = -12`). |
| `sub.level` (`1562`, `0..100 %`, `50`) | `osc4.level` (`2638`, `0..100 %`, `50`) + `osc4.unison.voices` (`2648`, `1`) + `osc4.unison.spread` (`2651`, `0`) + `osc4.unison.law` (`2779`, `0`) | Copy `osc4.level = sub.level` unchanged and set `osc4.unison.voices = 1`, `osc4.unison.spread = 0`, `osc4.unison.law = 0` (Vital). **Why spread 0 % instead of scaling level by `sqrt(2)`:** `Voice::tick` hardcodes `subTick.spread = 0.0f` (`core/engine-own/voice/voice.cpp:1545`), giving Vital single-voice gain `sa + sb = sqrt(2)` (`core/engine-own/osc/wt_osc.h:305-306,437`). At `spread = 0 %`, `osc4` matches Sub within `0.0000 dB` across the entire `0..100 %` range (`core/tests/test_own_sub_table.cpp:60-109`) AND keeps all 14 factory `sub.level` modulation routes exact without clipping `subterranean_duo.sbpreset` (`70 % + 30 % = 100 %`, where `sqrt(2)` scaling would clip at `100 %`). See Open Decision 1. |
| `sub.pan` (`1563`, `-100..100 %`, `0`) | `osc4.pan` (`2639`, `-100..100 %`, `0`) | Copy unchanged; identical constant-power pan law (`wt_osc.h:360-361`). |
| `sub.destination` (`1564`, `kOscDestinations`, **`3` Effects**) | `osc4.destination` (`2647`, `kOscDestinations`, **`0` Filter 1**) | Copy value (`0..6`). **Critical:** when `sub.destination` is absent from a partial doc with `sub.on = 1`, write `3` (Sub's default), NOT `0` (Osc default). |
| `sub.env1` (`1596`, 0/1, `1`) | `osc4.env1` (`2717`, 0/1, `1`) | Copy unchanged (`voice.cpp:1353,1518`). |
| `sub.phase` (`2051`, **`0..100 %`**, `0`) | `osc4.phase` (`2645`, **`0..360 deg`**, `0`) + `osc4.random_phase` (`2646`, `0`) | Multiply by `3.6`: `osc4.phase = clamp(sub.phase * 3.6, 0.0, 360.0)`, `osc4.random_phase = 0` (`voice.cpp:1253` divides by `360.0f`; `voice.cpp:1256` multiplies by `0.01f`). |
| `sub.phase_contiguous` (`2052`, 0/1, `0`) | `osc4.phase_memory` (`2716`, `0..2`, `0`) | Map `sub.phase_contiguous >= 0.5 ? 1.0 : 0.0` (`1 = "Contiguous"`, `core/src/param_table.cpp:135`; identical phase handoff in `core/engine-own/own_engine.cpp:1118-1119` vs `1145-1146`). |
| `sub.filter_blend` (`1566`, `0..100 %`, `0`) | `osc4.filter_blend` (`2698`, `0..100 %`, `0`) | Copy unchanged. |
| `sub.bus1_send` (`1567`, `0..100 %`, `0`) | `osc4.bus1_send` (`2699`, `0..100 %`, `0`) | Copy unchanged. |
| `sub.bus2_send` (`1568`, `0..100 %`, `0`) | `osc4.bus2_send` (`2700`, `0..100 %`, `0`) | Copy unchanged. |
| `sub.mono` (`1565`, 0/1, `0`) | **NO EQUIVALENT on `osc1..4` today** | `sub.mono` silences the Sub on every sounding voice above `globals.lowestNote + 0.5` semitones (`core/engine-own/voice/voice.cpp:1537-1540`, `core/engine-own/own_engine.h:177`, tested in `core/tests/test_own_engine_fixes.cpp:130`). `osc1..4` have no lowest-note gate. Zero factory presets and zero Serum import rules set `sub.mono = 1`. **Open Decision 2:** either (A) append `osc1.lowest_only .. osc4.lowest_only` (4 keys, non-modulatable On/Off, default Off) and migrate `sub.mono -> osc4.lowest_only`, or (B) retire `sub.mono` (ignore on v6->v7 migration). |
| `content.samples[].osc == 4` | `content.samples[].osc == 5` (`kNoiseSampleOsc`) | **Content slot collision (`core/include/synthyboy/content_state.h:19,61`):** in v3..v6, `osc = 1..3` are Osc A..C and `osc = 4` (`kNoiseSampleOsc`) is the Noise sample. Adding full sample/granular/spectral/multisample support to Osc D claims `osc = 4` for Osc D and moves `kNoiseSampleOsc` to `5` (`kMaxContentSamples = 5`, `kMaxContentWavetables = 4`, `kMaxContentRemaps = 16`, `kMaxContentSpectralFilters = 4`, `kMaxContentInstruments = 4`). `migrateV6ToV7` rewrites any `content.samples[]` entry with `osc == 4` to `osc = 5` before `validateContent()` (`core/src/content_state.cpp:171-275`). (0 of 184 factory presets currently carry `content.samples[].osc == 4`, but user/imported presets do.) |

### 2.3 Saved Host Projects (MPC `.xpj`: Parameter Indices and Q-Link Snapshots)

An MPC project (`.xpj`) stores three plugin items per track:
1. **VST2 opaque chunk (`effGetChunk` / `effSetChunk`, `shell-mpc/synthyboy_mpc.cpp:5289-5375`):** JSON state keyed by parameter name (`"sub.on":1,...`) plus `"mpcPlayOsc5"`, `"mpcProgram"`, `"mpcProgramName"`.
2. **Saved parameter array by 0-based VST2 host index:** on project load the host calls `effSetChunk` and then replays stored normalized values through `pluginSetParameter(e, index, value)` (`shell-mpc/synthyboy_mpc.cpp:6256-6719`).
3. **Track Q-Link map snapshot (`scripts/mpc-project-qlinks.py:5-10`):** copied from `skin/Q-Links.json` when the track was created (`"Q-Link 1": 2703 .. "Q-Link 16": 2718`, `skin/Q-Links.json:15-30`, and Program Mode Q-Links `0..15`, `skin/Q-Links.json:863-880`). The snapshot **overrides** the installed `Q-Links.json` on reload.

**What breaks if `osc4.*` is exposed inline at VST2 host indices `2637..2779`:**
`shell-mpc/synthyboy_mpc.cpp:1632-1635,3308-3322,7545-7556` currently places every shell/Play/Q/nativeui parameter immediately after `synthyboy::paramCount()`. Raising `paramCount()` from `2637` to `2780` (+143) would shift:
- `overlayParamIndex()` (`2675 -> 2818`),
- `playBase()` (`2676..2702 -> 2819..2845`),
- `qBase()` (`2703..2718 -> 2846..2861`) — **breaking every saved `.xpj` Q-Link snapshot**, which would turn knobs into `osc4.sample.*` writes instead of `QRouter`!
- `nativeUiBase()` (`2719..4069 -> 2862..4212`) — breaking all `static_assert`s in `shell-mpc/native_ui_params.h:168,174,175,210`, all `kSlotHandles` in `shell-mpc/native_choice_list.h:26-47`, and every `Parameter N` binding in `skin/*.json`.

**How to keep every saved project and skin handle working (zero index shift):**
Decouple VST2 host parameter indices from `synthyboy::paramTable()` indices in `shell-mpc/synthyboy_mpc.cpp` with two tiny inline translation helpers (`hostToEngineIndex(VstInt32 hostIdx)` and `engineToHostIndex(int engineIdx)`):
- `host 0..2636` `<->` `engine 0..2636` (`kLegacyEngineHostCount = 2637`, unchanged).
- `host 2637..2640`: 4 LFO cursors (`kLfoLiveCount`, unchanged).
- `host 2641..2672`: 32 Spectrum placeholders (`kSpectrumCount`, unchanged).
- `host 2673..2674`: Pad Pressure (`kPadPressureParams`, unchanged).
- `host 2675`: Overlay Instance (`overlayParamIndex()`, unchanged).
- `host 2676..2702`: 27 Play params (`playBase()`, unchanged).
- `host 2703..2718`: 16 Q-Link proxies (`qBase()`, unchanged — **all saved `.xpj` Q-Link snapshots stay 100 % valid!**).
- `host 2719..4069`: existing `nativeui` block (`nativeUiBase()`, unchanged — **zero skin renumbering!**).
- `host 4070..4212` (`kAppendedEngineHostBase = 4070`, or `4070..4216` if 4 `lowest_only` keys are added): `engine 2637..paramCount()-1` (`osc4.*` and any appended keys). Any future `nativeui` handles append after a fixed reservation or use a second tail block (same pattern as `kChoiceListTail` at `4027`, `shell-mpc/native_ui_params.h:208-210`).
- **What still happens during `.xpj` replay:**
  - `effSetChunk` runs `loadStateWithContent()` -> `migrateV6ToV7()` -> populates `osc4.*` and zeros `sub.on` -> calls `inst->restoreOpen()` (`synthyboy_mpc.cpp:5338`).
  - When the host replays stored v6 parameter values at `host 1558..1568, 1596, 2051..2052` (`sub.*`), those writes are **ignored by the engine** (dead placeholders) AND must **NOT** close the restore window (`synthyboy_mpc.cpp:6685-6696`): treat inert `sub.*` indices as no-op echoes in `pluginSetParameter` so a host replaying old `sub.on = 1` does not disarm the restore window prematurely.
  - **What DOES break in saved `.xpj` projects (cannot be avoided, must be documented):** any host DAW **automation lane** recorded directly against VST2 parameter index `1558..1568 / 1596 / 2051..2052` (`sub.*`) plays into an inert placeholder unless forwarded (or intentionally left inert; see Open Decision 4). Q-Link automation recorded against `2703..2718` works because it goes through `QRouter`.
  - **Play Osc chunk compatibility (`shell-mpc/play_params.h:236`):** `"mpcPlayOsc5"` stored `1 = Sub, 2 = A, 3 = B, 4 = C, 5 = Noise`. On load of a chunk whose state version `< 7` (or under new key `"mpcPlayOscD"`), map old `1 -> 4` (Osc D), `2 -> 1` (A), `3 -> 2` (B), `4 -> 3` (C), `5 -> 5` (Noise) if Play Osc reorders to `A, B, C, D, Noise`.

### 2.4 Modulation Matrix, Modulation Sources, Ratio SRC, and Warp Cross-Modulation

1. **Modulation destinations targeting `sub.*` (8 modulatable keys):**
   In `migrateV6ToV7`, iterate all 64 slots `mod01.destination .. mod64.destination` (`core/include/synthyboy/modulation.h:17,58-64`) and rewrite legacy `sub.*` destination choice integers (`docs/params.json`) to their exact `osc4.*` choice integers (`core/src/modulation.cpp:115-117`, `core/src/param_table.cpp:1018-1031`):

   | Legacy choice | Legacy key | Migrated choice | Target `osc4.*` key | Scale / amount note |
   |---:|---|---:|---|---|
   | `432` | `sub.octave` (`-4..4` oct = 96 st, rounded) | `1264` | `osc4.transpose` (`-48..48` st = 96 st) | Identical full span (96 st); note `osc4.transpose` steps in semitones rather than octaves (exact for integer-octave amounts; document fractional-octave difference). |
   | `433` | `sub.tune` (`-48..48` st) | `1289` | `osc4.pitch_coarse` (`-48..48` st) | Identical range (`-48..48` st) and continuous resolution; `modNN.amount` unchanged. |
   | `434` | `sub.level` (`0..100 %`) | `1262` | `osc4.level` (`0..100 %`) | Exact match at `osc4.unison.spread = 0 %`; covers all 14 factory preset mod slots. |
   | `435` | `sub.pan` (`-100..100 %`) | `1263` | `osc4.pan` (`-100..100 %`) | Exact match; `modNN.amount` unchanged. |
   | `436` | `sub.filter_blend` (`0..100 %`) | `1286` | `osc4.filter_blend` (`0..100 %`) | Exact match; `modNN.amount` unchanged. |
   | `437` | `sub.bus1_send` (`0..100 %`) | `1287` | `osc4.bus1_send` (`0..100 %`) | Exact match; `modNN.amount` unchanged. |
   | `438` | `sub.bus2_send` (`0..100 %`) | `1288` | `osc4.bus2_send` (`0..100 %`) | Exact match; `modNN.amount` unchanged. |
   | `904` | `sub.phase` (`0..100 %` cycle) | `1268` | `osc4.phase` (`0..360 deg` = 1 cycle) | Exact normalized span (1.0 cycle); `modNN.amount` unchanged. |

2. **Modulation source `sub` (choice `47`, `core/src/modulation.cpp:38`):**
   `kSources[46]` is `{ "sub", "Sub", true }` (choice value `47`, right after `43: osc_a`, `44: osc_b`, `45: osc_c`, `46: noise`).
   - Rename display name to `"Oscillator D"` (keep key `"osc_d"` or keep key `"sub"` with display name `"Oscillator D"` — check `core/src/state.cpp` `ContentModRef::source` which stores source **key strings** for custom LFO point modulation, `core/include/synthyboy/content_state.h:80`, and `core/engine-own/voice/own_content.h:132-134`!).
   - **Rule:** If `kSources[46]` changes key from `"sub"` to `"osc_d"`, `migrateV6ToV7` (and `own_content.h::resolve`) must also alias `"sub" -> "osc_d"` in `content.lfo_shapes[].points[].modX/modY/modCurve.source`. Choice integer `47` stays at index `46` (`kNumModSources` stays `57`), so every `modNN.source == 47` and `modNN.aux_source == 47` automatically reads `Voice::srcLevel[4]` = `oscMono[3]` (Osc D) with zero slot rewriting!

3. **Oscillator `ratio_src` (`kRatioSources`, `core/src/param_table.cpp:152`):**
   Currently `{ "Base note", "Osc 1", "Osc 2", "Osc 3", "Sub" }` (`0..4`). Rename index `4` from `"Sub"` to `"Osc 4"` (stored integer `4` stays identical; `Voice::tick` `core/engine-own/voice/voice.cpp:1370-1394` reads `pitchTap[3]` = Osc 4 directly, removing the `tapIdx = o == 3 ? 4 : o` workaround).

4. **Warp cross-modulation sources ("from Sub", indices `53, 57, 61, 65, 69, 73`):**
   In `SB_WARP_APPENDED(X, Y)` (`core/src/param_table.cpp:52-56`), the six `"from Sub"` warp choices sit at exact indices:
   - `53`: `"FM Thru-Zero from Sub"`
   - `57`: `"FM Exp from Sub"`
   - `61`: `"FM Linear from Sub"`
   - `65`: `"PD from Sub"`
   - `69`: `"AM from Sub"`
   - `73`: `"RM from Sub"`
   In `core/engine-own/osc/warp.h:29-52`, `warpFamily(type)` maps `52..75` to `{FmTz, FmExp, FmLin, Pd, Am, Rm}`, and `warpCrossSource(type)` returns `2 + (type - 52) % 4`: `2 = Noise`, **`3 = Sub`**, `4 = Filter 1`, `5 = Filter 2`.

   **Clean 4-oscillator mapping (zero index shift, `kNumWarpTypes = 99` unchanged):**
   Parameterize `SB_WARP_APPENDED(X, Y, Z)` with a third oscillator name `Z` replacing `"Sub"` at indices `53, 57, 61, 65, 69, 73`:
   - `kWarpTypes1` (Osc 1): `X = "Osc 2"`, `Y = "Osc 3"`, `Z = "Osc 4"`
   - `kWarpTypes2` (Osc 2): `X = "Osc 1"`, `Y = "Osc 3"`, `Z = "Osc 4"`
   - `kWarpTypes3` (Osc 3): `X = "Osc 1"`, `Y = "Osc 2"`, `Z = "Osc 4"`
   - `kWarpTypes4` (Osc 4): `X = "Osc 1"`, `Y = "Osc 2"`, `Z = "Osc 3"`
   Consequences:
   - Legacy v2 entries `0..10` never change, so `sbgolden::fingerprint(kNumKeysV2)` stays `0xd68cb2e0e67b6fdcull` (`core/tests/golden_v2.h:74-75`).
   - Every existing preset or state with `"from Sub"` (`53, 57, 61, 65, 69, 73`) on Osc 1..3 automatically modulates from **Osc 4** (where the migrated Sub lives) with **zero parameter value rewriting**.
   - In `Voice::render` (`core/engine-own/voice/voice.cpp:1890-1896`), `cross[3]` points to `oscMono[z] + t0` (`z = 3` for `o = 0..2`, `z = 2` for `o = 3`). For `o = 0..2`, `oscMono[3]` holds the previous 32-sample chunk — identical timing to `extMono[1]` (Sub) before.
   - `shell-mpc/warp_choice_groups.h:27-38` keeps its exact `kNumWarpTypes = 99` partition (`static_assert (isValidGroupTable())` stays green); displayed names come dynamically from `paramTable()[paramIndex].choices[idx]` (`shell-mpc/synthyboy_mpc.cpp:6748`).
   - Known asymmetry: legacy Vital `FM/RM from X/Y` (`7..10`) and spectral `Mask/Vocode from X/Y` (`93, 94, 96, 97`) have only two oscillator slots (`X, Y`); `FM Thru-Zero/Exp/Linear`, `PD`, `AM`, and `RM` cover all three other oscillators (`X, Y, Z`). Appending `Mask/Vocode from Z` at `99..100` is deferred unless requested (Open Decision 5).

### 2.5 Serum and Vital Importers

- **Serum import (`core/serum-import/`):**
  - `core/serum-import/serum_map.cpp:208-218` (`kSub[]`): retarget every `Sub` / `SubOsc` rule from `sub.*` to `osc4.*`:
    - `kParamEnable` -> `osc4.on`
    - `kParamPan` -> `osc4.pan`
    - `kParamVolume` -> `osc4.level` with `100 * kSubTrim` (`kSubTrim = 0.6570`, `serum_map.cpp:30`), pairing with `osc4.unison.spread = 0` so gain staging against Serum 2.1.5 stays exact (`-0.67 - 2.98 dB` trim matches Sub's `sqrt(2)` gain).
    - `kParamShape` (`kSubShapeEnum`, `serum_map.cpp:75`) -> `osc4.frame` (`shape * 20.0`, plus `osc4.wavetable = kWavetableSub` and `osc4.smooth_interp = 0` set in `Importer::subOsc()`).
    - `kParamInitialPhase` (`0..360 deg`) -> `osc4.phase` (`Conv::lin, 1, 0` — direct degrees, replacing the `100.0 / 360.0` conversion in `serum_map.cpp:216`).
    - `kParamContiguousPhase` -> `osc4.phase_memory` (`Conv::boolean, 1, 0` -> `0` All Voices / `1` Contiguous).
    - `kParamOctave` + `kParamPitch` + `kParamFine` (`serum_voice.cpp:683-694`): combine into `osc4.transpose` (`octave * 12 + pitch`, clamped to `-48..48`, overflow to `osc4.pitch_coarse`) and `osc4.tune` (exact `kParamFine` in cents — **upgrade from `Fid::approx` to `Fid::exact`**!).
  - `core/serum-import/serum_voice.cpp:674-714` (`Importer::subOsc()`): set defaults `osc4.destination = 3`, `osc4.on = 0`, `osc4.wavetable = kWavetableSub`, `osc4.unison.voices = 1`, `osc4.unison.spread = 0`, `osc4.unison.law = 0`, `osc4.smooth_interp = 0`.
  - `core/serum-import/serum_fx.cpp:674,682,719`: map `id == 4` (`Oscillator4` / `SubOsc`) modulation targets and routing slots (`prefix[4]`) to `"osc4"` (`kParamFine` -> `"osc4.tune"`, `kParamVolume` -> `"osc4.level"`, etc.).
  - `core/serum-import/serum_import.cpp:567`: map `kParamOscS` to `voicectl.osc.sub` (or `voicectl.osc.d` per Open Decision 3).
  - `core/serum-import/serum_map.cpp:52-55`: `kFM_SUB` (`53`), `kFMX_SUB` (`57`), `kFMP_SUB` (`61`), `kPD_SUB` (`65`), `kAM_SUB` (`69`), `kRM_SUB` (`73`) already map to the exact `Z` indices (`Osc 4` on Osc 1..3) with zero change!
- **Vital import (`core/vital-import/vital_import.cpp:1466-1479`):** currently drops `sub_on` / `sub_*` with `Reason::subOscillator` (`"no_sub_oscillator"`). Leave unchanged in this plan (out of scope for Sub->Osc D replacement; can be wired to `osc4.*` in a follow-up if desired).

---

## 3. Engine Work

### 3.1 Simple-State Fast Path (`WtOsc` and `Voice`)

Measured on Key 61 (`docs/dsp-knowledge/measurement.md:90`), a plain wavetable oscillator in the sub role (`U = 1`, no warp, no morph, static frame) costs `0.012 ms/block` more than `Voice::sub` at 8 voices (`0.095 ms` vs `0.083 ms`). Inspecting `core/engine-own/osc/wt_osc.h:731-1000,1456-1563` and `core/engine-own/voice/voice.cpp:1280-1502` shows five sources of unnecessary work in that state:
1. `WtOsc::render` zero-fills `L` and `R` (`wt_osc.h:733-734`), then `renderPlainLanes` loads `L[k]` / `R[k]`, adds `y * gl` / `y * gr`, and stores back (`wt_osc.h:1558-1559`) even when `count == 1`.
2. `renderPlainLanes` tests `if (cB != nullptr)` and increments `vk` on every 4-sample iteration (`wt_osc.h:1539,1555`) and sets up `vwb0 / vdwb / vinvN` (`wt_osc.h:1492-1494`) even when `cB == nullptr` (single static frame).
3. `WtOsc::render` runs the `warpBandwidthFactor` loop (`wt_osc.h:758-760`) and `filterGain` / `filt0` / `filt1` setup (`wt_osc.h:909-921`) even when `tick.warp[0] == 0 && tick.warp[1] == 0`.
4. When pan is centred (`sameBits(curGainL[0], curGainR[0]) && sameBits(prevGainL[0], prevGainR[0])`), `renderPlainLanes` multiplies `y * gl` and `y * gr` twice (`wt_osc.h:1558-1559`).
5. `Voice::tick` calls `osc[o].updateMorph(...)` (`voice.cpp:1465`) on every period even when `t.morphType == kMorphNone && !morphActive`.

**Fast-path design (gated by a new savings bit `kOwnSavingOscSimple` for A/B testing and bit-identity proof):**
- **Entry predicate in `WtOsc::render`:** `!reference_ && count == 1 && !warped && tick.warp[0] == 0 && tick.warp[1] == 0 && !morphing && cB == nullptr` (1 unison voice, unwarped, unmorphed, static frame).
- **What `renderSimpleLanes<Steady, MonoGain>` does:**
  - Skips the upfront `std::fill(L, L + n, 0.0f)` and `std::fill(R, R + n, 0.0f)` (`wt_osc.h:733-734`) and overwrites `L[k]` / `R[k]` directly instead of load + add + store.
  - Omits `cB`, `vk`, `vwb0`, `vdwb`, `vinvN`, warp bandwidth loop, and filter-warp setup completely.
  - When `MonoGain == true` (`sameBits(pg, pgr) && sameBits(cgl, cgr)`), computes `const float32x4_t s = vmulq_f32(y, g)` once and stores `s` to both `L + k` and `R + k`.
  - When `curGainL[0] == 0 && curGainR[0] == 0 && prevGainL[0] == 0 && prevGainR[0] == 0`, fills `L`/`R` with `0.0f` and advances phase once (`wt_osc.h:799-810`).
- **In `Voice::tick` (`voice.cpp:1465`):** skip `osc[o].updateMorph(...)` when `t.morphType == kMorphNone && !osc[o].isMorphActive()` (resetting `morphAge = 0` inline only if non-zero).
- **Keep `simd::halfSum` in `Voice::render` (`voice.cpp:1931`):** guarantees exact bit-identity on subnormals under FTZ and extreme values; `halfSum` over 32 floats is 8 NEON instructions.

**Bit-identity and `vector-paths.md` compliance (`docs/dsp-knowledge/vector-paths.md:3-8,37-44`):**
- **Tolerance / bit-identity:** Because `curGainL/R >= 0` (`level >= 0`, `amp >= 0`, `panL/R >= 0`), the only possible bit difference between `0.0f + (y * g)` and direct store `y * g` is `-0.0f` if a table sample were `-0.0f` (value difference `0.0`, `0 ULP`). Built-in tables produced by `wavetable_bank.cpp` have no `-0.0f` when zero-canonicalized; `renderSimple` computes the exact same Hermite polynomial (`hermite4`), integer phase progression, and gain multiply as `renderPlainReference`, in the same order, with no fused multiply-add and no reciprocal estimates.
- **Compiler & object-code check:** `wt_osc.h` includes `dsp/simd.h` (`#pragma GCC optimize("fp-contract=off")`). Verify with `objdump -d` on the ARMv7 and AArch64 Release objects (`vector-paths.md:39-44`): `0` fused ops and `0` reciprocal estimates on ARMv7, and no new fused ops in `renderSimpleLanes` on AArch64.
- **Proving test:** Add `simple_path_matches_reference` to `core/tests/test_own_wt_osc_savings.cpp` comparing `renderSimple` against `renderPlainReference` (`setReference(true)`) across: steady vs ramping pitch/gain, centred (`MonoGain`) vs panned, `n = 32` and non-power-of-two `n = 19`, zero/subnormal inputs, all 6 frames of `"Sub"` plus morphing tables (verifying `renderSimple` disengages when `cB != nullptr`, `U > 1`, `warp != 0`, or `morph != 0`). Run on Mac, AArch64 qemu-user (default + FTZ), and ARMv7 qemu-user (FTZ via `core/tests/fp_flush_mode.h`).

### 3.2 Full 4-Oscillator Parity in `core/engine-own/` and `core/src/`

The prototype on `agy/osc4-proto` guarded fixed 3-oscillator arrays with `o < 3` (`osc4-proto-REPORT.md:66-69`). Production Osc D removes every `< 3` restriction:
- **Content & decoding:**
  - `core/include/synthyboy/content_state.h:18-32,53,61,71,114`: `kMaxContentWavetables = 4`, `kNoiseSampleOsc = 5`, `kMaxContentSamples = 5`, `kMaxContentRemaps = 16`, `kMaxContentSpectralFilters = 4`, `kMaxContentInstruments = 4`.
  - `core/src/content_state.cpp:171-275`, `core/src/state.cpp:709-875`, `core/src/user_content.cpp:422,439`, `core/src/shell_features.cpp:243-263`: accept `osc` in `1..4` (and `5` for Noise sample).
  - `core/engine-own/osc/content_set.h:35-39`, `core/engine-own/osc/content_set.cpp:66-168`: `sample[5]` (`0..3` = Osc 1..4, `4` = Noise), `userTable[4]`, `instrument[4]`, `remap[4][4]`, `specFilterX[4]`, `specFilterY[4]`.
  - `core/engine-own/osc/lib_osc.cpp:626,664,851,903,1087`: remove `oscIndex < 3` / `oscIdx < 3` guards; Noise sample reads `sample[4]`.
- **Voice & Engine wiring:**
  - `core/engine-own/voice/voice.h:374-400`, `core/engine-own/voice/voice.cpp:1284-1456,1886-1960`:
    - Remove `o < 3` guards on `ContentSet` lookups, `missingBits` (bits `0..3` = Osc A..D, bit `4` = Noise; verify all consumers of `missingMask()`), `vc.mask[o]` (`vc.mask[0..3]` = Osc A..D, `vc.mask[4]` = Noise), `srcLevel` (`0..2` = Osc A..C, `3` = Noise, `4` = Osc D, matching `kSources[42..46]` in `core/src/modulation.cpp:38`), `srcSq`, `meterSource`, and `route`.
    - Simplify `pitchTap[4]` / `pitchTapOn[4]` (`0..3` = Osc 1..4; remove the `tapIdx = o == 3 ? 4 : o` bridge from `voice.cpp:1321,1370-1394`).
    - Wire warp cross-mod `cross[3]` to `oscMono[o == 3 ? 2 : 3] + t0` (`Z`: Osc 4 for Osc 1..3, Osc 3 for Osc 4) in `voice.cpp:1890-1896`.
    - If Open Decision 2 selects option A (`osc1..4.lowest_only`), apply the `tunedKey > g.lowestNote + 0.5f` gate (`voice.cpp:1539`) inside the `for (int o = 0; o < 4; ++o)` loop.
  - `core/include/synthyboy/readout.h:40-53`, `core/engine-own/own_engine.h`, `core/engine-own/own_engine.cpp:1120,1592-1614`:
    - Extend `LiveValues::multisampleZone[4]`, `multisampleKey[4]`, `sampleHead[4]`, `voicePos[4][kReadVoices]`, `numGrains[4]`, `grainPos[4][kReadGrains]`, `grainLife[4][kReadGrains]`.
    - Update `computeEffectiveSoloMask` (`own_engine.cpp:1592-1614`) and `core/include/synthyboy/mixer_routing.h:24-120` to bind strips `0..3` to `osc1..osc4` (per Open Decision 6).
- **Display & Catalogue:**
  - `core/include/synthyboy/osc_cycle.h:64,102`, `core/src/osc_cycle.cpp:121,135,190,228`: accept `osc` `1..4` for Osc A..D and `osc == 5` for Noise (`kNoiseSampleOsc`).
  - `core/src/wavetable_catalogue.cpp:118-132`: include `kWavetableSub` (`15`, `"Sub"`) in `kBasic[]` so every oscillator's wavetable browser exposes `"Sub"` directly after `"Saw Down"`.

### 3.3 Sub Renderer Removal Sequence

Do **not** delete `Voice::sub` in the first commit. Use a two-stage retirement:
1. **Stage 1 (Migration & Parity Proof):** Keep `Voice::sub` functioning alongside `osc4` while implementing `migrateV6ToV7`, full 4-oscillator parity, and `renderSimple`. Run `test_own_sub_table` and the 14-preset audio verification comparing pre-migration (Sub) vs post-migration (`osc4` + `"Sub"` table) renders in the same binary.
2. **Stage 2 (Sub Renderer Deletion):** Once all 14 presets and `test_own_sub_table` pass parity (`<= 0.01 dB` / bit-exact on `spread = 0 %`), delete:
   - `Voice::sub`, `SubPart`, `subTick`, `subCh`, `subBlend`, `subSend`, `subPhase()`, `setSubPhase()` (`core/engine-own/voice/voice.h`, `voice.cpp:120,393,1256,1504-1552,1945-1960`);
   - `SubIdx` (`core/engine-own/voice/param_index.h:23-28,79`, `param_index.cpp:45-46`);
   - `kGroupSub` (`voice.cpp:90`: `kNumGroups` drops `29 -> 28`);
   - `sections::sub`, `sections::tickSub` (`core/engine-own/dsp/section_timing.h:28,39,52-53`);
   - `LiveValues::subPhase` (`core/include/synthyboy/readout.h:53`) and `OwnEngine::liveSubPhase` / `prevSubPhase` (`core/engine-own/own_engine.cpp:235,1099,1108,1118-1119`);
   - `head == "sub"` in `core/engine-own/own_support.cpp:60-61`;
   - `OwnEngine::updateLowestNote` / `globals.lowestNote` ONLY if Open Decision 2 retires `sub.mono`.
   - **Keep** `kRoundedRectTable` inside `core/engine-own/osc/wavetable_bank.cpp:157` because `case kWavetableSub:` reuses it for frame 1 (`Rounded Rect`).

### 3.4 Engine Capabilities

- `core/include/synthyboy/engine_caps.h:59,82`: keep `kCapSubOsc` (bit 35) and `kCapSubPhase` (bit 52) frozen in `EngineCaps` so no existing bit moves.
- `core/include/synthyboy/engine_caps.h:107-128`: append `kCap2Osc4 = 1ull << 12` to `EngineCaps2` (covers `osc4.*` keys and `oscN.wavetable == kWavetableSub`), add it to `kCap2AllKnown`, and map `"osc4"` in `cap2Name()`.
- `core/src/engine_caps.cpp`: classify `osc4.*` keys and `wavetable == kWavetableSub` under `requiredCaps2` / `requiredCapsForValue2` -> `kCap2Osc4` (while retaining any type-specific caps like `kCap2Granular`/`kCap2Spectral`/`kCap2Multisample` on `osc4.gran.*` etc.).
- `core/engine-own/own_support.cpp:150-163`: add `kCap2Osc4` to `ownCapabilities2()`; drop `kCapSubOsc` and `kCapSubPhase` from `ownCapabilities()` in Stage 2 (and update `core/tests/test_engine_caps.cpp` accordingly).

---

## 4. Shell and Skin Work

> superseded by 7a

### 4.1 "Osc D" Tab in Place of "Sub" (Tab Count Unchanged)

- **`skin/TUI.json:9744-10030`:** Rename `tabName` from `"Sub"` to `"Osc D"` at `fnKeyIndex: 1, fnKeySubIndex: 3`. Tab count stays at `37` (the existing 37-vs-SDK-32 status in `TODO.md:7` does not worsen).
- Keep the root child `"Screen"` referencing `"oscScreen"` (`skin/TUI.json:9772`). Keep the marker coordinates `(12, 616)` and `(1250, 556)` and sentinel RGB colors `0xbf3a2c` / `0x3abf64` (`shell-mpc/overlay/overlay_layout.h:30`, `overlay_layout.json:232-235`, `backgrounds_manifest.h:36`) so the DRM Page Guard shim (`docs/dsp-knowledge/mpc-display.md:207`) detects the tab identically; rename the logical view string `"oscsub"` -> `"oscd"` in `overlay_layout.h`, `overlay_layout.json`, `backgrounds_manifest.h`, `scripts/screen-catalog.json:31`, and `scripts/xl-ui-test/{disabled,inventory}.py` (keeping the PNG filenames or renaming them atomically with `TUI.json`).
- **`skin/defs_osc.json`:**
  - Widen `oscHeaderAbc` (`skin/defs_osc.json:8738`), `oscNativeAbcSettings` (`6108`), and the pan/level layers (`261, 874`) from `RangedEnabling/1/3/5/Parameter 2876` to `RangedEnabling/0/3/5/Parameter 2876` (sources `0..3` = Osc A..D, `4` = Noise).
  - Because `oscScreen` is shared by all five tabs under `fnKeyIndex 1`, deleting the Sub header and Sub settings subtrees directly reduces the expanded component count of every Osc tab (`AGENTS.md` Page-loading pattern rule 1: Compact tab tree).

### 4.2 Oscillator C++ Layer (`shell-mpc/native_osc_controls.h`, `shell-mpc/overlay/osc_*.h`, `synthyboy_mpc.cpp`)

- **`shell-mpc/native_osc_controls.h:16-80`:**
  - Change source order to `1..4 = Osc A..D`, `5 = Noise` (aligned with Open Decision 6): `kSourceNames = { "Osc A", "Osc B", "Osc C", "Osc D", "Noise" }`, `kRoutingNames`, `kPowerNames`.
  - Update `isAbcSource(source)` (`line 32`) to `source >= 1 && source <= 4`, `kAbcSources = 4` (`line 28`), and `abcTitle()` (`lines 76-79`) to return `"OSC A"`, `"OSC B"`, `"OSC C"`, `"OSC D"` with `abcTitleValue()` mapping `1..4` to `0..3 / 3.0f` (or `1..4 / 4.0f` matching skin `replacementStrings`).
  - Keep `kSubSettings = 7` (`line 17`) as **inert reserved handle offset** inside `nativeui::kOscSettings` (`shell-mpc/native_ui_params.h:62`) so `kNoiseSettings` and every handle after it never shift.
- **`shell-mpc/overlay/osc_model.h:27-360`:** Change `enum class Instance : uint8_t` to `{ A, B, C, D, Noise }`; remove `inst == Instance::Sub` branches (`lines 266, 325, 332, 344, 356`).
- **`shell-mpc/overlay/osc_display.h:52-378`:** Remove `fillSub()`; route `A..D` (`osc 1..4`) through `synthyboy::OscCycle` and Noise through `osc 5`.
- **`shell-mpc/overlay/osc_ui.h` & `shell-mpc/overlay/osc_page.h`:** Remove every `sel_ == playosc::kSub` and `SettingsSub` branch; bind all four oscillators `1..4` uniformly to `osc1.* .. osc4.*`.
- **`shell-mpc/synthyboy_mpc.cpp:6752-6760` (`buildWarpItems`):** Extend `info.key[3]` check from `'1'..'3'` to `'1'..'4'` and `kOscTypeIdx[4]` so Osc D's two-level WARP choice list filters spectral warps properly; remove `SettingsSub` handling at `line 7057`.

### 4.3 Play Panels

- **`shell-mpc/overlay/play_osc.h:10-19`:** Set `kA = 1, kB = 2, kC = 3, kD = 4, kNoise = 5`, `kKeys = { "a", "b", "c", "d", "noise" }`, `oscNumber(inst)` returning `1..4` for `kA..kD` and `0` for `kNoise`, `instanceOfOsc(n)` returning `n` for `1..4`.
- **`shell-mpc/play_params.h:34-240`:** Delete `kSubKeys` (`line 55`); all four oscillators share the uniform 8 proxy slots; set `kNames` (`line 226`) to `{ "Osc A", "Osc B", "Osc C", "Osc D", "Noise" }`. In `playFromChunk` (`line 236`), migrate legacy `"mpcPlayOsc5"` from v1..v6 chunks (`1 -> 4`, `2 -> 1`, `3 -> 2`, `4 -> 3`, `5 -> 5`) and write `"mpcPlayOscD"` (or bump key) so v7 chunks round-trip cleanly.
- **`shell-mpc/native_play_osc.h:14,62-70`:** Remove `Layout::Sub`; map sources `1..4` to `AbcWave`/`AbcContent` frames and source `5` to `Noise` while keeping `kHandles = 31` (`line 15`) unchanged.
- **`shell-mpc/native_play_list.h:26,30-31,62-63,80-97`:** Update `oscSelectNames()` to `{ "Oscillator A", "Oscillator B", "Oscillator C", "Oscillator D", "Noise" }`. Keep `kLastCode = 14` (`line 34`) and leave codes `11` (`SubWave`) and `12` (`OscOctave`) as unused reserved codes so `LfoStyle = 13` and `LfoSync = 14` never renumber in `skin/TUI.json`.
- **`shell-mpc/overlay/play_view.h` & `shell-mpc/ui/play_rows.h:54`:** Remove `playosc::kSub`, `SubWave`, and `OscOctave` branches; all four oscillators show the Route cell.
- **`shell-mpc/synthyboy_mpc.cpp:3102` (`playSelectFirstActiveOsc`):** Check `osc1.on`, `osc2.on`, `osc3.on`, `osc4.on`, `noise.on` in order.
- **`skin/TUI.json:2244-2285,4238,4275,4629-4855`:** Update `Parameter 2676` `replacementStrings` to `["Osc A", "Osc B", "Osc C", "Osc D", "Noise"]`; replace the `Play Native OSC Sub *` block (`IndexedEnabling/0/5/Parameter 2676`) with the 4th compact oscillator panel (matching `4890-5652`, including Route); widen header/route gate to `RangedEnabling/0/3/5/Parameter 2676`.

### 4.4 Mixer Strips

- Strip count remains `10` (`kMixerStrips = 10`, `shell-mpc/native_ui_params.h:23`).
- **`shell-mpc/overlay/mixer_ui.h:66-71`:** Replace `SB_MIX_SRC (0, "sub"), SB_MIX_SRC (1, "osc1"), SB_MIX_SRC (2, "osc2"), SB_MIX_SRC (3, "osc3")` with `SB_MIX_SRC (0, "osc1"), SB_MIX_SRC (1, "osc2"), SB_MIX_SRC (2, "osc3"), SB_MIX_SRC (3, "osc4")` (per Open Decision 6).
- **`shell-mpc/synthyboy_mpc.cpp:4207,4228`:** Update `stripNames[]` to `{ "Osc A", "Osc B", "Osc C", "Osc D", "Noise", "Filter 1", "Filter 2", "Bus 1", "Bus 2", "Master" }`.
- **`skin/TUI.json:17081-17820` (Mixer tab):** Update the four oscillator strips `A, B, C, D` so the `D` strip binds `Power`, `Destination`, `Level`, `Pan`, `Send1`, `Send2` to `osc4.*`'s host-index tail handles (`kAppendedEngineHostBase + {0, 10, 1, 2, 61, 62}` — exact offsets from `engineToHostIndex()`), and its `Destination` cell maps `ListOpen` to the newly appended `choicelist::kSlotHandles` opener slot for `osc4.destination`.

### 4.5 Mod Lists and Voice Control

- **Mod destination groups (`shell-mpc/overlay/mod_ui.h:397-414`, `shell-mpc/native_choice_list.h:78`, `skin/TUI.json:2064`):**
  - Update `destModuleOf()` to classify `"Osc 4"` / `"Oscillator 4"` into `OSC D` and `"Noise"` into `NOISE`, excluding inert `sub.*`.
  - Update `kModDestinationGroupNames` (`native_choice_list.h:78`) AND `Parameter 2938` `replacementStrings` (`skin/TUI.json:2064`) identically (enforced by `scripts/validate_synthyboy_skin.py:769`): `["ALL MODULES", "OSC A", "OSC B", "OSC C", "OSC D", "NOISE", "FILTER 1", "FILTER 2", "ENVELOPES", "LFOS", "FX", "MASTER"]`.
  - Update `DestIndex::build()` (`shell-mpc/overlay/ui_bind.h:497-521`) to skip dead `sub.*` keys; total groups become `36 <= lfopick::kMaxGroups (40)` (`shell-mpc/native_lfo_pick.h:19`).
- **`skin/TUI.json` `replacementStrings`:** Update warp names (`lines 1620-2011`: `"from Sub"` -> `"from Osc 4"`), `ratio_src` (`lines 2580, 2643, 2694`: `"Sub"` -> `"Osc 4"`), `Parameter 2876` (`line 1423`: `"Osc D"`), and add `osc4.*` choice/destination `replacementStrings` at their tail host indices.
- **Voice Control (`shell-mpc/overlay/voice_ui.h:51,85,99,116`, `skin/defs_voice.json:2539-2563`):**
  - Rename `kOscSub` -> `kOscD` and `"Osc Sub"` -> `"Osc D"`.
  - Draw new `voiceNativeTargets_oscd_*_on/off.png` via `components/native/button/` (per `components/AGENTS.md` and `AGENTS.md` "Every control comes from its component") and bind to `Parameter 2124` (or `voicectl.osc.d` host tail index per Open Decision 3).

### 4.6 Q-Link Maps and Append-Only Handle Blocks

- **`skin/Q-Links.json`:** Requires **zero edits**. Every screen tab (`lines 15-861`) maps `Q-Link 1..16` to `2703..2718` (`QRouter`) and `Program Mode Q-Links` (`lines 863-880`) maps `0..15`, all of which stay frozen by §2.3.
- **Append-only handles (`shell-mpc/native_ui_params.h`, `shell-mpc/native_choice_list.h`):**
  - `nativeui` base stays at host index `2719` (`static_assert`s at `native_ui_params.h:168,174,175,210` stay untouched).
  - Append `engineToHostIndex(findParamIndex(hashKey("osc4.destination")))` (and any other new direct `osc4.*` dropdown host index) to the end of `choicelist::kSlotHandles` (`shell-mpc/native_choice_list.h:34-47`); `slotParameter()` automatically assigns `>= 4027 + existingTailSlots`.
  - Update `scripts/skin-param-extra.cpp` and `scripts/validate_synthyboy_skin.py:141-188` so `plugin_param_count()` accounts for the `osc4.*` tail block AND `check_display_bindings()` pins `live = range(2637, 2637 + 4 + 32)` (`kLegacyEngineHostCount`, not `docs/params.json["count"]`).

### 4.7 What Is Deleted

| Area | Deleted symbols / definitions / files |
|---|---|
| `skin/defs_osc.json` | `oscHeaderSub` (`14468`), `oscHeaderWaveform` (`14223`), `oscHeaderOct` (`14339`), `Sub Header` (`8746`), `sub.tune` (`7702`), `sub.phase` (`7738`), `sub.env1` (`7774`), `sub.mono` (`7810`), `sub.phase_contiguous` (`7846`), `sub_blend` (`9828`), `Osc Native Pan Sub` (`285, 616`), `Osc Native Level Sub` (`898, 1229`) |
| `skin/defs_play.json` | `playSubWaveTitled` (`865`), `NativeInactive playSubWaveTitled` (`3826`), `NativeActive playSubWaveTitled` (`3951`), `playSubLevel56` (`2693`), `NativeInactive playSubLevel56` (`5210`), `NativeActive playSubLevel56` (`5337`) |
| `shell-mpc/overlay/osc_presets.h` | `PanelSlot::SubCrs`, `SubEnv1`, `SubMono`, `SubPhase`, `SubContig` (`16`), `kSubFullItems`, `kSubBlocks`, `kSubFullQ`, `kSubFull` (`119-130`); rename `PanelSlot::SubBlend` (`16, 140, 144`) -> `PanelSlot::NoiseBlend` |
| `shell-mpc/overlay/osc_display.h` | `OscDisplay::fillSub()` (`378`) and `sel_ == playosc::kSub` branches (`68, 83-88, 219, 284`) |
| `shell-mpc/play_params.h` | `kSubKeys` (`55`) and `playosc::kSub` special cases (`53, 158`) |
| `shell-mpc/native_play_osc.h` | `Layout::Sub` (`14`) |
| `scripts/validate_synthyboy_skin.py` | `"oscHeaderSub"` from `HEADER_FORMS` (`55`), `"Sub"` replaced by `"Osc D"` (`34, 47`) |

### 4.8 Skin Editing Rules Enforced (`AGENTS.md`)

- Edit `skin/TUI.json`, `skin/defs_osc.json`, `skin/defs_play.json`, `skin/defs_voice.json` directly (no generator); format with `python3 scripts/skin-format.py` and verify `rewritten` (preserves duplicate `version` keys).
- Every dropdown opens the plugin's paged native list (`nativeListModal`); zero `MenuOverlay`.
- Alias rule (`check_alias_rules`): plain alias names in definitions, modifiers (`IndexedEnabling/1/2/`, `RangedEnabling/`, `ResetOnGestureEnd/`, `WithName[]/`) only on `Parameter N` in outermost instances, every non-empty remap includes `Data`.
- Label-overlap rule (`find_label_covers`): no ungated `Label` or `Image` drawn above interactive controls.
- Gate every skin edit with `SYNTHYBOY_SKIN_ACCEPT_CHANGES=1 python3 scripts/validate_synthyboy_skin.py`; run `scripts/skin-baseline-update.py` only after Key 61 hardware verification.

---

## 5. Content, Presets, and Documentation

> superseded by 7a

### 5.1 Factory Presets Using the Sub (`14` of `184` `.sbpreset` Files)

Scan of all `184` files under `content/presets/**/*.sbpreset`:
- **0** presets use `"from Sub"` warp indices (`53, 57, 61, 65, 69, 73`), `oscN.ratio_src == 4`, `modNN.source == 47` (`sub`), `sub.mono == 1`, `sub.phase != 0`, `sub.phase_contiguous == 1`, `sub.pan != 0`, `sub.tune != 0`, `sub.filter_blend != 0`, `sub.bus1/2_send != 0`, `voicectl.osc.sub == 0`, or `content.samples[].osc == 4`.
- **14** presets have `sub.on = 1` (all with `sub.destination = 3` Effects, `sub.env1 = 1`, `sub.pan = 0`, `sub.tune = 0`, `sub.mono = 0`), and **13** of them carry **14** modulation routes targeting `sub.level` (`choice 434` -> `1262`):

| # | Preset (`content/presets/...`) | `sub.waveform` -> `osc4.frame` | `sub.octave` -> `osc4.transpose` | `sub.level` | Mod slots targeting `sub.level` (`434` -> `1262`) |
|---:|---|---|---|---:|---|
| 1 | `Bass/analog_sweep_bass.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `38` | `mod10` (src `22`, `+40 %`) |
| 2 | `Bass/bend_formant_growl.sbpreset` | `0` (Sine) -> `0` | `0` -> `0` | `55` | `mod19` (src `29`, `+30 %`) |
| 3 | `Bass/harmonic_wah_bass.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `45` | `mod10` (src `22`, `+40 %`) |
| 4 | `Bass/ladder_fm_bass.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `40` | `mod10` (src `22`, `+40 %`) |
| 5 | `Bass/pd_reso_acid_bass.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `28` | `mod14` (src `30`, `+40 %`) |
| 6 | `Bass/pink_noise_sub.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `52` | `mod09` (src `20`, `+40 %`) |
| 7 | `Bass/subterranean_duo.sbpreset` | `0` (Sine) -> `0` | `0` -> `0` | `70` | `mod12` (src `22`, `+30 %`) |
| 8 | `Bass/sync_saw_raw_bass.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `42` | `mod11` (src `22`, `+40 %`) |
| 9 | `Keys/free_bar_vibraphone.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `14` | `mod09` (src `21`, `+35 %`) |
| 10 | `Keys/glass_zone_bells.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `14` | `mod12` (src `30`, `+60 %`) |
| 11 | `Keys/tempo_gate_chords.sbpreset` | `2` (Triangle) -> `40` | `-1` -> `-12` | `0` | `mod03` (src `7`, `+40 %`), `mod10` (src `19`, `+20 %`) |
| 12 | `Pad/brass_swell_ensemble.sbpreset` | `2` (Triangle) -> `40` | `-1` -> `-12` | `26` | none |
| 13 | `Pad/lorenz_garden.sbpreset` | `0` (Sine) -> `0` | `-1` -> `-12` | `24` | `mod24` (src `29`, `+40 %`) |
| 14 | `Pad/mid_side_halo.sbpreset` | `2` (Triangle) -> `40` | `-1` -> `-12` | `30` | `mod17` (src `29`, `+40 %`) |

### 5.2 Conversion and Audio Verification

- **Conversion:** Load each of the 14 `.sbpreset` files through `loadStateWithContent()` (running `migrateV6ToV7()`) and write back at `version: 7` with `saveState()`, preserving outer preset metadata (`name`, `author`, `category`, `tags`, `description`). Each converted preset gets `osc4.on = 1`, `osc4.wavetable = 15`, `osc4.frame = waveform * 20`, `osc4.transpose = octave * 12`, `osc4.level = level`, `osc4.unison.voices = 1`, `osc4.unison.spread = 0`, `osc4.unison.law = 0`, `osc4.destination = 3`, `osc4.env1 = 1`, `sub.on = 0`, and `modNN.destination: 434 -> 1262`.
- **Sound verification (must pass before Stage 2 deletes `Voice::sub`):**
  1. Render all 184 presets BEFORE migration (Sub renderer active) using `synthyboy_preset_render --engine own --tier all --wav /tmp/before --chord-wav /tmp/before --float32 --hash` (`tools/preset-render/`).
  2. Render all 184 presets AFTER migration (Osc 4 active, `sub.on = 0`) into `/tmp/after`.
  3. **Pass criteria:**
     - **170 non-Sub presets:** `.hash` files match bit-for-bit across all 3 tiers (`low`, `medium`, `high`), single note and chord (`510` pairs).
     - **14 Sub presets:** RMS and peak delta `<= 0.01 dB`, max sample residual `<= 1e-5` (`-100 dBFS`) across all 3 tiers (`low`, `medium`, `high`), single note and chord (`84` pairs).
     - **Macro-modulated level check:** for the 13 presets with `modNN -> sub.level`, render an additional pass with the driving Macro at `50 %` and `100 %` (and LFO 1 active on `tempo_gate_chords`) and verify `<= 0.01 dB` parity against the pre-migration Sub render.

### 5.3 MPC `.xpl` Presets (`content/mpc-presets/`, `184` Files)

- Each `.xpl` file embeds a JUCE base64-encoded JSON VST2 chunk inside `<state>...</state>` (`content/mpc-presets/002-Bass Sub+808-Pink Noise Sub.xpl:9`).
- Unmodified v6 `.xpl` files remain loadable via `effSetChunk` -> `migrateV6ToV7()`.
- Update the 14 affected `.xpl` files in `content/mpc-presets/` by re-encoding their `<state>` JSON payload at state v7 (preserving the XML header, `<PLUGIN file="...">`, `<preset>`, `"mpcProgram"`, and `"mpcProgramName"` verbatim; verify `scripts/build-mpc.sh:215-219` packages all 184 `.xpl` files cleanly).

### 5.4 Parameter Docs, User Guides, and Screen Library

- **`docs/params.json`:** Regenerate with `synthyboy_paramdump` (`tools/paramdump/paramdump.cpp:2`) after parameter/modulation changes land, so `count`, `stateVersion: 7`, `modSources`, `modDestinations`, and `params` match `paramTable()` (verified by `scripts/tests/test_docs_release.py` and `scripts/validate_synthyboy_skin.py:143`).
- **`docs/PARAMETERS.md`:** Hand-update from `docs/params.json` (`tools/paramdump/paramdump.cpp:2`) to document `osc4.*`, `"Sub"` wavetable (`15`), updated warp names (`"from Osc 4"` / `"from Osc 3"`), `ratio_src` (`"Osc 4"`), `osc_d` source, and mark `sub.*` as deprecated inert legacy positions.
- **User guides:** Update `docs/user-guide/SynthyBoy-MPC-User-Guide.md` (32 Sub occurrences: TOC, intro, tab table, Play panel, section `5.4 Sub` -> `5.4 Osc D`, Mixer strips, Voice Control targets, Mod Sound sources) and `docs/user-guide/hu/SynthyBoy-MPC-felhasznaloi-kezikonyv.md` (25 Sub occurrences).
- **Screen docs & hardware captures (`AGENTS.md` Screen image library):** Update `docs/ui-components/screens/` pages for Osc, Play, Mixer, Voice, and Mod. After Key 61 deployment, capture `docs/screens/oscd.jpg` and refresh `docs/screens/{play,mixer,voice,mod}.jpg` via the `mpc-screen-photo` skill; never overwrite `docs/screens/old/oscsub_old.jpg`.

---

## 6. Work Packages

> superseded by 7a

Every file belongs to **one** owner package. Where a package adds or modifies behaviour testable before implementation, the worker makes **two commits**: (1) the failing targeted test, then (2) the change making that test pass. Each worker runs **only** its own targeted test (no full suite, no cross-build; per `shell-mpc/ui/AGENTS.md:36-38` and `AGENTS.md` "No tests during UI rewrites" for pure UI/skin edits).

### 6.1 Dependency Order and Parallelism

```mermaid
flowchart LR
    WP1["WP-1: Core Params, State v7 & Caps"]
    WP2["WP-2: Engine 4-Osc Parity & Sub Removal"]
    WP3["WP-3: WtOsc Simple-State Fast Path"]
    WP4["WP-4: Serum Importer SubOsc -> osc4"]
    WP5["WP-5: MPC Shell Host Tail & Native Contracts"]
    WP6["WP-6: Overlay Pages & Displays"]
    WP7["WP-7: Native Skin, Art & Validator"]
    WP8["WP-8: Presets, .xpl & Docs"]
    INT["Integration Build & Device Checks"]

    WP1 --> WP2
    WP1 --> WP4
    WP2 --> WP5
    WP2 --> WP8
    WP5 --> WP6
    WP5 --> WP7
    WP3 --> INT
    WP4 --> INT
    WP6 --> INT
    WP7 --> INT
    WP8 --> INT
```

- **Wave 1 (parallel):** `WP-1` and `WP-3` (independent; `WP-3` only touches `wt_osc.h`, its savings test, and `bench/`).
- **Wave 2 (parallel, after `WP-1`):** `WP-2` and `WP-4`.
- **Wave 3 (parallel, after `WP-2`):** `WP-5` and `WP-8` (Stage 1 preset audio parity runs against the pre-removal commit before `WP-2`'s final Sub-deletion commit, or via `WP-8` after `WP-1`+`WP-2`).
- **Wave 4 (parallel, after `WP-5`):** `WP-6` and `WP-7`.
- **Wave 5:** Single Integration round (§7).

### 6.2 File Ownership Table (One Owner per File)

| File | Owner Package |
|---|---|
| `core/include/synthyboy/params.h` | WP-1 |
| `core/include/synthyboy/state.h` | WP-1 |
| `core/include/synthyboy/modulation.h` | WP-1 |
| `core/include/synthyboy/content_state.h` | WP-1 |
| `core/include/synthyboy/engine_caps.h` | WP-1 |
| `core/include/synthyboy/mixer_routing.h` | WP-1 |
| `core/include/synthyboy/readout.h` | WP-1 |
| `core/src/param_table.cpp` | WP-1 |
| `core/src/modulation.cpp` | WP-1 |
| `core/src/state.cpp` | WP-1 |
| `core/src/content_state.cpp` | WP-1 |
| `core/src/engine_caps.cpp` | WP-1 |
| `core/src/wavetable_catalogue.cpp` | WP-1 |
| `core/src/shell_features.cpp` | WP-1 |
| `core/src/user_content.cpp` | WP-1 |
| `core/tests/test_state_v7.cpp` | WP-1 |
| `core/tests/test_new_keys.cpp` | WP-1 |
| `core/tests/test_params.cpp` | WP-1 |
| `core/tests/test_engine_caps.cpp` | WP-1 |
| `core/tests/test_wavetable_catalogue.cpp` | WP-1 |
| `core/tests/CMakeLists.txt` | WP-1 |
| `core/include/synthyboy/osc_cycle.h` | WP-2 |
| `core/src/osc_cycle.cpp` | WP-2 |
| `core/engine-own/osc/content_set.h` | WP-2 |
| `core/engine-own/osc/content_set.cpp` | WP-2 |
| `core/engine-own/osc/lib_osc.h` | WP-2 |
| `core/engine-own/osc/lib_osc.cpp` | WP-2 |
| `core/engine-own/osc/warp.h` | WP-2 |
| `core/engine-own/own_engine.h` | WP-2 |
| `core/engine-own/own_engine.cpp` | WP-2 |
| `core/engine-own/own_support.cpp` | WP-2 |
| `core/engine-own/voice/own_content.h` | WP-2 |
| `core/engine-own/voice/param_index.h` | WP-2 |
| `core/engine-own/voice/param_index.cpp` | WP-2 |
| `core/engine-own/voice/voice.h` | WP-2 |
| `core/engine-own/voice/voice.cpp` | WP-2 |
| `core/engine-own/dsp/section_timing.h` | WP-2 |
| `core/tests/test_own_voice.cpp` | WP-2 |
| `core/tests/test_own_displays.cpp` | WP-2 |
| `core/tests/test_own_sub_table.cpp` | WP-2 |
| `core/tests/test_own_engine_fixes.cpp` | WP-2 |
| `core/engine-own/osc/wt_osc.h` | WP-3 |
| `core/tests/test_own_wt_osc_savings.cpp` | WP-3 |
| `bench/own_heavy_patch.h` | WP-3 |
| `bench/bench_engine.cpp` | WP-3 |
| `core/serum-import/serum_map.cpp` | WP-4 |
| `core/serum-import/serum_voice.cpp` | WP-4 |
| `core/serum-import/serum_fx.cpp` | WP-4 |
| `core/serum-import/serum_import.cpp` | WP-4 |
| `core/serum-import/serum_importer.h` | WP-4 |
| `core/serum-import/tests/test_serum_import.cpp` | WP-4 |
| `shell-mpc/synthyboy_mpc.cpp` | WP-5 |
| `shell-mpc/native_osc_controls.h` | WP-5 |
| `shell-mpc/native_play_osc.h` | WP-5 |
| `shell-mpc/native_play_list.h` | WP-5 |
| `shell-mpc/native_choice_list.h` | WP-5 |
| `shell-mpc/native_ui_params.h` | WP-5 |
| `shell-mpc/play_params.h` | WP-5 |
| `scripts/skin-param-extra.cpp` | WP-5 |
| `shell-mpc/tests/choice_list_host.cpp` | WP-5 |
| `shell-mpc/tests/chunk_load_host.cpp` | WP-5 |
| `shell-mpc/tests/play_restore_host.cpp` | WP-5 |
| `shell-mpc/tests/mixer_stereo_host.cpp` | WP-5 |
| `shell-mpc/overlay/osc_page.h` | WP-6 |
| `shell-mpc/overlay/osc_ui.h` | WP-6 |
| `shell-mpc/overlay/osc_model.h` | WP-6 |
| `shell-mpc/overlay/osc_presets.h` | WP-6 |
| `shell-mpc/overlay/osc_display.h` | WP-6 |
| `shell-mpc/overlay/play_osc.h` | WP-6 |
| `shell-mpc/overlay/play_view.h` | WP-6 |
| `shell-mpc/overlay/mixer_ui.h` | WP-6 |
| `shell-mpc/overlay/mod_ui.h` | WP-6 |
| `shell-mpc/overlay/ui_bind.h` | WP-6 |
| `shell-mpc/overlay/voice_ui.h` | WP-6 |
| `shell-mpc/overlay/overlay_layout.h` | WP-6 |
| `shell-mpc/overlay/overlay_layout.json` | WP-6 |
| `shell-mpc/overlay/backgrounds_manifest.h` | WP-6 |
| `shell-mpc/ui/play_rows.h` | WP-6 |
| `shell-mpc/overlay/tests/mixer_binding_host.cpp` | WP-6 |
| `shell-mpc/overlay/tests/views_host.cpp` | WP-6 |
| `shell-mpc/overlay/tests/page_detector_host.cpp` | WP-6 |
| `skin/TUI.json` | WP-7 |
| `skin/defs_osc.json` | WP-7 |
| `skin/defs_play.json` | WP-7 |
| `skin/defs_voice.json` | WP-7 |
| `skin/voiceNativeTargets_oscd_on.png` | WP-7 |
| `skin/voiceNativeTargets_oscd_off.png` | WP-7 |
| `scripts/validate_synthyboy_skin.py` | WP-7 |
| `scripts/screen-catalog.json` | WP-7 |
| `scripts/xl-ui-test/cases.json` | WP-7 |
| `scripts/xl-ui-test/disabled.py` | WP-7 |
| `scripts/xl-ui-test/inventory.py` | WP-7 |
| `scripts/xl-ui-test/scalars.py` | WP-7 |
| `content/presets/**/*.sbpreset` (14 Sub presets) | WP-8 |
| `content/mpc-presets/*.xpl` (14 matching `.xpl` files) | WP-8 |
| `docs/params.json` | WP-8 |
| `docs/PARAMETERS.md` | WP-8 |
| `docs/user-guide/SynthyBoy-MPC-User-Guide.md` | WP-8 |
| `docs/user-guide/hu/SynthyBoy-MPC-felhasznaloi-kezikonyv.md` | WP-8 |
| `docs/ui-components/screens/osc.md` | WP-8 |
| `docs/ui-components/screens/play.md` | WP-8 |
| `docs/ui-components/screens/mixer.md` | WP-8 |

### 6.3 Package Specifications

#### WP-1: Core Parameters, Modulation, State v7 Migration & Capabilities
- **Goal:** Implement `kWarpTypes1..4` (`Z` replacing `"Sub"` at `53, 57, 61, 65, 69, 73`), `kRatioSources[4] = "Osc 4"`, `kSources[46]` (`osc_d` / `"Oscillator D"`), `kStateVersion = 7`, `migrateV6ToV7` (§2.2, §2.4), `kNoiseSampleOsc = 5` / 4-osc content caps, `kCap2Osc4`, `WavetableCatalogue` `"Sub"` entry, `mixer_routing.h` strips `0..3 = osc1..4`, `LiveValues` `[4]` arrays, and (if Open Decision 2A) `osc1..4.lowest_only`.
- **Files:** As listed in §6.2 for WP-1.
- **Commits (2):**
  1. `test(state): add failing v6->v7 sub-to-osc4 migration and caps tests` (`core/tests/test_state_v7.cpp`, `core/tests/CMakeLists.txt`).
  2. `feat(core): bump state to v7 with sub->osc4 migration and 4-osc content bounds`.
- **Targeted test:** `synthyboy_test_state_v7`, `synthyboy_test_new_keys`, `synthyboy_test_params`, `synthyboy_test_caps`, `synthyboy_test_wavetable_catalogue`.
- **Done when:** All 5 targeted tests pass, `sbgolden::fingerprint(kNumKeysV2)` stays `0xd68cb2e0e67b6fdcull`, every v6 `sub.*` field + mod destination (`432..438, 904`) + `content.samples[].osc == 4` round-trips cleanly into v7 `osc4.*` / `osc = 5`, and re-loading a v7 state does not re-run migration.
- **Must not touch:** `core/engine-own/`, `core/serum-import/`, `shell-mpc/`, `skin/`, `content/`.

#### WP-2: Engine 4-Oscillator Parity & Sub Renderer Retirement
- **Goal:** Finish 4-oscillator engine parity (`ContentSet`, `LibOsc`, `Voice`, `OwnEngine`, `OscCycle`, `cross[3]` = `Z`, `srcLevel[4]`, `vc.mask[0..3]`, `pitchTap[4]`, mixer strips `0..3 = osc1..4`, `kCap2Osc4`). Verify audio parity of `sub.*` vs migrated `osc4.*` on all 6 waveforms and 14 factory Sub presets before deleting `Voice::sub` in the final commit.
- **Files:** As listed in §6.2 for WP-2.
- **Commits (3):**
  1. `test(engine-own): add failing 4-osc content, cross-mod, and OscCycle tests` (`core/tests/test_own_voice.cpp`, `core/tests/test_own_displays.cpp`).
  2. `feat(engine-own): complete 4-oscillator parity across ContentSet, Voice, OwnEngine, and OscCycle` (keeping `Voice::sub` alive for Stage 1 preset render check).
  3. `refactor(engine-own): remove retired Voice::sub renderer and Sub caps after parity proof` (only after WP-8's Stage 1 14-preset audio diff passes `<= 0.01 dB`).
- **Targeted test:** `synthyboy_test_own_voice`, `synthyboy_test_own_displays`, `synthyboy_test_own_sub_table`, `synthyboy_test_own_engine_fixes`.
- **Done when:** All 4 targeted tests pass, Osc 4 renders wavetable/sample/granular/spectral/multisample with own `ContentSet` and `OscCycle`, cross-mod `Z` works on all 4 oscillators, and `Voice::sub` is gone with zero lingering `< 3` oscillator guards.
- **Must not touch:** `core/engine-own/osc/wt_osc.h`, `core/src/param_table.cpp`, `core/src/state.cpp`, `shell-mpc/`, `skin/`.

#### WP-3: Simple-State Oscillator Fast Path (`WtOsc::renderSimple`)
- **Goal:** Add `WtOsc::renderSimple` (`renderSimpleLanes<Steady, MonoGain>`) for single-voice, unwarped, unmorphed, static-frame oscillators plus `updateMorph` early-out when `morphType == 0 && !morphActive`, and keep `bench/own_heavy_patch.h` (`heavy4`, `heavy4sub`) up to date.
- **Files:** As listed in §6.2 for WP-3.
- **Commits (2):**
  1. `test(osc): add failing renderSimple vs renderPlainReference bit-identity cases` (`core/tests/test_own_wt_osc_savings.cpp`).
  2. `perf(osc): add single-voice static-frame fast path in WtOsc`.
- **Targeted test:** `synthyboy_test_own_wt_osc_savings` (Mac + ARMv7/AArch64 qemu-user in integration).
- **Done when:** `renderSimple` matches `renderPlainReference` (`0 ULP` across steady/ramping, centred/panned, power-of-two and odd `n`, subnormals/FTZ) and disengages whenever `U > 1`, `cB != nullptr`, `warp != 0`, or `morph != 0`.
- **Must not touch:** `core/engine-own/voice/`, `core/src/`, `shell-mpc/`, `skin/`.

#### WP-4: Serum Importer (`SubOsc` -> `osc4.*`)
- **Goal:** Retarget Serum `Oscillator4` / `SubOsc4` rules, `Importer::subOsc()`, modulation destination mapping (`id == 4`), routing slot `prefix[4]`, and Voice Control `kParamOscS` from `sub.*` to `osc4.*` (`kWavetableSub`, `unison.spread = 0`, exact `osc4.tune` cents).
- **Files:** As listed in §6.2 for WP-4.
- **Commits (2):**
  1. `test(serum-import): expect SubOsc import to populate osc4 with Sub wavetable` (`core/serum-import/tests/test_serum_import.cpp`).
  2. `feat(serum-import): map Serum SubOsc directly to osc4`.
- **Targeted test:** `synthyboy_test_serum_import`.
- **Done when:** Serum SubOsc unit tests pass with `osc4.on`, `osc4.wavetable == 15`, `osc4.frame == shape * 20`, `osc4.unison.spread == 0`, exact `osc4.tune`, and zero writes to legacy `sub.*`.
- **Must not touch:** `core/vital-import/`, `core/engine-own/`, `shell-mpc/`, `skin/`.

#### WP-5: MPC Shell Host-Index Tail & Native C++ Contracts
- **Goal:** Decouple VST2 host indices in `synthyboy_mpc.cpp` (`0..4069` frozen; `osc4.*` mapped to tail block `>= 4070`), treat legacy `sub.*` host writes as restore-window no-ops, append `osc4.destination` host index to `choicelist::kSlotHandles`, update `native_osc_controls.h`, `native_play_osc.h`, `native_play_list.h`, `play_params.h`, `synthyboy_mpc.cpp` (`buildWarpItems` `'1'..'4'`, `stripNames`, `playSelectFirstActiveOsc`, `mpcPlayOsc5` chunk migration), and update `scripts/skin-param-extra.cpp`.
- **Files:** As listed in §6.2 for WP-5.
- **Commits (2):**
  1. `test(shell-mpc): add host-index stability, v6 chunk reload, and osc4 choice-list tests` (`shell-mpc/tests/{chunk_load_host,choice_list_host,play_restore_host,mixer_stereo_host}.cpp`).
  2. `feat(shell-mpc): expose osc4 via host-index tail and replace Sub in native contracts`.
- **Targeted test:** `choice_list_host`, `chunk_load_host`, `play_restore_host`, `mixer_stereo_host`.
- **Done when:** All 4 shell host tests pass; host indices `0..4069` (including `qBase() == 2703`, `nativeUiBase() == 2719`, `kChoiceListOpen == 3903`) are unchanged; loading a v6 chunk restores `osc4.*` and keeps the restore window intact across replayed `sub.*` writes.
- **Must not touch:** `core/`, `shell-mpc/overlay/`, `skin/`.

#### WP-6: Overlay Pages & Displays (`Osc D`, Play, Mixer, Mod, Voice)
- **Goal:** Remove `PanelSlot::Sub*`, `kSubFull`, `OscDisplay::fillSub()`, `Instance::Sub`, `playosc::kSub`; wire Osc D as the 4th full oscillator across `osc_*`, `play_*`, `mixer_ui.h`, `mod_ui.h`, `ui_bind.h` (excluding dead `sub.*` from `DestIndex`), `voice_ui.h`, and `overlay_layout.*` / `backgrounds_manifest.h`.
- **Files:** As listed in §6.2 for WP-6.
- **Commits (2):**
  1. `test(overlay): update mixer, views, and page-detector tests for Osc D` (`shell-mpc/overlay/tests/{mixer_binding_host,views_host,page_detector_host}.cpp`).
  2. `feat(overlay): replace Sub UI paths with Osc D across Osc, Play, Mixer, Mod, and Voice`.
- **Targeted test:** `mixer_binding_host`, `views_host`, `page_detector_host` (run in integration per `shell-mpc/ui/AGENTS.md:36-38` if UI rewrite rule applies, or targeted build once WP-5 merges).
- **Done when:** Zero references to `PanelSlot::Sub*`, `Instance::Sub`, `playosc::kSub`, or `fillSub` remain in `shell-mpc/overlay/`; Osc D display, Q groups, Mixer strip 3, Mod destination groups, and Voice target D pass host tests.
- **Must not touch:** `core/`, `shell-mpc/synthyboy_mpc.cpp`, `skin/`.

#### WP-7: Native Skin, Component Artwork & Validator
- **Goal:** Edit `skin/TUI.json`, `skin/defs_osc.json`, `skin/defs_play.json`, `skin/defs_voice.json` directly (no generator) for `"Osc D"` tab, widened `oscHeaderAbc`/`oscNativeAbcSettings`, deleted Sub definitions (`oscHeaderSub`, `playSubWaveTitled`, `playSubLevel56`, etc.), Play 4th compact osc panel, Mixer A..D strips, Mod `Parameter 2938` `replacementStrings`, and Voice `"Osc D"` button (`components/native/button/` artwork); format with `python3 scripts/skin-format.py`; update `scripts/validate_synthyboy_skin.py`, `scripts/screen-catalog.json`, and `scripts/xl-ui-test/*`.
- **Files:** As listed in §6.2 for WP-7.
- **Commits (1):** `feat(skin): replace Sub tab and Sub-only definitions with Osc D` (validated directly by `validate_synthyboy_skin.py`; no C++ build).
- **Targeted test:** `python3 scripts/skin-format.py` (prints `rewritten`) and `SYNTHYBOY_SKIN_ACCEPT_CHANGES=1 python3 scripts/validate_synthyboy_skin.py` (`0 errors, 0 warnings`).
- **Done when:** Skin validator passes with 0 errors and 0 warnings (including `check_alias_rules`, `find_label_covers`, `check_parameter_handles`, `check_display_bindings`, and choice-list pairing against WP-5's `kSlotHandles`), and `oscScreen` expanded node count is strictly lower than before.
- **Must not touch:** `skin/Q-Links.json`, `core/`, `shell-mpc/`.

#### WP-8: Factory Presets, `.xpl` Presets & Documentation
- **Goal:** Convert the 14 factory `.sbpreset` files (§5.1) to v7, run the 184-preset before/after audio parity check (§5.2), update the 14 `.xpl` files in `content/mpc-presets/`, regenerate `docs/params.json` (`synthyboy_paramdump`), hand-update `docs/PARAMETERS.md`, EN/HU user guides, and `docs/ui-components/screens/{osc,play,mixer}.md`.
- **Files:** As listed in §6.2 for WP-8.
- **Commits (2):**
  1. `content(presets): migrate 14 factory Sub presets and .xpl files to Osc D (state v7)`.
  2. `docs: update params.json, PARAMETERS.md, user guides, and screen docs for Osc D`.
- **Targeted test:** `synthyboy_preset_render` before/after comparison (§5.2) + `python3 -m unittest scripts/tests/test_docs_release.py`.
- **Done when:** All 170 non-Sub presets are bit-identical, all 14 Sub presets match within `<= 0.01 dB` (including Macro-modulated level sweeps), all 184 `.xpl` files are valid, and `test_docs_release.py` passes.
- **Must not touch:** `core/`, `shell-mpc/`, `skin/`, `docs/screens/old/`.

---

## 7. Integration and Measurement

> superseded by 7a

### 7.1 Single Integration Build and Offline Gates

Merge `WP-1`..`WP-8` into the integration branch and run the full offline suite **once** through `bash /Users/szabi/Documents/Projects/Safian/.hw-local/tools/buildslot.sh <cmd>` (`-j4`, `shell-mpc/ui/AGENTS.md:38`):
1. **Mac host build & unit suite:** `ctest -j4` covering `synthyboy_test_state_v7`, `synthyboy_test_new_keys`, `synthyboy_test_params`, `synthyboy_test_caps`, `synthyboy_test_wavetable_catalogue`, `synthyboy_test_own_voice`, `synthyboy_test_own_displays`, `synthyboy_test_own_sub_table`, `synthyboy_test_own_wt_osc_savings`, `synthyboy_test_serum_import`, and `scripts/tests/test_docs_release.py`.
2. **MPC shell & overlay suite:** `shell-mpc/accept.sh` plus `choice_list_host`, `chunk_load_host`, `play_restore_host`, `mixer_stereo_host`, `mixer_binding_host`, `views_host`, and `page_detector_host`.
3. **Skin validation:** `SYNTHYBOY_SKIN_ACCEPT_CHANGES=1 python3 scripts/validate_synthyboy_skin.py` (`0 errors, 0 warnings`; schema, alias rules, label-overlap check, parameter bounds, display bindings, choice-list pairings).
4. **Vector-path correctness (`docs/dsp-knowledge/vector-paths.md:3,39-44`):**
   - Run `synthyboy_test_own_wt_osc_savings` under qemu-user for **ARMv7** (FTZ) and **AArch64** (default + FTZ).
   - Inspect ARMv7 and AArch64 Release object files with `objdump -d`: confirm `0` fused multiply-add instructions and `0` reciprocal estimates on ARMv7, and no new fused ops in `WtOsc::renderSimpleLanes` on AArch64.
5. **184-preset audio gate:** verify WP-8's pre-removal Sub vs post-removal Osc D render diff (`170` bit-identical hashes, `14` Sub presets `<= 0.01 dB` + Macro-sweep check).

### 7.2 Device Checks (Key 61 First, XL on Owner Request)

Build **only** for the device under test (`AGENTS.md:24`):
- **Key 61 (`armv7`):** `scripts/build-k61.sh --release` (builds, archives under `/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-builds/`, installs on Key 61).
- **Functional checklist on Key 61:**
  1. **Saved v6 `.xpj` project reload:** open an existing project that used Sub (`Pink Noise Sub` / `Subterranean Duo`). Confirm audio matches, Q-Link knobs `1..16` still drive the active screen (`2703..2718` snapshot intact), no stale Sub writes disarm the restore window, and re-saving writes a valid v7 chunk.
  2. **Osc D tab:** verify `TYPE`, `SOURCE` (including Basic -> `"Sub"`), `BROWSE`, `ROUTE`, `POWER` ON/OFF (disabled controls visibly dimmed and read-only, `AGENTS.md:23`), `WARP 1/2` two-level lists (`"from Osc 3"` on Osc D; `"from Osc 4"` on Osc A..C), `MORE` / Detail pages, and overlay-off -> overlay-return recovery.
  3. **Play, Mixer, Mod, Voice:** verify Play Osc selector (`Osc A..D, Noise`) + Route on Osc D; Mixer 10 strips (`A, B, C, D, Noise, F1, F2, Bus 1, Bus 2, Master`) meters/solo/mute/destination lists; Mod destination groups (`OSC D`, `NOISE`) and `Oscillator D` source; Voice Control `OSC D` target toggle.
  4. **Screen captures:** use the `mpc-screen-photo` skill to capture `docs/screens/oscd.jpg` and refresh `docs/screens/{play,mixer,voice,mod}.jpg` (host + overlay composited; never touch `docs/screens/old/`).
  5. **Skin baseline:** once the owner approves the skin on Key 61, run `scripts/skin-baseline-update.py` (`scripts/validate_synthyboy_skin.py:172`).
- **MPC XL (`aarch64`):** leave the XL on its accepted package (`AGENTS.md:25`) until the owner requests XL verification; then run `scripts/build-xl.sh --release` and repeat checks 1–3 plus 16-knob OLED parameter-name checks.

### 7.3 Measurements to Repeat on Key 61

Follow `docs/dsp-knowledge/measurement.md:9-16,33` (interleaved A/B/A, 5 runs per variant, core 3 isolated, performance governor 1608 MHz, device quiet, log start/end thermal zones, abort/cool at `85 C` on Key 61 / `75 C` on XL):
1. **Simple-state fast path & heavy patch (`synthyboy_bench`, tier `low`, 44.1 kHz, block 128, 10 s, `--sections`):**
   - Compare `heavy4sub` (with `renderSimple` on vs off) and isolated 8-voice plain Osc D (`"Sub"` table, `U = 1`, no warp) against the pre-removal Sub baseline (`0.083 ms` vs `0.095 ms`, `measurement.md:90`) to confirm whether `renderSimple` closes the `+0.012 ms` gap.
   - Compare `heavy4` (`4 x 7` unison) mean, p99, and worst block time against the prototype numbers (`3.024 ms`, `+2.6 %`, `measurement.md:96`).
2. **Note-on burst (`run-noteon-burst.sh`, `synthyboy_tier_bench` armv7 static, core 3, config `low`, 3–5 runs):**
   - Measure worst-block and p99 on migrated Sub presets (especially `lorenz_garden`, `bend_formant_growl`, `subterranean_duo`) to confirm no note-on spike regression.
3. **Osc tab-switch latency (3 samples on Key 61, same method as `.hw-local/mpc-perf/key61-osc-pattern-20261128/`):**
   - Measure arrival time entering `Osc A` and `Osc D` after removing `oscHeaderSub` + Sub settings from `oscScreen`.
4. **Evidence & knowledge update (`AGENTS.md:25,30`):** archive raw logs, package hashes, and sampling notes under `.hw-local/mpc-perf/key61-osc-d-<date>/`, and update `docs/dsp-knowledge/measurement.md` (and `vector-paths.md` for `renderSimpleLanes`) in the same commit.

### 7.4 Rollback Point

- **Hardware rollback:** confirm the last accepted Key 61 and XL packages are archived in `/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-builds/` (including `develop-b6657f20-armv7` and fallback `old-ui-3bb27424`, `AGENTS.md:55-57`, `TODO.md:6`) before installing the Osc D build. Roll back any device in one step with `scripts/k61-install.sh <saved-folder>` or `scripts/xl-install.sh <saved-folder>`.
- **Repository rollback:** record the pre-integration `develop` SHA before merging WP-1..WP-8. Existing v6 `.xpj` projects remain readable by both the rolled-back build and the v7 build because host indices `0..4069` and legacy `sub.*` keys stay intact; only new v7 projects that actively use `osc4.*` depend on the v7 build to hear Osc D.

---

## 7a. Owner decisions of 2026-11-29 (they override sections 4 to 8 where those differ)

- **No backward compatibility** (AGENTS.md "No backward compatibility"): no runtime migration of earlier saved states, no forwarding of old automation. The factory presets that use the Sub and the test project are converted once. The `sub.*` host indices stay in place and inert only because the skin addresses parameters by number.
- **Decision 2 (Sub Mono):** the "lowest note only" switch stays, as a control of the Sub oscillator TYPE: when an oscillator's type is Sub, one of the controls that the Sub type disables anyway becomes the MONO switch (owner: "sub nézetben az egyik UI átalakul mono kapcsolóvá, úgyis kikapcsolunk egy tonnát ott"). One On/Off parameter per oscillator (`osc1..4.lowest_only`), effective only for the Sub type. Proposed place: the UNISON block (unison has no use for the Sub type); the owner confirms the place when the Sub type layout is shown.
- **Decision 3:** A (the existing Voice Control parameter becomes the Osc D switch).
- **Decision 4:** A (the old Sub parameters are inert).
- **Decision 6:** A (order Osc A, B, C, D, Noise everywhere), without a load-time remap of saved selections.
- **Decision 5:** A (Mask / Vocode stay on two sources; the warp list does not change).

## 7b. Measured before the shell work: the 4096 boundary (2026-11-29)

Pre-start check 9.2-1 is answered (`docs/dsp-knowledge/skin-host-behaviour.md`, "The skin's `Parameter N` handle stops at 4096"): the host accepts more than 4096 parameters, but the skin cannot bind a host index of 4096 or above, and only 12 indices are free below it. WP-5 therefore changes: the `osc4.*` engine block goes to the tail (4084 and above, crossing 4096) ONLY for parameters the skin never binds; everything the skin binds for Osc D must come through handles below 4096: the shared oscillator slot bank the Osc A / B / C tabs already use (the plugin retargets it to the shown oscillator), and for the direct bindings elsewhere (Mixer strip, Play, Voice Control) either the inert `sub.*` positions reused for the matching `osc4.*` parameter or freed native handles. The WP-5 worker lists every direct skin binding Osc D needs and proves each index is below 4096; the validator rejects `Parameter N` with N >= 4096.

## 8. Open Decisions for the Owner

> superseded by 7a

Answer each item with its number and letter (e.g. `1A, 2A, 3A, 4A, 5A, 6A`).

1. **3.01 dB level parity in `sub.* -> osc4.*` migration** (`core/tests/test_own_sub_table.cpp:60-125`):
   - **A (Recommended):** Set `osc4.unison.spread = 0 %` (`osc4.unison.voices = 1`, `osc4.unison.law = 0`), keep `osc4.level = sub.level` unchanged. Exact `0.0000 dB` parity over `0..100 %` and exact modulation depth for all 14 factory `sub.level` routes (no clipping on `subterranean_duo.sbpreset` at `70 % + 30 %`); raising unison voices later on a migrated preset starts at `0 %` stereo spread until adjusted.
   - **B:** Keep `osc4.unison.spread = 100 %` and scale `osc4.level` and `sub.level` mod amounts by `sqrt(2)`. Unison spread starts wide, but levels above `70.7 %` clip (distorting `subterranean_duo`'s macro range) and modulated level curves lose headroom.

2. **Fate of `sub.mono` (lowest-note mono gate, `core/engine-own/voice/voice.cpp:1537-1540`):**
   - **A (Recommended):** Append `osc1.lowest_only .. osc4.lowest_only` (4 non-modulatable On/Off keys, default Off) and migrate `sub.mono -> osc4.lowest_only`. Preserves 100 % of `sub.mono` behaviour in user patches and gives every oscillator lowest-note mono gating in chords; adds 4 parameters and 1 toggle on Osc MORE/Options.
   - **B:** Retire `sub.mono` (ignore on v6->v7 migration and remove `OwnEngine::updateLowestNote` / `globals.lowestNote`). Zero new parameters (`0` of 184 factory presets and `0` Serum rules use it), but any user patch with `sub.mono = 1` plays Osc D polyphonically.

3. **Key handling for `voicectl.osc.sub` (position `2124`, `core/src/param_table.cpp:990`):**
   - **A (Recommended):** Reuse position `2124` (keep key `"voicectl.osc.sub"` per `params.h:60` never-rename rule, change display name to `"Voice Control Applies to Osc D"`, wire to `vc.mask[3]`). Zero new parameter, zero migration, `skin/defs_voice.json` keeps `Parameter 2124`, and old Voice Control automation stays intact; JSON state still spells the key `"voicectl.osc.sub"`.
   - **B:** Leave `voicectl.osc.sub` inert at `2124`, append `"voicectl.osc.d"` in the host tail (`>= 4070`), and migrate in `migrateV6ToV7`. Cleaner v7 JSON key name, at the cost of 1 extra parameter and skin rebinding.

4. **Legacy `.xpj` DAW automation lanes on dead `sub.*` host indices (`1558..1568`, `1596`, `2051..2052`):**
   - **A (Recommended):** Keep `sub.*` host indices strictly inert (no-op echoes in `pluginSetParameter`, never closing the restore window). Simplest and safest against host write-back clobbering v7 edits; direct DAW automation lanes on `sub.*` indices stop affecting sound (Q-Link automation on `2703..2718` still works).
   - **B:** Forward post-restore-window host writes on `sub.*` indices to `osc4.*` (with unit/scale conversion). Keeps legacy direct `sub.*` DAW automation alive, but creates two host indices mutating the same Osc D state.

5. **Spectral warp `Mask / Vocode` from the 3rd other oscillator (`Z`):**
   - **A (Recommended):** Keep `kNumWarpTypes = 99` (`0..98`): all 6 time-domain cross-mod families (`FM Thru-Zero / Exp / Linear`, `PD`, `AM`, `RM`, indices `53, 57, 61, 65, 69, 73`) support all 3 other oscillators (`X, Y, Z`), while Spectral `Mask/Vocode` (`93, 94, 96, 97`) keep `X, Y`. Zero change to `kNumWarpTypes`, `warp_choice_groups.h`, or `golden_v2.h:75`.
   - **B:** Append `"Mask from " Z` (`99`) and `"Vocode from " Z` (`100`) (`kNumWarpTypes = 101`). Full 3-of-3 parity for Spectral warps, requiring updates to `warp_choice_groups.h` and `golden_v2.h:75`.

6. **Osc D position in Play Osc selector and Mixer strips:**
   - **A (Recommended):** Order **`Osc A, Osc B, Osc C, Osc D, Noise`** everywhere (matching the Osc tab bar and Voice Control). Uniform layout across every screen; requires migrating `"mpcPlayOsc5"` (`1 -> 4`, `2..4 -> 1..3`) on load and shifting Mixer strips `0..3` to `A, B, C, D`.
   - **B:** Keep Osc D in Sub's old slot 0 (`Osc D, Osc A, Osc B, Osc C, Noise`) on Play and Mixer. Smaller diff in `play_osc.h` and `mixer_ui.h`, but Osc D appears left of Osc A on Play/Mixer and right of Osc C on the Osc tab bar.

---

## 9. Risks and Pre-Start Checks

### 9.1 Risks and Detection

| # | Risk | Detection |
|---:|---|---|
| 1 | **Host parameter index shift** breaks saved `.xpj` Q-Link snapshots (`2703..2718`) or `nativeui` skin handles (`2719..4069`) | `static_assert`s in `shell-mpc/native_ui_params.h:168,174,175,210`, `shell-mpc/tests/chunk_load_host.cpp` asserting `qBase() == 2703` and `nativeUiBase() == 2719`, `validate_synthyboy_skin.py`, and Key 61 reload of a saved v6 `.xpj` with Q-Link turns. |
| 2 | **MPC host `numParams > 4096` limit** when `osc4.*` tail brings total VST2 params from `~4070` to `~4213` | Pre-start check 1 below (`mpc-expert` + Key 61 boot/load probe checking `effGetParamName` and Mixer Osc D controls on host indices `4070..4212`). |
| 3 | **Host replay of dead `sub.*` indices (`1558..1568`, `1596`, `2051..2052`)** closes the restore window early (`synthyboy_mpc.cpp:6685-6696`) | `shell-mpc/tests/chunk_load_host.cpp` replaying a v6 parameter dump (`sub.on = 1` at `1558`) after `effSetChunk` and asserting `restoreActive()` stays true and `osc4.*` values stay intact. |
| 4 | **Partial v3..v6 state omitting `sub.destination` (`3`) or `sub.octave` (`-1`)** receives Osc 4 defaults (`0` Filter 1, `0` st) | Dedicated partial-JSON test in `core/tests/test_state_v7.cpp` (`{"format":"synthyboy-state","version":6,"params":{"sub.on":1}}` must produce `osc4.destination == 3`, `osc4.transpose == -12`). |
| 5 | **`content.samples[].osc == 4` collision** between legacy Noise samples (`kNoiseSampleOsc = 4`) and new Osc D samples (`osc = 4`) | `core/tests/test_state_v7.cpp` verifying v6 `osc == 4` migrates to `osc == 5` (Noise) while v7 `osc == 4` loads on Osc D and `osc == 5` loads on Noise. |
| 6 | **Audible drift on the 14 factory Sub presets** (especially the 13 with Macro/LFO routes to `sub.level`) | `synthyboy_preset_render` before/after diff across all 184 presets and 3 tiers (`170` bit-identical hashes, `14` Sub presets `<= 0.01 dB`, residual `<= 1e-5`, plus Macro `50 %`/`100 %` sweep) run before Stage 2 deletes `Voice::sub`. |
| 7 | **`WtOsc::renderSimple` diverges from scalar reference** or introduces fused ops / estimate instructions on ARMv7 or AArch64 | `synthyboy_test_own_wt_osc_savings` on Mac + ARMv7 qemu-user (FTZ) + AArch64 qemu-user (default + FTZ), plus `objdump -d` Release check (`docs/dsp-knowledge/vector-paths.md:39-44`). |
| 8 | **Simple-state fast path fails to recover `+0.012 ms` on Cortex-A17** or increases note-on burst worst block | Interleaved 5-run A/B/A benchmark on Key 61 core 3 (`heavy`, `heavy4`, `heavy4sub`, isolated 8-voice plain Osc D) and `run-noteon-burst.sh` (`docs/dsp-knowledge/measurement.md:9-22`). |
| 9 | **Skin edit freezes project load or blocks touch on Osc D / Play / Mixer** (`docs/dsp-knowledge/skin-host-behaviour.md:23-25,88-105`) | `python3 scripts/skin-format.py` (`rewritten`), `validate_synthyboy_skin.py` (`0 errors, 0 warnings`, `check_alias_rules`, `find_label_covers`), key-by-key diff against `scripts/skin-baseline/TUI.keys.json`, and Key 61 install before XL. |
| 10 | **Missed `< 3` oscillator guards or `missingBits` bit-4 collision** leaves Osc D silent or broken for file-backed oscillator types | `git grep -n 'o < 3\|oscIndex < 3\|oscIdx < 3\|osc > 3' core/` (zero hits in production code) + `core/tests/test_own_voice.cpp` testing Sample/Granular/Spectral/Multisample, user wavetable, remap, missing-content mask, and `OscCycle` on Osc 4 with Noise sample active. |

### 9.2 To Verify Before Starting Implementation

1. **MPC host VST2 parameter ceiling (`> 4096`):** Current `effect->numParams` is `~4070`; adding `143` `osc4.*` tail indices raises it to `~4213` (above `4096`). Run `mpc-expert` on `/usr/bin/MPC` VST2 parameter table bounds (and, if undocumented, one minimal Key 61 probe with `numParams = 4250`) before fixing `kAppendedEngineHostBase` in WP-5.
2. **`IEngine::missingMask()` bit layout:** Run `git grep -n 'missingMask\|missingContent' core/ shell-mpc/` to verify every reader of `missingBits` before allocating bit `3` to Osc D and shifting Noise to bit `4` in WP-2 / WP-6.
3. **Baseline Osc `MORE` / `Targets` state on Key 61 (`TODO.md:210,215`):** Check whether the open Osc `MORE` and `Targets` skin issues on `develop` are already resolved before WP-7 edits `skin/defs_osc.json`, so Osc D does not inherit or obscure unrelated defects.
