# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van); egy tétel egy sor: mi a hiba, hol látszik, mi a kész feltétele. Minden tétel (ticket) egy `T-NNN` számot kap, és egy **batch**-be (`B..`) tartozik: egy batch egy munkamenetben, egy workerrel (vagy egy eszközös körben) elvégezhető tételek csoportja, közös fájlokkal. `[DEVICE]` = csak eszközös ellenőrzés maradt (Key 61 / XL), a device batch-eket egy eszközmenetben futtatjuk. A számok állandók: új tétel a következő szabad számot kapja, törölt szám nem kerül újra kiosztásra.

## Kiadás-kritikus (első 10)

1. **Run `shell-mpc/accept.sh` to the end**: the gates now pass up to and including `stub_host` (fixed 2026-12-02, section 3 no longer writes the mixer SOLO/MUTE handles) and the retired docs release test; rerun it, fix the next failing gate, and keep it green before every release candidate.
2. **Compile & verify major unverified changes on `armv7` Key 61**: `Osc D` replacing `Sub`, redesigned `Osc` screen, `Play ENV` one-dot fix (`23a77ac30`), and Key 61 `PRESET` double-tap hang check were tested only on Mac or XL (`aarch64`), leaving `armv7` build/runtime regressions unexposed.
3. **Resolve accidental shared-checkout commits & `7b5a79da` XL load SEGV question**: Owner must keep or revert `program_list.h`/`state.cpp` changes swept into `335abd47b` & `37d41f579`, confirm XL `effSetChunk` SEGV is dead, and verify `mixerDestination56LabelStyle` (`e8a6d1219`, ) loads without freezing on Key 61 and XL.
4. **Fix overlay curve sleep/wake disappearance & startup lag**: Live curves vanish when MPC dims/sleeps and lag on startup; adding a static fallback or speeding wake plane rebuild on both XL and Key 61 prevents blank-display failures in live use.
5. **Complete List UI v2 & cross-screen host-popup verification**: Merge the four duplicated list drivers (`NativeListCells`, `choicelist::Session`, `native_play_list.h`, `synthyboy_mpc.cpp` mod picker), verify immediate `pluginSetParameter` apply under open popups on FX/LFO/Env/Filter, check 0th pick/titles/wheel, and verify `SOURCE` & all untested tabs on Key 61 + XL.
6. **Build official RC zips (`armv7` + `aarch64`), SHA-256 checksums, & clean ZIP installs**: Package real release inputs via Open MPC `release.py`/`package-mpc-release.py`, test installing from the actual zips onto both Key 61 and XL (`Safian - VST - SynthyBoy`, `INSTALL.md`, shared `.xpl` ), add host-UI error indication if overlay fails, and record `tested.json`.
7. **Apply `-ffp-contract=off` on audio targets & resolve Key 61 preset/CPU outliers**: Eliminate scalar-vs-NEON FMA drift on AArch64 (`7fadf7906`), close Key 61 vs offline preset level errors, finish the remaining 147 preset auditions, and run multi-track Key 61 CPU/RAM soak.
8. **Tame Key 61 `audioMasterUpdateDisplay` stalls, stale-page leaks & build `37 > 32` error output**: Reduce multi-second `audioMasterUpdateDisplay` host freezes (`7.4–11.2 s` ), decide 32- vs 37-tab handling (/`build-mpc.sh:346-354`), finish `Mod` `suspendNative` and LFO/Filter node reductions so Key 61 tab switches don't lag or flash wrong tabs.
9. **Batch-verify redesigned production screens & fix leftover skin bugs**: Verify `FX` (`11014b943`/`4ce4710f4`), `Env 1–6` (`5cfb07b38`), `Filter 1/2` (`f3645085e`), `Master/Voice`, `Mixer` stereo meters, `Macros`, `Mod`, and `Play` Phase 2 on both units; clean dead Sub defs (`skin/defs_play.json:1864,4834`), `FilterExpand` stubs, `LFO SMOOTH` label, and `Macros` top content.
10. **Public documentation, legal/naming hygiene & screenshot sync**: Purge remaining 239 `Serum`/`Vital` prose & 118 `serum[A-Z]` identifiers outside importers, fix `72` vs `86` wavetable count (`INSTALL.md:31`, ), verify `mpce-pads.md`/`factory-sounds.md` against `.sbpreset` data (/), refresh stale `docs/screens/*.jpg`, clear 159 broken `.archive/` references, and finalize trademark/license/Issues readiness.

## B00 — List UI v2 and owner decisions (code and decisions)

- [ ] T-001 Egy lista-komponens: a négy lista-meghajtó (`NativeListCells`, `choicelist::Session`, `native_play_list.h`, a másolat a `synthyboy_mpc.cpp`-ben a Mod pickerhez) összevonása egybe, a többi törlése. Kész = egy C++ osztály, egy generált skin-komponens (`components/native/choice_list` már generálja a popupokat), a régi utak törölve.
- [ ] T-002 Általános `SELECT` popup marad az Osc részletes menükre (3402..3411), az FX panel választóira (3033..3045), a megosztott Add listára (3454), a Play Env/LFO választóra, az Osc LOAD listákra; a filter MODEL/STYLE rögzített szavakat használ. Kész = oldalankénti nyitó-változat vagy mért döntés.
- [ ] T-003 A 4,49 MB-os skin betöltési ideje (XL és Key 61), és a `WithName[...]` címek szóközzel/számmal (csak TYPE, SOURCE, LFO SHAPE, ADD EFFECT igazolt). Kész = mért számok a `docs/measurements/measurements.csv`-ben.
- [ ] T-004 Neon LOW-11: a mélyebb szint fejlécének (`Title Deeper`, `Back Arrow`) átmeneti átfedése az 1. sorral szintváltáskor; a Mod BoardSource listán a NONE sor 0 hatástalan.
- [ ] T-005 A kidobott oldalon belüli lista ötletei (`.hw-local/branch-archive/in-page-list-20261201/`): 250 ms-os fantomkoppintás-védelem megnyitás után, megnyitás-védelem, "csillag" javítás, programnév-újraolvasás. Kész = mindegyik átvéve vagy elvetve a commit-üzenetben.
- [ ] T-006 Owner-kérdés: töröljön-e a preset-/projektbetöltés (`effSetProgram`, `effSetChunk`) a Mixer mute/solo maszkokat (`OwnEngine::clearMixerMute/Solo`-nak nincs hívója a tesztek kívül)? Ma egy némított Master vagy Osc 1 preset-váltás után is némítva marad.
- [ ] T-007 `accept.sh`: a `stub_host` javítva, fusson újra, hogy a következő kapu látszódjon; `docs/PARAMETERS.md` még 2637-et ír (2784 a kód).
- [ ] T-008 Play ENV: egy pont-javítás (`23a77ac30`) arm32 fordítása nem futott és az XL-es élő ellenőrzés hiányzik; tartott hangnál a pont a RELEASE szakaszon ült (EMS Squelch Bass, XL, régi build), az ok ismeretlen.

