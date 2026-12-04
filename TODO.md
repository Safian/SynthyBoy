# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van); egy tétel egy sor: mi a hiba, hol látszik, mi a kész feltétele. Minden tétel (ticket) egy `T-NNN` számot kap, és egy **batch**-be (`B..`) tartozik: egy batch egy munkamenetben, egy workerrel (vagy egy eszközös körben) elvégezhető tételek csoportja, közös fájlokkal. `[OWNER]` = a tulajdonos döntése kell, mielőtt valaki nekiáll; `[DEVICE]` = csak eszközös ellenőrzés maradt (Key 61 / XL), a device batch-eket egy eszközmenetben futtatjuk. A számok állandók: új tétel a következő szabad számot kapja, törölt szám nem kerül újra kiosztásra. Az eszközön megnézendő tételek egy szakaszban állnak, képernyőnként; mindegyik alatt egy `megjegyzés:` sor van, oda írja az owner, mi történt a teszten (a megjegyzésből lesz a javítás vagy a törlés).

## Kiadás-kritikus (első 10)

1. **Keep `shell-mpc/accept.sh` green before every release candidate**: passes end-to-end (`ACCEPT OK`, 2026-12-04, including `stub_host`, TSan, ASan, `views_host`, `mixer_binding_host`, and updated param checks).
2. **Verify remaining `armv7` Key 61 runtime checks**: `Osc D` (`oscd`) passed the Key 61 16-view sweep and `Play ENV` one-dot fix (`23a77ac30`) verified clean on Key 61 (2026-12-04); remaining on `armv7`: redesigned `Osc` screen follow-ups (`T-026`) and Key 61 `PRESET` double-tap hang check.
3. **Resolve accidental shared-checkout commits & `7b5a79da` XL load SEGV question**: Owner must keep or revert `program_list.h`/`state.cpp` changes swept into `335abd47b` & `37d41f579`, confirm XL `effSetChunk` SEGV is dead, and verify `mixerDestination56LabelStyle` (`e8a6d1219`, ) loads without freezing on Key 61 and XL.
4. **Overlay curve sleep/wake disappearance & startup lag**: `T-125` closed with real standby wake verified on BOTH MPC XL (`160 ms` tap-to-plane46, `m-093`) and Key 61 (`50 ms` backlight wake + intact overlay, `m-095`).
5. **Complete List UI v2 & cross-screen host-popup verification**: the duplicated list drivers `NativeListCells`, `choicelist::Session` and `native_play_list.h` are gone from the tree (grep 2026-12-04); `T-079` immediate apply & `Mod -> SELECT TARGET` empty-rows fix (`42b4c877`) verified on device; remaining: 0th pick/titles/wheel (`T-076`, `T-200`, `T-206`).
6. **Build official RC zips (`armv7` + `aarch64`), SHA-256 checksums, & clean ZIP installs**: Official `--release` RC zips rebuilt at `1f71d945` (`.hw-local/mpc-builds/rc-release-1f71d945/`, SHA-256 + `tested.json`, deployed & verified on Key 61 `885 MB RSS` & XL `417 MB RSS`, `T-171` & `T-195` closed, `m-091`); subsequent UI/skin fixes on `develop` (`9ea419f4` `ng/kbd` marker-strip & PZ SVF `[ ]` button + 8 px padding, `fde2b628` `lfoNativeFullEditor` opaque bg + `UNDO` dev log, `7547fc1d` + `c446ecda` app-wide UI-kit numeric box cleanup / 0 numeric dropdowns) ready for next `--release` RC rebuild; remaining: host-UI error indication if overlay fails.
7. **Resolve Key 61 preset/CPU outliers**: `-ffp-contract=off` is set on every audio library target under `core/` (grep 2026-12-04); remaining: close Key 61 vs offline preset level errors, finish the remaining 147 preset auditions, and run multi-track Key 61 CPU/RAM soak.
8. **Tame Key 61 `audioMasterUpdateDisplay` stalls, stale-page leaks & build `37 > 32` error output**: Reduce multi-second `audioMasterUpdateDisplay` host freezes (`7.4–11.2 s` ), decide 32- vs 37-tab handling (/`build-mpc.sh:346-354`), finish `Mod` `suspendNative` and LFO/Filter node reductions so Key 61 tab switches don't lag or flash wrong tabs.
9. **Batch-verify redesigned production screens & fix leftover skin bugs**: Verify `FX` (`11014b943`/`4ce4710f4`), `Env 1–6` (`5cfb07b38`), `Filter 1/2` (`f3645085e`), `Master/Voice`, `Mixer` stereo meters, `Macros`, `Mod`, and `Play` Phase 2 on both units; clean `LFO SMOOTH` label and `Macros` top content (no `Sub`-named definition is left in `skin/defs_play.json` and no `FilterExpand` in `skin/`, grep 2026-12-04).
10. **Public documentation, legal/naming hygiene & screenshot sync**: Finish `T-092` (virgin public repo export, dev-clutter exclusion, `main` branch protection); `docs/screens/*.jpg` refreshed from XL (`env`, `osc_d`, `lfo`, `master`, `filter`, `voice`, `fx`, `fx_splitter_lmh` 2026-12-04; `README`/`usermanual` clean `ee35c2e6`).

## Eszközön megnézendők (az owner végigjárja; a megjegyzés a tétel alá kerül)

### Listák (minden képernyő)

- [ ] T-206 [DEVICE] Device check of list v2 (code merged; `9d9fa2e8` + `8aae7437e` verified 2026-12-02 on BOTH XL and Key 61: `Mod` row 0 `SELECT SOURCE` opens populated + `NONE` clears & closes; Key 61: FX Distortion, LFO 1 `WAVEFORM` + `MODE`, RND 1 `STYLE` open/apply/close; `fa67fe74` `nativeFilterRetireDue` + `a92640d2` fixed `Filter 1 MODEL` empty rows and verified on BOTH XL (`PZ SVF`) and Key 61 (`Analog`) with populated rows, apply & close; 2026-12-04 verified on BOTH XL and Key 61: `Play OSCILLATOR` list + 120 ms double-tap 250 ms opening guard stays open + XL `Osc A SOURCE` 3-level popup; open: Env/Macro/40 slots generic title check). Done = verified on both devices.
  - megjegyzés: 
- [ ] T-200 Complete Key 61 + XL remaining `nativeListOverlay` checks (2026-12-04: `Mod -> SELECT TARGET` empty-rows fix `42b4c877` verified populated + paging on BOTH XL and Key 61; remaining: wheel/Enter, open time, 0th pick, LFO/RND/FX/Mixer/Master/Tuning/Voice lists).
  - megjegyzés: 

### Play

- [ ] T-058 [DEVICE] Verify compact Play LFO `RETRIG` (`sync_type`) physical Q4 knob on XL & Key 61 (`PlayLfoRetrig` `openList` + `lfoList` fix merged `6512f90c`; XL `7d41bf82`: `RETRIG` renders cleanly, `LFO RETRIG` list opens with 6 rows, `Free-run` applies & closes; Key 61 `8aae7437e`: `SHAPE` + `RETRIG` render cleanly and `mtouch tap 1163 570` opens `LFO RETRIG` with 6 rows). Done = physical Q4 drives it on both devices.
  - megjegyzés: 
- [ ] T-158 Verify Play `SMOOTH` toggle & time dial (`a42bb96e4`, `skin/defs_play.json:2981`) on MPC (XL ON blue <-> OFF grey toggle + OFF drag write protection `5.0` verified 2026-12-04; remaining: LFO switch & preset recall).
  - megjegyzés: 
- [ ] T-159 Run Play Phase 2 hardware acceptance on Key 61 (+ XL on approval): full `(1)-(7)` matrix covering final `Play Osc Select`, `ROUTE`, 40/56 px hitboxes, `HZ|BPM|KEY` (XL `HZ -> BPM` verified 2026-12-04), `SMOOTH`, `SOURCE` truncation, Q-frame/marker, and XL screenshot update.
  - megjegyzés: 
- [ ] T-163 Verify Play `ENV` & `LFO/RND` module selectors (`nativeListOverlay`), `LFO 10 -> RND 4 -> LFO 10`, `HZ/BPM/KEY` Q10, open-menu preset change & OFF navigation (2026-12-04 verified clean on BOTH XL [`Env 1 -> Env 2`, `LFO 1 -> RND 4 -> LFO 10`] and Key 61 [`Env 1 -> Env 2`]; remaining: Q10, open-menu preset change & OFF nav).
  - megjegyzés: 
- [ ] T-164 Photograph & verify `qlinkBoundsData: []` Play Q9 turn on Key 61 + XL produces no stray host badge or frame overlap.
  - megjegyzés: 

### Osc

- [ ] T-017 Device check: Q2 SOURCE steps the files on Sample/Granular/Spectral/Multisample (code in, `views_host` covers it); Wavetable/Sub unchanged. Done = verified on Key 61 and XL.
  - megjegyzés: 
- [ ] T-025 Finish `Osc D` / `Sub` type follow-ups (`osc_layout_host`, `views_host`, `mixer_binding_host` all PASS; Key 61 `armv7` `oscd` verified in 16-view sweep; XL Mixer `D` strip & `Mod -> SELECT SOURCE -> SOUND > Oscillator D` verified 2026-12-04; `4e-5` / ~`-88 dB` preset match diff & Sub->WT `FRAME`/disabled readouts accepted by owner 2026-12-04): remaining: check `SELECT TARGET` page 2 & LFO D list on device.
  - megjegyzés: 
- [ ] T-026 Osc screen device follow-ups (Key 61 `Osc A` & `Noise` live composites verified clean 2026-12-04): remaining: check `LOAD SAMPLE`/`LOAD INSTRUMENT` text (now 22), granular centering, `_disabled.png`, square panel look and compact Sub parity on Key 61; `docs/screens` refreshed.
  - megjegyzés: 