## B01 — FX: code

- [ ] T-009 FX displays ignore touch drags (EQ nodes, Compressor threshold, Delay, FX Filter, Distortion drive): map display touches in `shell-mpc/overlay/fx_ui.h` to the same engine keys as native cells (inactive when OFF), verified on device.
- [ ] T-010 Reverb/Convolve DSP & measurement: finish V0 trig prep/damping and R2/R4/R6/C3 Reverb work, replace uniform 128-sample Convolve partitions & click-free impulse switch (`core/fx-extra-b/convolve.cpp`, `fx_reverb.h`; `live.tone` race already fixed in `7b60bb1fa`), and verify on device.
- [ ] T-011 Distortion filter Q & ADAA/OS baseline: fix linear filter `k = 2 - 1.9r` in `core/engine-own/fx/fx_effects.h:884` to match spec and record per-profile ADAA / 2x OS / X-Shaper regression baselines.
- [ ] T-012 Bode frequency shifter & EQ precision: replace 64 int modulos + 4 per-sample trig calls (`core/fx-extra-b/bode.cpp`) and `< 800 Hz` Hilbert roll-off, and resolve EQ per-sample law-0 division (`core/engine-own/fx/fx_eq.h:192`) & Nyquist distortion.
- [ ] T-013 Effect chain smoothing & edge bugs: eliminate 32-sample zipper steps (Chorus 4/Phaser 8 on `low`), Hyper 11 redundant buffers & 0% CPU run, off fade-out/reorder crossfade, >255-sample delay clip, muted splitter band execution, Chorus wet-gain scaling, Phaser feedback denormals, BPM-synced LFO phase align, 0% low bypass, and uniform 20 s tail.
- [ ] T-014 FX host test for list pick across tab leave/return: add a test case in `shell-mpc/tests/fx_panel_props_host.cpp` covering leaving and returning to FX while a popup list is open.

## B02 — Osc: code

- [ ] T-015 Remove remaining `< value >` steppers (`oscDetailStepper` at `skin/defs_osc.json:7240,13075,13319,13839,14239`): replace with `ListOpen` choice lists so zero steppers remain in skin.
- [ ] T-016 Fix Osc Q-frame/title overlap on Key 61 (`osc_ui.h`) & Filter `Note/Velo` `"0%"` axis label baseline (`skin/defs_mod.json:2361`), and verify `NOISE` title & XL sentinel on device.
- [ ] T-017 Owner decision on `Basic` Q-group slot 2 (`SOURCE`, `osc_model.h:401`, `osc_ui.h:1605,2017`): close up empty slot 2 on non-wavetable types (`Multi`/`Sample`/`Spectral`/`Granular`) or keep empty (`qslots_host` matches).
- [ ] T-018 Fix x86 vs ARM factory wavetable generation drift (`fm_feedback_saw.wav` / `contentpack.json` `libm`) and verify `test_own_osc_options` x86 golden checksums (`test_own_osc_options.cpp:178-192`) against ARM reference.
- [ ] T-019 Oscillator savings round 2 (`antialiasing.md`): implement AArch64 4x decimator transpose, 4x halfband redesign, Spectral phase prefetch & `update` `exp2` ratios (`MorphScratch` already done in `2714070f1`), and run Key 61/XL A/B/A `tier_bench`.
- [ ] T-020 `O5` bandwidth cap & warp aliasing (`wt_osc.h`, `warp.h`): measure `3.2 * sampleRate` hypothesis at 4x OS and replace per-sample `libm` hard nonlinearities/sync with ADAA/BLEP + polynomial approximations.
- [ ] T-021 Decimation filter per unison voice (`wt_osc.h`): optimize remaining `low`, `2x`, `Math` economy, and gain-ramping paths beyond 4x warp.
- [ ] T-022 Spectral morph & noise polish: fix `5.5 ms` linear Hz filter smoothing, 44.1 kHz fixed noise coeffs, and crossfade mip-level switches (`RealIfft` already done at `core/spectral/src/spectral.cpp:1136`).
- [ ] T-023 Owner decision on granular loop crossfade edge case within 1–2 samples of file bounds (`core/granular/src/granular.cpp:488-515`: wraparound vs truncated fade).
- [ ] T-024 Decide & verify Osc `SEM`/`FIN`/`CRS` format (`+0 st`/`+0 ct`/`+0.00 st` vs bare `0`/`0.0`/`0.00`) on device.
- [ ] T-025 Finish `Osc D` / `Sub` type follow-ups: run `osc_layout_host`, `views_host`, `mixer_binding_host`, `play_render_fixture`; decide Sub->WT `FRAME` & disabled readouts; delete dead `playOscNumberField116`/`playOctaveListTrigger` (`skin/defs_play.json:1864,4834`); resolve `4e-5` preset match diff; check Mod/LFO/Mixer D lists on device; compile `armv7` & measure Key 61 perf.
- [ ] T-026 Finish redesigned Osc screen follow-ups: enlarge `LOAD SAMPLE`/`LOAD INSTRUMENT` text (`osc_ui.h:2825`); review granular centering, automate/verify `_disabled.png`, and fix 7 failing `osc_layout_host` cases; decide square panel corners/background color & compact Sub/Noise parity; compile & test on Key 61.

## B03 — Env/LFO: code

- [ ] T-027 Convert `LFO 1 Native Editor SMOOTH` (`skin/defs_lfo.json:10101`, `lfoEditToggle10` at `4552-4605`) to the shared On/Off Label definition and verify on device.
- [ ] T-028 Decide Key 61 `"LFO 2"` function key displaying `"LFO 9"` after tab leave: document acceptance of host behavior (`docs/MPC.md`) or implement workaround.
- [ ] T-029 Raise `Env 1–6` curve container in `skin/defs_env.json` + `shell-mpc/overlay/env_ui.h`/`env_graph.h` so Header gap matches other pages, and verify on Key 61.

## B04 — Filter: code

- [ ] T-030 Make Filter `NOTE`/`VELO` point editing push a single step to MPC Undo History (`scalar_curve_editor.h:201` currently has local undo only) and verify via XL host logs.
- [ ] T-031 Revisit Filter delay-arena sharing (`2c6f282b`/`f8b208f5`): fix style-switch test failure (`core/tests/test_own_filter_styles.cpp`) and prove memory savings before re-integrating.
- [ ] T-032 Wire `content.filterCurves` points into the own-engine PZ SVF audio path (`core/filters-extra/src/filter.cpp`) and verify audible curve effect & preset regressions.
- [ ] T-033 Reduce remaining per-sample `pow`/`tan`/trig & divisions in filter inner loops (`>` `medium` SVF division, Comb/Phaser setup, Diode PMU profile; `docs/dsp-knowledge/filters.md`).
- [ ] T-034 Decide on hardware whether `Filter` sub-tabs ever need expand/collapse; if not, delete remaining C++ stubs (`native_filter_controls.h:22`, `filter_geometry.h:51`, `filter_ui.h:288,772,980`, `scalar_curve_editor.h:601`).

## B05 — Master/Voice: code

- [ ] T-035 Find/implement host read path for Master `KEY` mode active Pad Perform assignment (`XPJ` `padPerformSettings`, `docs/dsp-knowledge/mpc-host-scripting.md:54-57`) before key strike.
- [ ] T-036 Complete Voice XL+Key 61 acceptance (`STEP` list, `6x8` grid drag, `ActiveText`, `Percent/Rate`, Q-bank/focus, presets, LFO/Noise-detune) AND add missing regression tests (`all6ENV` release/beats, `random4` independence/steal, seed/steal/reset bit parity) in `core/tests/test_own_voice.cpp`.
- [ ] T-037 Owner layout decision on moving/referencing Voice `SCALING` and `TARGETS` blocks in `Master -> VOICES`.
- [ ] T-038 Owner sign-off (approve or revert) on `Master GLIDE` replacing `VOICE OPTS` in Q-Links (`shell-mpc/overlay/master_ui.h:116`).
- [ ] T-039 Owner decision on handling the 18 presets with > 14 dB `v127–v64` dynamic spread (`Breakbeat Slice Keys` 18.6, `Lo-Fi Rhodes` 18.4, etc.).
- [ ] T-040 Investigate/fix 6 preset outliers in Key 61 level sweep (Dyno EP, Lo-Fi Rhodes, Utility Width, Vintage Tine, Vocaloid, Lorenz).
- [ ] T-041 Resolve shot-to-shot fluctuating presets (Lo-Fi Rhodes 5.2 dB, Spectral Vowel Freeze 3.2, etc.) in leveller or engine while keeping un-limited `-0.55 dBFS` chord margin.
- [ ] T-042 Identify and eliminate constant Key 61 level drift vs offline table (`Vowel Table Lead +2.0`, `Frozen Aurora +1.7`, `Vocaloid Lead -2.5 dB`) to within `0.5 dB`.
- [ ] T-043 Identify cause of `Pitch Drop 808` first v64 hit `4.25 dB` vs subsequent `6.09 dB` after load (`master.volume` ramp vs first-hit initialization).
- [ ] T-044 Reduce engine memory footprint: eliminate per-filter 14 delay-line allocs, `LibOsc` per-voice preallocation, and 33 KB mixed `Voice` layout/allocs (`MorphScratch` already shared in `2714070f1`, `voice.cpp:219-223`).
- [ ] T-045 Verify `ContentSet` wait-free block handover (`H6a`/`T9`, `own_engine.cpp:327-366`) with `< 32`-frame (`16`/`48`-frame) rapid publish tests under ASan/TSan (`test_own_content_announce.cpp:33` currently tests `kBlock = 32`).
- [ ] T-046 Verify denormal protection across both ARM targets and decide/mitigate unrestricted 4x OS switch & 5 skipped FX at tier `low`.
- [ ] T-047 Skip silent buses and FX racks above tier `low` bit-identically (or obtain owner approval for the `low` `-120 dBFS` rule above `low`; `fx_chain.cpp:948`).
- [ ] T-048 Skip full DSP work on active zero-volume voices (`voice.cpp:1342` defers silent oscillators, not full voices).
- [ ] T-049 Verify SIMD buffer alignment dependencies & audit `fastmath::log2` callers (`fastmath.h:50-56`, compressor `powG`, extreme inputs).
- [ ] T-050 Finish scalar/NEON bit identity `(1)-(5)`: add `-ffp-contract=off` to audio library targets + verify via `objdump -d`, unit-test `voice.cpp` helpers, align `simd::clampTo` FTZ handling (`test_granular`), add ARMv7 FTZ case to `output_stage_lanes_host.cpp`, and run `test_neon_cmp` `2^32` on native AArch64 (`7fadf7906`).
- [ ] T-051 Finish remaining engine backlog: spectral external FFT throttle, wt scan smooth, sample/granular mip pick, matrix precomputation, splitter delay compensation, multiband comp phase, and re-verify golden renders (`vcgRampStart` done at `own_engine.cpp:2312-2363`).

## B06 — Mod: code

- [ ] T-052 Add Mod matrix live modulation dot (7-handle read-only ABI extension, 16 px passive `Indicator` in `defs_mod.json`, hardware benchmark).
- [ ] T-053 Fix remaining Mod `synthyboy_mpc.cpp` page-load items: suspend `nativeMod`/`nativeModNavigation`/`nativeModDetailNavigation` & call `renewInputRevisions` in `ModUi::suspendNative` (`shell-mpc/overlay/mod_ui.h:1287-1295`) plus cold pre-population.
- [ ] T-054 Design & implement replacement content for upper Macros area emptied by Spectrum removal (owner choice among A–D).
- [ ] T-055 Measure audio-rate mod-matrix cost on Key 61 (`tier_bench`), then implement audio-rate pitch/cutoff modulation on XL.