- [ ] T-134 Verify standalone empty oscillator native `LOAD` button on XL/Key 61: picker opens, no spurious write, display updates on load.
  - megjegyzés: 
- [ ] T-135 Verify unified `SOURCE` dropdown 3-level popup leaf-only write & Sub/files on device (XL `Play Osc A` & `Osc A..D` unified `SOURCE` box verified clean 2026-12-03).
  - megjegyzés: 
- [ ] T-128 [DEVICE] The 256-frame factory wavetables ship in every current build (no separate install needed any more): verify on the XL (and later the Key 61) the tables the wavetable-lab scored as jumpy (frame-to-frame jumps), by ear and with the probes; fix or re-score what jumps. Done = the jumpy-scored tables are checked on a device and listed in the report.
  - megjegyzés: 
- [ ] T-077 [DEVICE] Verify `LOAD A/B/C` 5 px overlap (`defs_osc.json:8123`; all 3 `COVER_ALLOWLIST` entries eliminated `1aa91508`).
  - megjegyzés: 
- [ ] T-132 Check XL/Key 61 `Osc C` function key occasionally showing `"OSC B"` (`tabName` is `"Osc C"` in `skin/TUI.json`; diagnose switch-lag symptom alongside ).
  - megjegyzés: 

### Filter

- [ ] T-144 Verify PZ SVF editor on XL (`9ea419f4` fixed plain `Parameter 2838` + `1208 72 56 56` 8 px right padding + `pzOpen_` cutout; XL live test 2026-12-04: `[ ]` opens full PZ curve editor, adding & dragging points updates the curve; BUG to check with `DEV_LOG=ON`: `PZ SVF -> BACK -> MODEL` opened an empty `MODEL` list once; remaining: `F2`, delete, `APPLY`, reload, OFF closure).
  - megjegyzés: 
- [ ] T-145 Verify Filter tab on hardware (`F1|F2|NOTE|VELO`, Formant/Comb, `OUT`, Q-Links, project reload, curve edit audio, `LEGATO+GLIDE`, `TARGETS -> ADD TARGET`, live x marker).
  - megjegyzés: 

### Env / LFO

- [ ] T-139 XL check of LFO Editor UI & modulation (`74535e39` `SHAPES` 0.0% overlay fix, `fde2b628` `lfoNativeFullEditor` opaque bg, `7547fc1d` + `c446ecda` UI-kit numeric boxes / 0 numeric dropdowns app-wide & header action bg cleanup, `20e0a4f1` type->UI-kit rule in `components/AGENTS.md`): remaining: inspect cleaned LFO Editor on XL, optional header declutter (13 buttons -> TOOL dropdown), concurrent `CYCLE/LOOP LINK` by ear (`4bb84e82`), `TARGETS`, Q-Link.
  - megjegyzés: 
- [ ] T-140 Verify LFO tab on hardware (XL `LFO 1` `HOST` in `TIMING` & sub-tabs verified 2026-12-03; Key 61 `LFO 1` live composite & zoom-button/curve layout verified clean 2026-12-04): remaining: Q-Links following selection, Play sync, reload state, `EDIT` active only on `DRAWN`.
  - megjegyzés: 

### Mod / Macros

- [ ] T-154 Verify 8 Macro cards fixed banks (`1–4` / `5–8`) & per-card targets navigation on hardware (8 Macro cards verified clean on BOTH XL and Key 61 + XL per-card `CUTOFF` targets nav 2026-12-03/04; remaining: physical fixed Q-Link banks 1–4 / 5–8).
  - megjegyzés: 
- [ ] T-156 Verify shared long-press `TARGETS` & control modulations editor on XL (2026-12-04 fixed empty target rows visibility in `skin/defs_common.json` `nativeModulationRoute`/`Route 1..6` via `RangedEnabling/1/2/3/Parameter 3482..3487` and verified live on XL: `MACRO 8` `0 TARGETS` shows 0 empty rows, `ENV 2` `1 TARGET` shows exact 1 row; remaining: 6+ row paging, `ADD`, `X`, Q-Link, zero stale writes).
  - megjegyzés: 
- [ ] T-052 Device check of the Mod live modulation dot (XL layout verified clean 2026-12-03; remaining: Key 61 check + benchmark of the 7 extra reported handles in `measurements.csv`).
  - megjegyzés: 

### FX

- [ ] T-127 FX screen Key 61 & Splitter check (XL `FX` layout, `docs/screens/fx.jpg` & Splitter L/M/H `docs/screens/fx_splitter_lmh.jpg` verified clean 2026-12-03/04; Key 61 `Distortion`, `Chorus`, `Compressor` & `EQ` live displays + `1f71d945` Compressor `MAIN`/`BANDS` sub-tab non-overlap fix verified live 2026-12-04): remaining: Flanger–Convolve displays.
  - megjegyzés: 

### Master / Voice / presetek