## B07 — Play: code

- [ ] T-056 Implement Play compact native `PAN`/`LEVEL` overlay drawing for real modulated deflection & live marker only (currently absent from `play_view.h`/`osc_ui.h`).
- [ ] T-057 Verify `Voice Native Grid Bar PAN 1` `RangedEnabling` gate with Voice owner & compare full Play screen against component catalog after `SMOOTH`.
- [ ] T-058 Pick 4th member of Play's 4th Q-Link group (`shell-mpc/overlay/play_view.h:419-420` slot 4 currently `-`).
- [ ] T-059 Compile `Play ENV` one-dot fix (`23a77ac30`) for `arm32` (Key 61), verify live on XL, and fix/explain why held note dot sat on `RELEASE` in `EMS Squelch Bass`.

## B08 — Mixer: code

- [ ] T-060 Owner decision on adding a host-layer page title to `Mixer` screen.

## B09 — skin generators: code

- [ ] T-061 Skin generator 2026-11-30 follow-up: delete dead 196 px `compactNativeSmooth*` (`skin/defs_common.json:498,644`) and stray `ffa3a3a3` (`766`), formalize `fx_dial_pill.slot_kinds` proof from `native_fx_cells.h`, and XL-verify `play_sub_pan_*` & reverb tile icon.
- [ ] T-062 Complete remaining 2026-11-27 review SHOULD FIX items: remove dead `SYNTHYBOY_CONTROL_LOOK=flat` branches (`components/style.py:44-46`), migrate `modNative_toggle_*`, align `button.py:279-280` `text_face` vs `tune.py:92-96`, fix `selector.py:1346` `dropdown_look`, remove 4 orphan PNGs in `components/native/meter/img/`, and add 36/48/56 px & inactive variants to `level`/`pan` `catalog.json:15-89`.
- [ ] T-063 Replace remaining `popup="fx editor choice menu"` default in `components/native/selector/selector.py:630` with `ListOpen` variant & catalog entry.
- [ ] T-064 Finish Mod matrix header lines/slot borders (`skin/defs_mod.json:567`), `lfoModulations` row name clipping, and verify Mod/Osc/LFO native replacements on Key 61 + XL (`drawNativeDetail` & `oscNoteMask` done).
- [ ] T-065 Convert Filter point editor toolbar (`filterNativePzToolbar`, `skin/defs_filter.json:157`) into a shared generator under `components/` (`nativeModulationEditor` already shared).
- [ ] T-066 Move remaining static frames, panels, labels & Q-numbers across Filter/Mod/Osc into native skin and verify single input path on Play.
- [ ] T-067 Keep static Osc/Filter/Master curve graphics & labels visible on host plane even when helper `.off` (links to ).
- [ ] T-068 Add static host-plane frame, title, and axis labels on all curve screens when overlay is off (links to ).
- [ ] T-069 Ensure remaining non-component TUI text heights use `host_font_height` / `native_font_em` (`components/style.py:81`) and verify size parity on Key 61 + XL captures.
- [ ] T-070 Audit all production screens against `sizes.json`/`colors.json` design language tokens (fix outliers like Filter `0%` Sub/Noise ).
- [ ] T-071 Resolve `ActiveText` LED-dot spec (`components/native/active_text/active_text.py` currently has no dot) and verify states in `docs/screens` (`ENV`, `Osc D`, `LFO`, `Master`).
- [ ] T-072 Audit remaining Play button faces and `shell-mpc/ui/` (`Pen`) token compliance (`shaded_box` & `radio_grid` done).
- [ ] T-073 Build trial TUI & seek owner sign-off on external stock `knobBlue` (`knob_blue.png`) asset import & PAN/LEVEL layout.
- [ ] T-074 Audit and enforce uniform OFF/inactive behavior across every production native screen (`ENV` + all remaining tabs).
- [ ] T-075 Unify curve window corners across screens (56 px power top-left, zoom/editor top-right: align `env_graph.h:146` & `lfo_ui.h` with `play_rows.h:37`/`scalar_curve_editor.h:813`).
- [ ] T-076 Implement Fabric-pattern data-wheel + push navigation on open list rows (`hwctl` probe on `kFxDial`/`acceptsHWFocus: "Yes"` + shared C++ list code for all 4 Fabric rules).
- [ ] T-077 Eliminate the 3 remaining deferred real entries in `COVER_ALLOWLIST` (`scripts/validate_synthyboy_skin.py:252-254`: `lfoDetailRow`, `lfoEditAction`, `lfoScreenTop2`) and verify `LOAD A/B/C` 5 px overlap (`defs_osc.json:8123`).
- [ ] T-078 Device-test touch swallowing on 104 non-header definitions (`macroCard`, `oscNativeTune`, etc.), then generalize `HEADER_FORMS` check or document exception in `docs/dsp-knowledge/`.
- [ ] T-079 Verify on XL whether FX, LFO, Env & Filter list rows routed via `pluginSetParameter` apply immediately under an open popup menu (or convert to direct write like Osc TYPE).
- [ ] T-080 Require `bounds.version == 2` whenever `additionalInvalidatingHandles` is present in `schemas/skin-tui.schema.json:1202-1215` + `scripts/validate_synthyboy_skin.py` (+ test), document in `skin-host-behaviour.md`, and run `mpc-expert index`.
- [ ] T-081 Owner decision on dead `meter.build_meter_block_definition` / `create_meter_block_instance` / `render_meter_scale`: delete with `scripts/tests/test_native_mixer_components.py` or wire with `"Data"` remap.
- [ ] T-082 Implement List UI v2: measure `3871` name re-read on K61 & generate per-field `WithName[...]` titles (`SOURCE` done in `5176b8855`), replace header row with 10 item rows on flat lists, style active value via weight (`SemiBold` vs `Regular`) with none on `+ADD`, and merge `NativeListCells`, `choicelist::Session`, `native_play_list.h`, & `synthyboy_mpc.cpp` mod picker (`f930777ee` close & `3b5f113fd` green-mark removal done).

## B10 — docs/tests: code