- [ ] T-036 [DEVICE] Complete Voice XL+Key 61 acceptance (`STEP` list, `6x8` grid drag, `ActiveText`, `Percent/Rate`, Q-bank/focus, presets, LFO/Noise-detune); regression tests (`all6ENV` release/beats, `random4` independence/steal, seed/steal/reset bit parity) added & passing in `core/tests/test_own_voice.cpp` (`53a28bd5`).
  - megjegyzés: 
- [ ] T-148 Verify Master `KEY` mode muted start, live-vs-sequencer split during playback, and full XL hardware pass.
  - megjegyzés: 
- [ ] T-150 Complete hardware auditioning of the remaining 147 factory presets (`docs/release/preset-todo.md:7`) and apply octave/level sign-offs.
  - megjegyzés: 

### Host, gombok, Q-Linkek, szövegbevitel

- [ ] T-030 [DEVICE] Verify Unified MPC System Undo on device (`kContentUndoRev` Parameter 4082 + 64-slot `ContentUndoRing` + `audioMasterBeginEdit`/`EndEdit` implemented & host-tested): XL live test 2026-12-04: physical `UNDO` works on knob/dial edits, but finger-placed curve points did NOT undo; `DEV_LOG=ON` tracing (`fde2b628`) is installed on XL; `/tmp/synthyboy-dev.log` read 2026-12-04 13:53 UTC: 978 lines, startup only (last write 04:15), 0 `contentUndoRev` / `notifyContentUndoHost` lines and 1 `Filter Native Action` line, so neither the curve `UNDO` nor the T-144 `BACK -> MODEL` case has been reproduced with tracing yet — reproduce both on the XL (place a curve point, press `UNDO`; `PZ SVF -> BACK -> MODEL`), read the log, then fix finger-drawn curve `UNDO`/`REDO`. The redo-branch bug found by reading is fixed (`shell-mpc/content_undo_ring.h` + `tests/run_content_undo_ring_test.sh`, in `accept.sh`), and UNDO / REDO now restores the drawn curves only instead of the whole content (`shell-mpc/content_undo_curves.h` + `tests/run_content_undo_curves_test.sh`: a sample, wavetable or macro name changed between two curve edits stays); both checked by their tests and one native compile only: arm32/aarch64 compile and `accept.sh` still to run before push; to check on the XL log after the reproduction: whether the open LFO / curve editor reloads its own model after the host sets Parameter 4082 (the engine gets the content, the editor may keep its draft).
  - megjegyzés: 
- [ ] T-173 Verify native keyboard (`ng/kbd`, `native-text-entry.md:7`) on Key 61 and XL (`1f71d945` fixed `Data -> Parameter 3865` remapping + `9ea419f4` shifted bounds to `0 8 1280 620` to keep top 8 px markers clear; XL live test 2026-12-04: `LFO 1 -> [ ] -> SHAPES -> SAVE AS ...` opens cleanly, stays open, typed & saved `test`; remaining: `MACROS` rename, Key 61 check, layers, outside-touch swallow, 40-char tail) and update `mpc-expert`.
  - megjegyzés: 
- [ ] T-178 Verify saved `OFF` modules across XL project reload (grey visuals, stopped anim, no writes under Q/touch, byte-identical chunk, zero dirty `*`).
  - megjegyzés: 
- [ ] T-179 Run two-instance `Macros -> Osc -> Play` transition test on XL confirming 0 stale frames.
  - megjegyzés: 
- [ ] T-184 Final XL 16-knob physical Q-Link console check (OLED names, targets, `LFO SMOOTH` Q4/Q5, no stray numbers).
  - megjegyzés: 
- [ ] T-188 Check physical `VOLUME` Q-Link knob behavior on Key 61 and XL.
  - megjegyzés: 
- [ ] T-192 Test `2–4` simultaneous SynthyBoy tracks on Key 61 (verify multi-track Spectral start spike, 4th-track RAM, and plugin-list scroll crash).
  - megjegyzés: 
- [ ] T-189 Verify XL shared `.xpl` tile open/load, USB mouse hotspot/z-order, and Key 61 USB mouse click/wheel (`OPEN-QUESTIONS.md` A5, A6, A15).
  - megjegyzés: 
- [ ] T-190 Measure physical pad strike velocities (`Full Level` on/off) on XL and `MIDI 72..98` key/pad response on Key 61 (`DEVICE-CHECKLIST.md:74`).
  - megjegyzés: 
- [ ] T-168 Key 61: headers verified clean after `tab y 24 -> 1` move (2026-12-03); remaining: Voice header focus chain, Tuning button 2 texts, and record in `skin-host-behaviour.md`.
  - megjegyzés: 
- [ ] T-170 Confirm right/bottom/top dial label placement on device against `level`/`pan` catalog (`catalog.json:59-88`).
  - megjegyzés: 
- [ ] T-078 Device-test touch swallowing on 104 non-header definitions (`macroCard`, `oscNativeTune`, etc.), then generalize `HEADER_FORMS` check or document exception in `docs/dsp-knowledge/`.
  - megjegyzés: 
- [ ] T-194 Capture final release hero screenshots on Key 61 and XL (`docs/release/`, owner selects).
  - megjegyzés: 

### Fülre: a 2026-12-04-i motorváltozások

- [ ] T-213 [EAR] XL (tier high): the two stage 4x decimator (`ac3de332a`, T-019) on warped oscillators (any Dist / Sync warp, held notes and chords) against the build before; a warped oscillator sounds 1.6 samples later. Done = owner accepts, or the commit is reverted.
  - megjegyzés: 
- [ ] T-214 [EAR] XL (tier high): band limit 2.0 under the 15 Dist / Quantize warps (`c4d6cc4b8`, T-020): less aliasing on average, but single notes of Quantize, Linear Fold, Sine Fold and Sine Shaper measured up to +6.2 dB alias. Done = owner accepts, or the commit is reverted; the same question for Sync / Flip / Mirror / Pulse is T-212.
  - megjegyzés: 
- [ ] T-215 [EAR] Key 61: the 38 presets re-levelled for tier low with the effects on (`045378494`): they sit with the others in level (check `Cosmic Drift Lead`, `Infinite Horizon`, `Hyper Dimension Pad`, `Metal Gong Strike`, `Glass Organ Tones`, `Bode Shifter Drone`, `EMS Squelch Bass`). Done = no preset jumps out; a jump is noted with its name and direction.
  - megjegyzés: 
- [ ] T-216 [EAR] Key 61 + XL: the cutoff smoother on pitch (`f3a069926`, T-022): fast upward filter envelopes and cutoff knob sweeps sound right (no zipper, no slow glide). Done = owner accepts or names the preset where it is wrong.
  - megjegyzés: 
- [ ] T-217 [EAR] Key 61 + XL: the silent FX rack sleeping at every tier (`3f621afa5`, T-047): a long reverb / delay tail is never cut, and the first note after 20 s of silence starts with its effects. Done = owner accepts or names the preset and what was cut.
  - megjegyzés: 

## Eszközmérések (eszköz és mérőeszköz kell; nem szemrevételezés)