- [ ] T-083 Review the 40 unverified limits in `.archive/` copy of `SELF-IMPOSED-LIMITS-2026-11-28.md` sec 1 (`0f64aaaf2`) and replace guesses with measured/SDK limits or delete them.
- [ ] T-084 Remove remaining `SYNTHYBOY_MPC_SPECTRUM` `#if`/CMake switches (`shell-mpc/CMakeLists.txt:67`, `shell-mpc/accept.sh:11`), update `docs/screens/macros.jpg`, and ensure `accept.sh` runs green without Spectrum tests (`260`).
- [ ] T-085 Refresh stale hardware screenshots in `docs/screens/` (`master.jpg`/`voice.jpg` synthetic `6303a2f5b`, `macros.jpg` `9aa85d4e1`, `env.jpg` `847aaf1ea`, `filter/mod/mixer` `63015e5f1`), update `scripts/screen-catalog.json` (`fx` no longer synthetic `0f7039780`), and sync `docs/ui-components/kepes-katalogus.html`.
- [ ] T-086 Owner decision/posting on factual corrections for Andy's vlog comment (`2026-11-28`).
- [ ] T-087 Post-1.0 backlog (`param lock`, `MIDI learn`, high-res wavetable, RR voice priority, per-env start point, wavetable-to-noise): triage after release.
- [ ] T-088 Clean up tests per `docs/dsp-knowledge/test-overlap-report.md`: share one render pass between `output_stage_presets` and `preset_sanity`, compile `test_main.cpp` once as object library, and trim 11–20 s quick runs.
- [ ] T-089 Fix `fxopt_vintage_speed` (`core/tests/test_fxopt_reverb_vintage.cpp:33`) on x86 using per-platform bounds or instruction counts (`docs/dsp-knowledge/testing.md:187-201`).
- [ ] T-090 Audit/close remaining unchecked items in legacy `.hw-local/TODO-MPC.md` (`Envelope Quadratic`, `G3/G5/G9`, `MPCe`, `pad LED`, `auto rec`, 1:1 preset sample, Open MPC catalog).
- [ ] T-091 Remove `--arch all` from dev/worker docs & skill `.agents/skills/akai-mpc-ssh-deploy/SKILL.md:35` (`--arch arm32` / `--arch arm64` only; keep dual arch only for RC/release).
- [ ] T-092 Complete pre-public-snapshot release audit: asset provenance & `THIRD_PARTY.md` licenses (`A19`), PII/internal cleanup, `docs/NAMING.md` (`A18`), git author, CI, branch protection, `CONTRIBUTING`.
- [ ] T-093 Post-release tasks on owner go-ahead: catalog listing with release shot & tag, Open MPC PR, community post (checklist C3–C8).
- [ ] T-094 Align bench `libm` with shipping plugin and evaluate disabling exceptions/RTTI in DSP library CMake targets (`CMakeLists.txt`, `core/CMakeLists.txt`).
- [ ] T-095 Open and summarize remaining sources in `docs/dsp-knowledge/sources.md:124` (BLAMP paper, Bencina, Dattorro Part 2, ARM Cortex-A17 timing) and migrate verified plan facts.
- [ ] T-096 Reconcile `72` (`6×12`) vs `86` (`Analog` 26, others `12`) factory wavetables in `docs/usermanual/INSTALL.md:31` & `docs/release/CHANGELOG-draft.md:6,37` against `content/factory-wavetables/`.
- [ ] T-097 Enable/configure GitHub Issues policy and add feedback link/policy to `README.md:1-93`.
- [ ] T-098 Replace or delete stale references to `.archive/`-moved paths (`docs/{plans,review,ui-design,screens/old}/`, `OWNER-FEEDBACK.md`) still present in 159 non-`TODO`/`!.archive` files.
- [ ] T-099 Decide whether `docs/release/` moves to `.archive/`, updating `scripts/tests/test_docs_release.py` and `shell-mpc/accept.sh` if moved.
- [ ] T-100 Decide archive vs keep for `docs/perf/`, `docs/ui-map/`, `docs/community/`, and `docs/wavetable-recipe-prompt.md` (`files_to_one.command` already absent).
- [ ] T-101 Restore `docs/release/HISTORY-by-week.md` or update `scripts/tests/test_docs_release.py:71` (`shell-mpc/accept.sh:336`) so the 6 release doc tests pass.
- [ ] T-102 Rename remaining `237` prose `Serum`/`Vital` occurrences & `118` `serum[A-Z]` C++ identifiers outside `core/{serum,vital}-import` (currently 239 `rg '\b(Serum\|Vital)\b'` incl. `AGENTS.md:9`) and run tests.
- [ ] T-103 Regenerate `docs/params.json` (`synthyboy_paramdump`) & `docs/PARAMETERS.md` from `2637` -> `2784` params (`osc4.*`), and remove obsolete `+ 32` Spectrum in `test_docs_release.py:133`.
- [ ] T-104 Update `CHECK_EQ (paramCount, 2780)` -> `2784` in `core/tests/test_fxextra_keys.cpp:79`.
- [ ] T-105 Fix failing `synthyboy_test_fx_extra_b` / `conv_reference_matches_live_at_pin` (`2adce13b1`) or justify/update reference assertion after FFT optimization.
- [ ] T-106 Verify `docs/usermanual/factory-sounds.md` category & 184 preset counts directly from `content/presets/` files (`Bass 34, FX 21, Keys 29, Lead 37, Pad 40, Pluck 23`).
- [ ] T-107 Fix `docs/usermanual/mpce-pads.md` §6 (`lines 175–195`): recompute or delete unverified preset `%` values, cite manual/measured sources cleanly, and mark unmeasured recipe audio.
- [ ] T-108 Move remaining raw measured numbers (`72.4 MB`, `4761` allocs, `2.54 GB` in `platform-key61.md:10-12`, plus `measurement.md`, `mpc-display.md`, `vector-paths.md`, `arm-denormals.md`) into `docs/measurements/measurements.csv` `m-NNN` rows.
- [ ] T-109 Fix `shell-mpc/tests/stub_host.cpp:108-144` section 4 `"event flood: the notes sounded"` so `shell-mpc/accept.sh` runs to completion (trailing doc bugs tracked in /).
- [ ] T-110 Review all 11 exported patches in `/Users/szabi/Documents/Projects/Safian/.hw-local/branch-archive/in-page-list-20261201/` and record port/drop decisions (250 ms guard, opener guard, star fix, program-name re-read, README).

## B11 — host/device: code

- [ ] T-111 Measure and reduce `audioMasterUpdateDisplay` multi-second Key 61 stalls (investigate direct Q-Link binding, skipping name updates, or faster `dispatcher` replies alongside host parameter compaction).
- [ ] T-112 Resolve `37 > 32` tab warning & raw `validate.py` stdout noise (`scripts/build-mpc.sh:346-359` prints unfiltered error for expected missing `file32`/`file64` and `37 tabs`).
- [ ] T-113 Test `numPrograms = 1` on Key 61 (`synthyboy_mpc.cpp:252`) to determine if host builds two-level grouped `PRESET` list from `.xpl` filenames (`docs/dsp-knowledge/skin-host-behaviour.md:139`).
- [ ] T-114 `[UNSURE]` Confirm whether `7b5a79da` (`2026-11-24`) XL `effSetChunk` `acvs` SEGV was eliminated by later builds or still needs bisect/repro before RC.
- [ ] T-115 Decide whether uniform 6-detent Q-Link stepping (`q_step_rule_host.cpp:24`) stands for `OSC POWER` or needs stronger accidental-off protection.
- [ ] T-116 Identify raw measurement lines behind XL `"2/3"` edited vs factory read (`-17.3 dB` vs `-13.6 dB`).
- [ ] T-117 Add visible host-UI error banner/state when overlay layer fails (`synthyboy_mpc.cpp`) and verify `README`/`INSTALL`/UI docs match accepted package.
- [ ] T-118 Profile/test GPU helper `mediump` fragment shaders (`fp16`), atomic `IN_FENCE_FD` replacing `glFinish`, and 100 vs 600 MHz fill-rate bottleneck.
- [ ] T-119 Implement & measure static-vs-animated display layer split (drawing only animated curve rects per frame) on Key 61 + XL.
- [ ] T-120 Decide display readout cadence (`writeReadout`/`publishStats` every 4th block: ~20 ms latency vs PMU gain) and measure on Key 61.
- [ ] T-121 Apply page-load node reductions on LFO (`36` `lfoNativePickTarget`, `defs_lfo.json:11890`) & Filter (`20` `filterNativeStyle`, `defs_filter.json:1448`), keep Mixer Solo/Mute visual across `leftTab` (`mixer_ui.h:242`), verify Key 61 Osc Detail (`<= 0.65 s`), and re-measure settle/trailing-edge timings post-`e3ba773ad`.
- [ ] T-122 Update Key 61 `mtouch` latency script (`runlat.py`) to tap body controls after `cb7bd5b1` and re-run.
- [ ] T-123 Measure host CPU/frame delta for exclusive fullscreen editor mode (`agy/overlay-probe`) and decide native popup vs drawn fullscreen path.
- [ ] T-124 Owner decision + PRESET bisect on accidental shared-checkout commits `335abd47b` & `37d41f579` (`shell-mpc/program_list.h`, `core/src/state.cpp` migration removal).
- [ ] T-125 Benchmark & fix overlay curve startup lag & sleep/wake disappearance: test static host-plane curve fallback and wake rebuild speed A/B/A on XL + Key 61 (`measurements.csv`, `mpc-display.md`).

## B12 — FX: device session

- [ ] T-126 Key 61 FX CPU budget re-measurement: re-measure `kCompressor` post-limiter (`fx_budget.cpp`), Phaser tier `low` `exp`/`tan`, allowed chains, Reverb/Hyper/Bode/Convolve, and V1–V3 stacks against 35% budget (`docs/dsp-knowledge/fx-budget.md`).
- [ ] T-127 FX screen XL + Key 61 check: verify Compressor/EQ/Splitter (`band_lane` `nativeui::fxbands`, 3 sub-tabs, `BAND`), Flanger–Convolve displays, `<`/`>`, Row 2 at `y 452`, conditional/OFF/Q-Link behavior, and tab arrival time (using `mpc-expert` nested-handle rule for splitter bands and capturing `docs/screens/fx_splitter_lmh.jpg`).

## B13 — Osc: device session

- [ ] T-128 Install 256-frame factory wavetable XL package (`.hw-local/mpc-builds/claude-project-thread-0h6yaw-3b582183-aarch64`) on owner approval (and Key 61 later) and verify jumpy-scored tables.
- [ ] T-129 Benchmark `int16` vs `float` wavetable audio CPU (`6705e1e9` vs `4cb7934a`) A/B on XL (and Key 61) and record difference in `docs/dsp-knowledge/`.
- [ ] T-130 Key 61 256-frame wavetable RAM/perf checks: measure (1) `int16` per-voice A/B/A CPU, (2) cold build & `.sbwt` cache load times (and pick `cacheMaxBytes`), (3) host RSS with shared & 3× 256f tables, (4) click-free live table switch by ear.
- [ ] T-131 Verify `OSC A -> UNISON DETAIL` (`MODE`/`STACK`, dials) and reload retention on Key 61 (`osc_ui.h:1160,1725,2122`).
- [ ] T-132 Check XL/Key 61 `Osc C` function key occasionally showing `"OSC B"` (`tabName` is `"Osc C"` in `skin/TUI.json`; diagnose switch-lag symptom alongside ).
- [ ] T-133 Verify moved Osc sentinel `(1180,2)` (`TUI.json:7733`, `backgrounds_manifest.h`) on Key 61: overlay detects all 5 Osc views without a dark notch on `BROWSE`.
- [ ] T-134 Verify standalone empty oscillator native `LOAD` button on XL/Key 61: picker opens, no spurious write, display updates on load.
- [ ] T-135 Verify unified `SOURCE` dropdown (`808`/`408` px box, `14 px` type caption, 3 levels, leaf-only write, Sub & files) with XL photos (`Play Osc A` and `Osc A..D`).
- [ ] T-136 Listening comparison on Key 61 for 16-note Spectral chord tail notes under `900` vs `1700 us` start budget (`docs/dsp-knowledge/spectral-start.md:43,60`) and record chosen value.
- [ ] T-137 Verify `Osc` header dropdowns on Key 61 (`Osc D`/`Sub` + `Noise`) and all Osc header cells on XL.
- [ ] T-138 Verify two-level `WARP` popup list (`shell-mpc/warp_choice_groups.h`) on `Warp 2`, `Osc B`/`C`, and XL.