- [ ] T-218 Device cost of the engine batches of 2026-12-04 (Key 61 and XL, A/B/A `tier_bench`): T-019 (decimator runs, two stage decimator, Spectral prefetch `SpectralVoice::setPrefetch`, pitch ratios `WtOsc::setPitchRatios`), T-020 (the libm timing report on the XL), T-021 (shared decimation), T-022 (smoother series, level blend), T-047 (idle CPU with the rack asleep), T-051 (mod value memo, Spectral external spectra). Done = one `measurements.csv` row per item and the switches that gain nothing are deleted.
- [ ] T-219 The preset name on the Key 61 shows about 9 s after a program change while the sound changes at once (measured `m-120`, developer log build of branch `t219-preset-change-timing` `cac33745`, still installed on the Key 61; the saved release is `rc-release-1f71d945`): the plugin loads in 5 ms and the next audio block plays the new state, then (1) the plugin waits `kPageSwitchSettleMs` = 2500 ms before `audioMasterUpdateDisplay` (`shell-mpc/synthyboy_mpc.cpp`, `flushProxyNames`: a wait made for page switches, applied to program changes too), (2) the host then re-reads 28692 parameter names / labels / properties in 6.5 s (42 ms of it inside the plugin; T-111). Also: the first load of a preset with a 256-frame content table takes 514 ms inside `effSetProgram` on the host thread (one build + a 3.1 MB `.sbwt` write; later loads hit the cache). Done = the name shows within 1 s of the change on the Key 61 (no settle wait for a program change; ask the `mpc-expert` for a refresh of the program name that does not make the host re-read every parameter), measured again; the timing lines are merged or the branch is deleted.
- [ ] T-126 Key 61 FX CPU budget re-measurement: full 13-module `low` tier + `fx_cost_bench` (`m-082`, `m-085`) and 6 Limit/Phaser/Splitter presets under 35% budget vs `fx=all` (`m-092`, 0 over, `Mid Side Halo` max 88.01%) recorded; remaining: `kCompressor` post-limiter (`fx_budget.cpp`) & synthetic V1–V3 stacks against 35% budget (`docs/dsp-knowledge/fx-budget.md`).
- [ ] T-129 Benchmark `int16` vs `float` wavetable audio CPU (`6705e1e9` vs `4cb7934a`) A/B on XL (and Key 61) and record difference in `docs/dsp-knowledge/`.
- [ ] T-130 Key 61 256-frame wavetable RAM/perf checks: measure (1) `int16` per-voice A/B/A CPU, (2) cold build & `.sbwt` cache load times (and pick `cacheMaxBytes`), (3) host RSS with shared & 3× 256f tables, (4) click-free live table switch by ear.
- [ ] T-136 Listening comparison on Key 61 for 16-note Spectral chord tail notes under `900` vs `1700 us` start budget (`docs/dsp-knowledge/spectral-start.md:43,60`) and record chosen value.
- [ ] T-152 Measure Output stage single-read gain target (`b8fb6a12`) vs prior cost on Key 61.
- [ ] T-055 Measure audio-rate mod-matrix cost on Key 61 (`tier_bench`), then implement audio-rate pitch/cutoff modulation on XL.
- [ ] T-111 Measure and reduce `audioMasterUpdateDisplay` multi-second Key 61 stalls (investigate direct Q-Link binding, skipping name updates, or faster `dispatcher` replies alongside host parameter compaction). Inventory 2026-12-04 (script over `skin/*.json` and `host_param_map.h`): the host sees 4221 parameters (engine 2637 + tail 138, native UI 1396, Play 27, Q 16, others 7); the skin and `Q-Links.json` reference 1254, 2967 are referenced by nothing in the skin: 2584 engine keys (`mod01..64` 1024, `fxi01..16` 448, `osc1..4` 550, `lfo` 170, `env` 96, the effect modules ~290) and 362 native UI handles (33 of them, `kFxBandBase` / `kFxBandMode` 3412..3444, have no use in the code either). `effCanBeAutomated` answers 1 for 2778 of them by index range. [OWNER] decide which engine keys stay host parameters for automation; the rest can leave the host list (the state travels in the chunk). The header comment of `host_param_map.h:7-12` is stale (1395, old bases).
- [ ] T-113 Test `numPrograms = 1` on Key 61 (`synthyboy_mpc.cpp:252`) to determine if host builds two-level grouped `PRESET` list from `.xpl` filenames (`docs/dsp-knowledge/skin-host-behaviour.md:139`).
- [ ] T-169 Probe Mouse Down delivery on transparent-only hit (`native_button_hit.png`) definitions on Key 61 so Header definitions collapse to one per role (`skin-host-behaviour.md`).
- [ ] T-172 Reproduce ~1m50s SynthyBoy load time from Sounds `INSTRUMENTS` grid on Key 61 (`skin-host-behaviour.md:140`) and record cause/limit.
- [ ] T-181 Break down XL post-flip overlay delay (`53.1 ms` -> target `<= 40 ms`) and collect Key 61 `guard-trace` latencies.
- [ ] T-182 Check Key 61 `overlay-status.txt` `markers_read_*` on Track view (plugin view `markers_read_*` recorded 2026-12-03; Track view needs manual exit from plugin editor).
- [ ] T-183 Measure whether host Q-Link touch popup dims underlying page (`HID`/`MIDI` or owner session).
- [ ] T-191 Record Key 61 >0 dBFS (`+7.11 dB`) loopback audio to distinguish hardware converter clipping vs OS limiter and document.
- [ ] T-193 Measure `page_faults` on Key 61 `startbudget` runs to decide whether `mlock` is needed.
- [ ] T-198 Run Key 61 batch preset-load audio continuity & tap-to-first-note latency check (spinlock already removed in `shell-mpc/event_inbox.h:1-73`).
- [ ] T-040 Investigate/fix 6 preset outliers in Key 61 level sweep (Dyno EP, Lo-Fi Rhodes, Utility Width, Vintage Tine, Vocaloid, Lorenz). `Chorus::reset()` deterministic LFO phase test added & passing (`7d787625`, `core/tests/test_own_fx.cpp`); open: re-measure N>=5 shots on Key 61 at HEAD and decide with the owner (chorus phase/sync vs metering).
- [ ] T-041 Resolve shot-to-shot fluctuating presets (Lo-Fi Rhodes 5.2 dB, Spectral Vowel Freeze 3.2, etc.) in leveller or engine while keeping un-limited `-0.55 dBFS` chord margin. Offline cause found (free-running Chorus LFO and per-note RNG of rlfo/Spectral/Granular, `fx_effects.h:270`, `voice.cpp:336`); open: re-measure N>=5 shots on Key 61 at HEAD and decide with the owner (chorus phase/sync vs metering).
- [ ] T-042 Identify and eliminate constant Key 61 level drift vs offline table (`Vowel Table Lead +2.0`, `Frozen Aurora +1.7`, `Vocaloid Lead -2.5 dB`) to within `0.5 dB`. Offline part done (Vocaloid Lead depends on host BPM through delay.sync; others see T-013 level shifts); open: Key 61 measurement at HEAD with fixed 120 BPM.
- [ ] T-043 Identify cause of `Pitch Drop 808` first v64 hit `4.25 dB` vs subsequent `6.09 dB` after load (`master.volume` ramp vs first-hit initialization). Offline part done (Vocaloid Lead depends on host BPM through delay.sync; others see T-013 level shifts); open: Key 61 measurement at HEAD with fixed 120 BPM.

## Kód, dokumentáció, döntések (eszköz nélkül)

- [ ] T-092 Complete pre-public-snapshot release audit (`README.md`/`THIRD_PARTY.md`/`docs/usermanual/` clean `ee35c2e6`, `CONTRIBUTING.md` + `.github/workflows/ci.yml` added `c8e43cd7`, `docs/NAMING.md` exists, font deduplicated to single `shell-mpc/overlay/fonts/TitilliumWeb-SemiBold.ttf` + `OFL.txt` `620b4685`, `THIRD_PARTY.md` `A19` verified, `docs/PARAMETERS.md` & `REPORT-APPLY.md` removed & `schema/` merged into `schemas/`, virgin export script `scripts/export-public-repo.py` added & verified `--dry-run` 2026-12-04: 2314 kept, 29 dev-clutter files excluded): remaining: run export into fresh virgin public repo and set `main` branch protection.
- [ ] T-093 Post-release tasks on owner go-ahead: catalog listing with release shot & tag, Open MPC PR, community post (checklist C3–C8).
- [ ] T-019 Oscillator savings round 2 (`antialiasing.md`): every item is implemented (`MorphScratch` in `2714070f1`), open is the Key 61/XL A/B/A `tier_bench` of each and what it decides; in: the unison increments from one `exp2` per update (`WtOsc::voiceInc`, same bits, no difference on the Mac host m-116; open: Key 61 / XL A/B/A of a 16 voice unison preset with vibrato against `WtOsc::setPitchRatios (false)`, and if neither device gains, delete `voiceInc`'s product path and the switch); in: the Spectral prefetch of the next frame (`spectral-frames.md`, same bits, no difference on the Mac host m-115; open: Key 61 / XL A/B/A of a Spectral preset against `SpectralVoice::setPrefetch (false)`, and if neither device gains, delete the prefetch and its switch); in: the exact 4x decimator in two stages (half band 19 + 64 taps, **changes the output of tiers medium / high / XL**, tier low keeps its bits; m-112, m-113, m-114) with both stages transposed on AArch64 (`WtOsc::pre19Run` / `post64Run`, same bits as the sums per output). Open for it: the owner's ear on a 4x warp preset before / after (the commit stands alone and can be dropped), the XL A/B/A (`tier_bench`, a 4x warp preset, against the commit before and against `WtOsc::setDecimatorRuns (false)`), the fused multiply-add check of the AArch64 Linux object code (`vector-paths.md`), and the owner decision whether the 4x form of the Math economy group (`dot128`, the 128 taps, only in the bench step `low,warp=4x`) moves to the two stages too (done: decided; if yes, `kDecimator4` / `dot128` deleted). (running: fable worker, own worktree) The pitch ratio state costs 512 bytes per voice (`sizeof (Voice)` 30936 -> 31448, pin in `ownv_t044` raised): deleting it with the switch gives them back.
- [ ] T-020 `O5` bandwidth cap & warp aliasing (`wt_osc.h`, `warp.h`): in: the `3.2 * sampleRate` hypothesis measured (m-117) and the 4x table read under a sample domain warp band limited to `2.0 * sampleRate` (`warpBandLimitFactor`, changes the sound of tiers medium / high / XL under the 15 Dist / Quantize warps, m-118); the ADAA / PolyBLEP / PolyBLAMP of the hard warps and Sync were already in. Open: (1) the owner's ear on a Dist warp preset before / after (`--no-aa 16` gives the old read); (2) polynomial forms for the per sample `libm` calls of the exact tiers are NOT in: on the Mac host the polynomial `exp2` / `log2` are 18 % slower than `exp` / `log1p` in the tanh ADAA and the sine of a phase map is under 1 % of the block (m-119, `antialiasing.md`). Done when `synthyboy_test_own_alias_warp_tanh own_alias_warp_libm_against_the_polynomial_forms_timing_report` has run on the XL (the only device with exact math): if the library is the faster one there too, this part is closed; if not, the tanh family (`warp_adaa_tanh.h`), the misc family (`warp_adaa_misc.h`: `log1p`, `atan`, `sin`, `cos`), the phase maps and FM Exp (`warp.h`) get forms with an error at float rounding (not the tier low forms), one commit per family with the alias level, the level of the harmonics and the difference against the library pinned; (3) the library oscillators (`lib_osc.cpp`) keep their own read and the library ADAA at every tier, untouched here.
- [ ] T-212 Band limit 2.0 for the phase warps with jumps at 4x (Sync, Sync Var, Flip, Mirror, Pulse; `warpBandLimitFactor` in `core/engine-own/osc/warp.h` keeps 3.2 for them): measured mean alias level 7.5 to 11.8 dB lower at 2.0 (m-117), but a Sync at 90 % loses up to 10.7 dB of harmonic level at note 108 (fewer harmonics in the table level read), harmonics of the others within 0.45 dB. Owner decision (the sound of high Sync notes against their aliasing). Done: decided; if yes, the function returns 2.0 for them (all five or without the two Syncs), `test_own_alias_warp_band` pins it, `kGoldenTwo` re-recorded and `output_stage_presets` rerun.
- [ ] T-211 Spectral plain phase wrap (item SP13 of the CPU review of 2026-11, `git show 1f606ba0b^:docs/release/CPU-REVIEW-CONTENT.md`; it stood beside the prefetch in the older wording "phase rotation and prefetch" of T-019 and is not in T-019 now): `kernels::wrapPhaseFloat` / `advancePhases` (`core/spectral/src/kernels.cpp`) reproduce the old `fmodf` bit for bit with a three part compensated reduction (33 us per 1025 bins on the A17 by the review); a two part `x - n 2 pi` is cheaper but changes the phases at rounding level, so it is an owner decision. Done: decided; if yes, implemented with the measured difference of renders and the A17 time, if no, this line deleted.
- [ ] T-210 The x86-64 checksums of `own_osc_options_defaults_keep_the_render_bit_identical` (`core/tests/test_own_osc_options.cpp`, the `__x86_64__` branch) are from before the tier-high level blend (`04630c8c3`) and the two stage decimator (`ac3de332a`); the arm64 ones are re-recorded. Done = the test is run on x86-64 Linux without FMA contraction and the five values it prints ("checksums now") are recorded there.
- [ ] T-021 Shared decimation of unison voices (`wt_osc.h`): ramping-gain voices now share at tiers medium / high (from 6 ramping voices, or 3 beside 3 steady ones; `ecd6e7a4b`, `m-107`, `m-108`). Open: (1) [OWNER] tier low keeps its bits today; sharing there would change its output by at most 3.6e-7 (`m-109`) and the 4x Math form would gain about as much as the exact form on the host: allow it or not; (2) run `own_wt_osc_shared_decimation_timing_report` on Key 61 and XL to set the ramp threshold (the host already wins from 3 voices).
- [ ] T-022 Follow-ups of the filter / noise / mip polish (merged 2026-12-04: cutoff smoother on pitch `f3a069926` `m-103`/`m-104`, sample rate independent noise colours `d265d20d0` `m-100..102`, wavetable level blend at tier high `04630c8c3` `m-096..099`): (1) [OWNER] Granular got no blend: an alias-free blend dulls exact octave ratios including unity and a floor-based one aliases (`granular_mip_selection_blocks_fractional_octave_aliasing`); choose a short zone above the boundary, half-octave mips, or leave it; (2) device: cost of the smoother series on Key 61 / XL and fast upward filter envelopes by ear (every render with a moving cutoff changed at all tiers), XL cost of the level blend (host 2.03x on the affected read, `m-098`).
- [ ] T-035 Find/implement host read path for Master `KEY` mode active Pad Perform assignment (`XPJ` `padPerformSettings`, `docs/dsp-knowledge/mpc-host-scripting.md:54-57`) before key strike.
- [ ] T-047 Rack asleep indicator (engine side merged 2026-12-04, `3f621afa5`: the silent rack rule at every tier, `LiveValues::fxAsleep` bit 0 Main / 1 Bus 1 / 2 Bus 2 through `IEngine::copyReadout`, host idle 10.61 -> 1.50 us per block `m-110`). Open, needs a device for proof so not done blind: the FX chain connectors turn grey while the shown rack sleeps (grey connector picture from `components/native/fx_chain_tile/fx_chain_tile.py`, a 0/1 native handle published by the display thread from `fxAsleep`, the grey `Image` gated with `IndexedEnabling/1/2/` in `skin/defs_fx.json`), check on XL and Key 61 that the switch does not flash; XL / Key 61: idle CPU of a silent instance with FX, A/B/A with the bench switch `--no-fx-silent-skip`.
- [ ] T-051 Engine backlog, what is left (merged 2026-12-04: the mod value memo `8d5406886` `m-105`, the Spectral external spectra computed when a frame reads them `625732d87` `m-106`): device cost of both on A17 / A76. Closed without a change: the per-block reads of the effects (`fxValue`) and of the global destinations make a log2 + exp2 only for a modulated log-law parameter, once per control period (3.69 ns per read, `m-105`: under 1 us per 725 us period with every effect parameter modulated); the multiband comp all pass (`fx_compressor.h:86-89`) is a documented -100 dB difference, not a task.
- [ ] T-076 Investigate further / implement Fabric-pattern data-wheel + push navigation on open list rows (Key 61 `hwctl` probe 2026-12-04, `docs/dsp-knowledge/skin-host-behaviour.md`: MPC OS 3.10.1.12 `MenuOverlay` delivered 0 `setParameter` calls on `b0 64 01`/`7f` or note 111 with `MenuOverlay` `acceptsHWFocus` `"Yes"` or `"No"` and `Parameter 3871 = 0.5`; needs deeper host/disassembly investigation or non-`MenuOverlay` list).
- [ ] T-086 Owner decision/posting on factual corrections for Andy's vlog comment (`2026-11-28`).
- [ ] T-087 Post-1.0 backlog (`param lock`, `MIDI learn`, high-res wavetable, RR voice priority, per-env start point, wavetable-to-noise): triage after release.
- [ ] T-099 Decide whether `docs/release/` (now only `preset-todo.md`, which T-150 uses) moves to `.archive/`; `scripts/tests/test_docs_release.py` no longer exists.
- [ ] T-100 Decide archive vs keep for `docs/perf/`, `docs/ui-map/`, `docs/community/`, and `docs/wavetable-recipe-prompt.md` (`files_to_one.command` already absent).