## B14 — Env/LFO: device session

- [ ] T-139 XL check of compact `POINT/X/Y/CURVE` & `SCALE`, concurrent `CYCLE/LOOP LINK` modulation by ear (`4bb84e82`), LFO zoom-button/curve overlap, lists, `TARGETS`, Q-Link.
- [ ] T-140 Verify LFO tab on hardware: sub-tabs, Q-Links following selection, Play sync, reload state, `HOST` in `TIMING`, `EDIT` active only on `DRAWN`.
- [ ] T-141 Verify `Env 1` `TARGETS` rows and Back button appear cleanly on Key 61 (`NativeModTargets` / `check_alias_rules`).
- [ ] T-142 Verify `Env 1–6` refactor `(1)-(7)` on XL and Key 61 (`suspend` on tab leave, tag-dot gate, `BEATS/RETRIG` Enter, `TARGETS` heading gates, curve top-right touch) and update `docs/screens/env.jpg` (`847aaf1ea`).

## B15 — Filter: device session

- [ ] T-143 Verify `Filter 1/2` header (`filterHeader` `skin/defs_filter.json:4783`, `FILTER n`, `POWER`, chain/route, disabled state, PZ toolbar, Note/Velo titles) on Key 61 + XL and update `docs/screens/filter.jpg` (`63015e5f1`).
- [ ] T-144 Verify PZ SVF editor on XL (`F1`/`F2` add, drag, delete, Apply/Back, reload, OFF closure).
- [ ] T-145 Verify Filter tab on hardware (`F1|F2|NOTE|VELO`, Formant/Comb, `OUT`, Q-Links, project reload, curve edit audio, `LEGATO+GLIDE`, `TARGETS -> ADD TARGET`, live x marker).
- [ ] T-146 Benchmark Filter CPU savings & `svfPairLoopDigitalNeon<true>` (`classic_filters.h:314`) A/B/A on Key 61 + XL (`docs/dsp-knowledge/filters.md:29`, `platform-key61.md`).
- [ ] T-147 Profile `Diode Saturated Bass` ladder & diode filter sections with Key 61 PMU counters and benchmark speedups.

## B16 — Master/Voice: device session

- [ ] T-148 Verify Master `KEY` mode muted start, live-vs-sequencer split during playback, and full XL hardware pass.
- [ ] T-149 Verify redesigned Master & Voice pages on XL + Key 61 (panels pass touch, `MAIN`/`TUNING & MPE` toggle, `GLIDE CURVE` panel Q-frame, sentinel) and replace synthetic `docs/screens/{master,voice}.jpg` (`6303a2f5b`).
- [ ] T-150 Complete hardware auditioning of the remaining 147 factory presets (`docs/release/preset-todo.md:7`) and apply octave/level sign-offs.
- [ ] T-151 Measure `docs/dsp-knowledge/voice-control.md` control-period caches A/B/A per voice on Key 61 and keep only wins.
- [ ] T-152 Measure Output stage single-read gain target (`b8fb6a12`) vs prior cost on Key 61.

## B17 — Mod: device session

- [ ] T-153 Verify Macros cleanup on Key 61 + XL (Targets `ModRowsPage`/`NativeModTargets`, `ADD TARGET`, paging/Q-Link, no `y≈200` line, `x 64` title, full-width underlines, `kMacroSubpage` gate, and Key 61 95-key keyboard cost bisect; `macro_ui.h:11-12`).
- [ ] T-154 Verify 8 Macro cards fixed banks (`1–4` / `5–8`), per-card targets navigation & clean return on hardware.
- [ ] T-155 Verify host-native Mod matrix & `EDIT` detailer (`mod_ui.h:467-501` `DELETE` confirm, 7 rows, `TrackAndThumb`, Delay/Sync) on Key 61 + XL.
- [ ] T-156 Verify shared long-press `TARGETS` & control modulations editor on XL (6+ row paging, `ADD`, `X`, Q-Link, zero stale writes).
- [ ] T-157 Owner XL check: `modNative_list_*` in `skin/defs_mod.json` only opens `nativeListOverlay` on press without toggling value (`1406059cc`).

## B18 — Play: device session

- [ ] T-158 Verify Play `SMOOTH` toggle & time dial (`a42bb96e4`, `skin/defs_play.json:2981`) on MPC (ON blue, OFF grey, OFF write protection, LFO switch & preset recall).
- [ ] T-159 Run Play Phase 2 hardware acceptance on Key 61 (+ XL on approval): full `(1)-(7)` matrix covering final `Play Osc Select`, `ROUTE`, 40/56 px hitboxes, `HZ|BPM|KEY`, `SMOOTH`, `SOURCE` truncation, Q-frame/marker, and XL screenshot update.
- [ ] T-160 Verify `Play Native Targets Keyline` `y≈202` stray line is gone on Key 61 (`nativeui::kTextGate`, `defs_common.json:2490`) and update `docs/dsp-knowledge/skin-host-behaviour.md:79`.
- [ ] T-161 Verify Play 1-minute standby sleep preserves overlay view & active instance on wake.
- [ ] T-162 Verify XL `Sbtest` cold startup renders Play with no missing-background flash.
- [ ] T-163 Verify Play `ENV` & `LFO/RND` module selectors (`nativeListOverlay`), `LFO 10 -> RND 4 -> LFO 10`, `HZ/BPM/KEY` Q10, open-menu preset change & OFF navigation.
- [ ] T-164 Photograph & verify `qlinkBoundsData: []` Play Q9 turn on Key 61 + XL produces no stray host badge or frame overlap.

## B19 — Mixer: device session

- [ ] T-165 Verify `mixerDestination56LabelStyle` skin fix (`e8a6d1219`, `11b498374`) loads cleanly without freeze/reboot on Key 61 then XL.
- [ ] T-166 Verify 22 pt Mixer strip titles (`e8a6d1219`) fit cleanly in `115×17` px boxes on Key 61 and XL.
- [ ] T-167 Verify XL 10-channel native Mixer (`Solo/Mute/Dim/OFF/Master FX`, true stereo peak/hold/clip meters, route selectors, pan, sends, faders, scales, Q-Link, preset switch).

## B20 — skin generators: device session

- [ ] T-168 Key 61 verify `Master` / `Tuning` / `Voice` / `Macros` headers after `tab y 24 -> 1` move (`9ee54745f`), Voice header focus chain, Tuning button 2 texts, and record in `skin-host-behaviour.md`.
- [ ] T-169 Probe Mouse Down delivery on transparent-only hit (`native_button_hit.png`) definitions on Key 61 so Header definitions collapse to one per role (`skin-host-behaviour.md`).
- [ ] T-170 Confirm right/bottom/top dial label placement on device against `level`/`pan` catalog (`catalog.json:59-88`).

## B21 — docs/tests: device session

- [ ] T-171 Walk through `docs/usermanual/INSTALL.md` install folder (`Safian - VST - SynthyBoy`) & MPC OS scan cleanly on both XL and Key 61.

## B22 — host/device: device session

- [ ] T-172 Reproduce ~1m50s SynthyBoy load time from Sounds `INSTRUMENTS` grid on Key 61 (`skin-host-behaviour.md:140`) and record cause/limit.
- [ ] T-173 Verify native keyboard (`ng/kbd`, `native-text-entry.md:7`) on Key 61 and XL (250 ms debounce, layers, OK/CANCEL, preset recall of names, outside-touch swallow, 40-char tail) and update `mpc-expert`.
- [ ] T-174 Measure frame-by-frame native state/tab switch latency on Key 61 (`Master->Tuning`, `Osc C`) & XL (`LFO->ENV->LFO`) and document limits or fixes.
- [ ] T-175 Reconcile open `docs/release/DEVICE-CHECKLIST.md` items against final RC test protocol.
- [ ] T-176 Verify remaining 2026-11-27 fixes on hardware (`Filter OUT/GLIDE`, `Note/Velo LEGATO/SNAP`, `RND`/`LFO` margins, `SET ON MIXER`, fader scale).
- [ ] T-177 Confirm Key 61 stale-overlay race fixes (`d2460d401`, `e3ba773ad`) prevent wrong-tab frames when switching fast (`Mixer`/`FX`/`Master`).
- [ ] T-178 Verify saved `OFF` modules across XL project reload (grey visuals, stopped anim, no writes under Q/touch, byte-identical chunk, zero dirty `*`).
- [ ] T-179 Run two-instance `Macros -> Osc -> Play` transition test on XL confirming 0 stale frames.
- [ ] T-180 Run `guard_state.h` verification on XL (Load-window 0 re-appear, 12-page × 3-round, delayed plane probe, futex wakeup) and Key 61 (plane 38 5-min stress).
- [ ] T-181 Break down XL post-flip overlay delay (`53.1 ms` -> target `<= 40 ms`) and collect Key 61 `guard-trace` latencies.
- [ ] T-182 Check Key 61 `overlay-status.txt` `markers_read_*` mismatch on Track view.
- [ ] T-183 Measure whether host Q-Link touch popup dims underlying page (`HID`/`MIDI` or owner session).
- [ ] T-184 Final XL 16-knob physical Q-Link console check (OLED names, targets, `LFO SMOOTH` Q4/Q5, no stray numbers).
- [ ] T-185 Capture before/after 3-state telemetry & fast 15-tab walk on XL final build.
- [ ] T-186 Measure overlay display-thread & helper CPU/frame p99 (`14 ms` vs `36–41 ms`) on Key 61 + XL during curve drags.
- [ ] T-187 Run XL `preset-curve` static-redraw termination check (`docs/dsp-knowledge/mpc-display.md`) across modules/miniatures/FX.
- [ ] T-188 Check physical `VOLUME` Q-Link knob behavior on Key 61 and XL.
- [ ] T-189 Verify XL shared `.xpl` tile open/load, USB mouse hotspot/z-order, and Key 61 USB mouse click/wheel (`OPEN-QUESTIONS.md` A5, A6, A15).
- [ ] T-190 Measure physical pad strike velocities (`Full Level` on/off) on XL and `MIDI 72..98` key/pad response on Key 61 (`DEVICE-CHECKLIST.md:74`).
- [ ] T-191 Record Key 61 >0 dBFS (`+7.11 dB`) loopback audio to distinguish hardware converter clipping vs OS limiter and document.
- [ ] T-192 Test `2–4` simultaneous SynthyBoy tracks on Key 61 (verify multi-track Spectral start spike, 4th-track RAM, and plugin-list scroll crash).
- [ ] T-193 Measure `page_faults` on Key 61 `startbudget` runs to decide whether `mlock` is needed.
- [ ] T-194 Capture final release hero screenshots on Key 61 and XL (`docs/release/`, owner selects).
- [ ] T-195 Build official RC `armv7` & `aarch64` zips via Open MPC `release.py`, compute SHA-256, install from ZIP onto Key 61 + XL, verify CPU, and write matching `tested.json`.
- [ ] T-196 Measure GPU helper `EGL_KHR_partial_update` `M1–M5` (`shell-mpc/overlay/gpu-helper/main.cpp:2116-2142`) on Key 61 + XL, log to `docs/MPC.md`, and drop 300 MHz min-freq boost if `< 14 ms` without it.
- [ ] T-197 Benchmark generic ARMv7 vs Cortex-A17 tuned + `-fno-math-errno` + LTO A/B/A on Key 61 and verify identical renders.
- [ ] T-198 Run Key 61 batch preset-load audio continuity & tap-to-first-note latency check (spinlock already removed in `shell-mpc/event_inbox.h:1-73`).
- [ ] T-199 Verify runtime JSON theme-token loading (`colors.json` + `sizes.json`, `theme_loader.h`) on Key 61 boot.
- [ ] T-200 Complete Key 61 + XL remaining `nativeListOverlay` checks (wheel/Enter, open time, 0th pick, LFO/RND/Mod/FX/Mixer/Master/Tuning/Voice lists).
- [ ] T-201 Test `develop-37d41f57` `armv7` `PRESET` double-tap load on Key 61, capture `/tmp/synthyboy-overlay-status.txt`, and bisect `armv7` builds if hang returns.
- [ ] T-202 Measure LWQ Dynamic EQ cold/warm start & param latency (`3–5` runs) on XL into `docs/measurements/measurements.csv` (decide Mac 60 fps `ffmpeg` capture alternative).
