# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van); egy tétel egy sor: mi a hiba, hol látszik, mi a kész feltétele. Minden tétel (ticket) egy `T-NNN` számot kap, és egy **batch**-be (`B..`) tartozik: egy batch egy munkamenetben, egy workerrel (vagy egy eszközös körben) elvégezhető tételek csoportja, közös fájlokkal. `[OWNER]` = a tulajdonos döntése kell, mielőtt valaki nekiáll; `[DEVICE]` = csak eszközös ellenőrzés maradt (Key 61 / XL), a device batch-eket egy eszközmenetben futtatjuk. A számok állandók: új tétel a következő szabad számot kapja, törölt szám nem kerül újra kiosztásra. Az eszközön megnézendő tételek egy szakaszban állnak, képernyőnként; mindegyik alatt egy `megjegyzés:` sor van, oda írja az owner, mi történt a teszten (a megjegyzésből lesz a javítás vagy a törlés).

## Kiadás-kritikus (első 10)

1. **Keep `shell-mpc/accept.sh` green before every release candidate**: passes end-to-end (`ACCEPT OK`, 2026-12-04, including `stub_host`, TSan, ASan, `views_host`, `mixer_binding_host`, and updated param checks).
2. **Verify remaining `armv7` Key 61 runtime checks**: `Osc D` (`oscd`) passed the Key 61 16-view sweep and `Play ENV` one-dot fix (`23a77ac30`) verified clean on Key 61 (2026-12-04); remaining on `armv7`: redesigned `Osc` screen follow-ups (`T-026`) and Key 61 `PRESET` double-tap hang check.
3. **Resolve accidental shared-checkout commits & `7b5a79da` XL load SEGV question**: Owner must keep or revert `program_list.h`/`state.cpp` changes swept into `335abd47b` & `37d41f579`, confirm XL `effSetChunk` SEGV is dead, and verify `mixerDestination56LabelStyle` (`e8a6d1219`, ) loads without freezing on Key 61 and XL.
4. **Overlay curves missing whenever the plane is not shown (standby, host-picture viewers)**: `T-125` verified only the wake (`m-093`, `m-095`); during standby the plane is off (`m-093` pre-state `plane46=fb=0`), so the curves are gone. Fix is `T-302`.
5. **Complete List UI v2 & cross-screen host-popup verification**: the duplicated list drivers `NativeListCells`, `choicelist::Session` and `native_play_list.h` are gone from the tree (grep 2026-12-04); `T-079` immediate apply & `Mod -> SELECT TARGET` empty-rows fix (`42b4c877`) verified on device; remaining: 0th pick/titles/wheel (`T-076`, `T-200`, `T-206`).
6. **Build official RC zips (`armv7` + `aarch64`), SHA-256 checksums, & clean ZIP installs**: Official `--release` RC zips rebuilt at `1f71d945` (`.hw-local/mpc-builds/rc-release-1f71d945/`, SHA-256 + `tested.json`, deployed & verified on Key 61 `885 MB RSS` & XL `417 MB RSS`, `T-171` & `T-195` closed, `m-091`); subsequent UI/skin fixes on `develop` (`9ea419f4` `ng/kbd` marker-strip & PZ SVF `[ ]` button + 8 px padding, `fde2b628` `lfoNativeFullEditor` opaque bg + `UNDO` dev log, `7547fc1d` + `c446ecda` app-wide UI-kit numeric box cleanup / 0 numeric dropdowns) ready for next `--release` RC rebuild; remaining: host-UI error indication if overlay fails.
7. **Resolve Key 61 preset/CPU outliers**: `-ffp-contract=off` is set on every audio library target under `core/` (grep 2026-12-04); remaining: close Key 61 vs offline preset level errors, finish the remaining 147 preset auditions, and run multi-track Key 61 CPU/RAM soak.
8. **Tame Key 61 `audioMasterUpdateDisplay` stalls, stale-page leaks & build `37 > 32` error output**: Reduce multi-second `audioMasterUpdateDisplay` host freezes (`7.4–11.2 s` ), decide 32- vs 37-tab handling (/`build-mpc.sh:346-354`), finish `Mod` `suspendNative` and LFO/Filter node reductions so Key 61 tab switches don't lag or flash wrong tabs.
9. **Batch-verify redesigned production screens & fix leftover skin bugs**: Verify `FX` (`11014b943`/`4ce4710f4`), `Env 1–6` (`5cfb07b38`), `Filter 1/2` (`f3645085e`), `Master/Voice`, `Mixer` stereo meters, `Macros`, `Mod`, and `Play` Phase 2 on both units; clean `LFO SMOOTH` label and `Macros` top content (no `Sub`-named definition is left in `skin/defs_play.json` and no `FilterExpand` in `skin/`, grep 2026-12-04).
10. **Public documentation, legal/naming hygiene & screenshot sync**: Finish `T-092` (virgin public repo export, dev-clutter exclusion, `main` branch protection); `docs/screens/*.jpg` refreshed from XL (`env`, `osc_d`, `lfo`, `master`, `filter`, `voice`, `fx`, `fx_splitter_lmh` 2026-12-04; `README`/`usermanual` clean `ee35c2e6`).

## Eszközön megnézendők (az owner végigjárja; a megjegyzés a tétel alá kerül)

### Listák (minden képernyő)

- [ ] T-206 [DEVICE] XL: with the one-popup skin open Mod SELECT SOURCE, Filter 1 MODEL and Play OSCILLATOR; done = each opens the drawer titled SELECT with populated rows and closes on a pick (Key 61 proven).
  - megjegyzés: 
- [ ] T-200 Key 61 + XL: turn the data wheel and press Enter on an open list and pick the first row once; XL also: open the LFO, RND, FX, Mixer, Master, Tuning and Voice lists; done = all work with populated rows (Key 61 lists proven).
  - megjegyzés: 

### Play

- [ ] T-058 Key 61 + XL: on Play turn physical Q-Link 4 (compact LFO RETRIG); done = the value steps through the six modes on both devices.
  - megjegyzés: 
- [ ] T-158 Key 61 + XL: Play SMOOTH: switch the LFO and recall a preset; done = the toggle, the time dial and the value follow each.
  - megjegyzés: 
- [ ] T-159 Key 61 (XL on approval): finger-test Play: Osc Select, ROUTE, the 40/56 px hitboxes, HZ|BPM|KEY, SMOOTH, SOURCE truncation, Q-frame/marker; done = every control reacts at the first tap and nothing else moves.
  - megjegyzés: 
- [ ] T-163 Key 61 + XL: Play ENV and LFO/RND selectors: turn Q10 (HZ/BPM/KEY), change the preset with a list open, navigate to an OFF module; done = each works with no stray write.
  - megjegyzés: 
- [ ] T-164 Key 61 + XL: turn Play Q9 and photograph; done = no stray host badge or frame overlap.
  - megjegyzés: 

### Osc

- [ ] T-017 Key 61 + XL: turn Q2 SOURCE on Sample, Granular, Spectral and Multisample; done = it steps the files (Wavetable and Sub stay unchanged).
  - megjegyzés: 
- [ ] T-025 Check the LFO D list on the device (SELECT TARGET page 2 proven on the Key 61); done = it opens with rows.
  - megjegyzés: 
- [ ] T-315 Mod SELECT TARGET group names are inconsistent on the Key 61: page 1 lists 'Osc 1, Osc 2, Osc 3', page 3 lists 'Oscillator 1..3' and 'Osc 4', while the pages are named Osc A..D (pictures .hw-local/mpc-perf/device-pass-2026-12-05/T-200-mod-target.png and T-025-target-page3.png); done = one name per oscillator, the same as the page tabs, no duplicate groups.
- [ ] T-026 Key 61: check LOAD SAMPLE / LOAD INSTRUMENT text (22), granular centering and the square panel look on an oscillator with a source type and no file; done = clean (compact Sub and its disabled controls proven).
  - megjegyzés: 
- [ ] T-134 Key 61 + XL: tap LOAD on an empty oscillator; done = the picker opens, a loaded file shows in the display, and cancelling writes nothing.
  - megjegyzés: 
- [ ] T-128 [DEVICE] XL (Key 61 later): listen to and probe the factory wavetables the wavetable-lab scored as jumpy; done = each is judged fixed, re-scored or listed in the report.
  - megjegyzés: 
- [ ] T-132 Key 61 + XL: switch Osc B to Osc C several times; done = the footer always reads OSC C once the page shows (Key 61 shows OSC C on a single switch).
  - megjegyzés: 

### Filter

- [ ] T-144 XL: PZ SVF editor: F2, delete a point, APPLY, project reload, OFF closure, and PZ SVF -> BACK -> MODEL (once opened an empty list; read the developer log); done = all work and MODEL lists its rows.
  - megjegyzés: 
- [ ] T-145 Key 61 + XL: Filter tab by hand: F1|F2|NOTE|VELO, Formant/Comb, OUT, Q-Links, project reload, curve edit by ear, LEGATO+GLIDE, TARGETS -> ADD TARGET, live x marker; done = each behaves and nothing stray moves.
  - megjegyzés: 

### Env / LFO

- [ ] T-139 XL: LFO Editor: look at the cleaned editor, TARGETS and Q-Link, and listen to CYCLE/LOOP LINK together; done = no overlap or bleed and the links are audible.
  - megjegyzés: 
- [ ] T-140 Key 61 + XL: LFO tab: Q-Links follow the selection, Play sync, state after project reload, EDIT active only on DRAWN; done = all four hold.
  - megjegyzés: 

### Mod / Macros

- [ ] T-154 Key 61 + XL: turn the physical Q-Links on Macros banks 1-4 and 5-8; done = each bank drives its four macros.
  - megjegyzés: 
- [ ] T-156 XL: long-press TARGETS on a control: 6+ row paging, ADD, X, Q-Link; done = all work with no stale write.
  - megjegyzés: 
- [ ] T-052 Key 61: play notes with a Mod slot and watch the live modulation dots, and measure the 7 extra reported handles into measurements.csv; done = dots move and the cost is recorded.
  - megjegyzés: 

### FX

- [ ] T-127 FX Hyper/Dimension header: the title is cut off to 'Hyper/Dimens' by the first dropdown (picture .hw-local/mpc-perf/device-pass-2026-12-05/T-127-hyperdim.png); done = the full title shows or the dropdown moves right, checked on the Key 61 (Flanger, Phaser, Reverb, Utility, Bode and Convolve displays proven clean).
  - megjegyzés: 

### Master / Voice / presetek

- [ ] T-036 [DEVICE] Key 61 + XL: Voice by hand: 6x8 grid drag, ActiveText, Q-bank/focus, presets, LFO/Noise-detune; done = all hold (STEP list and Percent/Rate list proven on the Key 61).
  - megjegyzés: 
- [ ] T-148 Key 61 + XL: Master KEY mode: muted start and the live-vs-sequencer split during playback; done = both hold on hardware.
  - megjegyzés: 
- [ ] T-150 Complete hardware auditioning of the remaining 147 factory presets (14 are signed off), groups by urgency: (1) three octave fixes: Punchy Pluck Bass (two octaves lower), Cosmic Teleport (now a little too deep: decide the octave by ear), Sub Drop Boom (one octave deeper); (2) level notes: Dirty Distortion Bass +2 dB, EMS Squelch Bass +2 dB, and the re-levelled Gritty Square Bass, Harmonic Sine Bass, Scream Filter Bass, Solid Sub, Sub Duo Octave, Sync Growl Bass, Alien Communication, Sonar Ping; (3) Fast Arp Bass rebuilt as a real arpeggio (hold one note, host playback running); (4) the 24 second-batch presets and the rest, not yet heard, loudest-change first; done when each preset has an ok or a fix on the device.
  - megjegyzés: 

### Host, gombok, Q-Linkek, szövegbevitel

- [ ] T-030 [DEVICE] XL: with the developer log on, place a curve point with a finger and press UNDO, then PZ SVF -> BACK -> MODEL, and read /tmp/synthyboy-dev.log; done = curve UNDO/REDO works and the open LFO / curve editor reloads its model after Parameter 4082, else fix (arm32/aarch64 compile and accept.sh of the content undo change still to run before push).
  - megjegyzés: 
- [ ] T-173 Key 61 + XL: native keyboard: MACROS rename, layers, outside-touch swallow, 40-character tail; done = all hold, then update mpc-expert.
  - megjegyzés: 
- [ ] T-178 XL: save a project with OFF modules and reload it; done = grey visuals, stopped animation, no write under Q-Link or touch, byte-identical chunk, no dirty *.
  - megjegyzés: 
- [ ] T-179 XL: run the two-instance Macros -> Osc -> Play transition; done = 0 stale frames.
  - megjegyzés: 
- [ ] T-184 XL: turn all 16 Q-Link knobs; done = OLED names, targets and LFO SMOOTH Q4/Q5 correct, no stray numbers.
  - megjegyzés: 
- [ ] T-188 Key 61 + XL: turn the physical VOLUME Q-Link; done = it moves the master volume with no jump.
  - megjegyzés: 
- [ ] T-192 Key 61: run 2-4 SynthyBoy tracks together; done = no Spectral start spike, the 4th track fits the RAM, the plugin-list scroll does not crash.
  - megjegyzés: 
- [ ] T-189 XL: open and load from a shared .xpl tile; XL + Key 61: USB mouse hotspot, z-order, click and wheel; done = all work.
  - megjegyzés: 
- [ ] T-190 XL pads (Full Level on and off) and Key 61 MIDI 72..98 key and pad: strike at several strengths; done = the measured velocities are in measurements.csv.
  - megjegyzés: 
- [ ] T-168 Key 61: check the Voice header focus chain by finger / data wheel, and record the tab y 24 -> 1 header move in skin-host-behaviour.md; done = focus works and the fact is written (Tuning button texts proven).
  - megjegyzés: 
- [ ] T-078 Key 61: finger-test touch swallowing on the 104 non-header definitions (macroCard, oscNativeTune, ...); done = none swallows a touch meant for a control under it, then generalize the HEADER_FORMS check or document the exception in docs/dsp-knowledge/.
  - megjegyzés: 
- [ ] T-194 Capture the release hero screenshots on Key 61 and XL and pick them (docs/release/); done = the chosen files are committed.
  - megjegyzés: 
- [ ] T-301 [DEVICE] Key 61: hold a note and change to a preset with a cold 256-frame wavetable; done = the old sound goes on clean until the swap and the new one then appears at once (effSetProgram a few ms, build 300..1200 ms in the developer log).
  - megjegyzés: 

### Fülre: a 2026-12-04-i motorváltozások

- [ ] T-213 [EAR] XL (tier high): listen to warped oscillators (Dist / Sync warps, held notes and chords) with the two stage 4x decimator against the build before; they sound 1.6 samples later; done = owner accepts, or the change is reverted.
  - megjegyzés: 
- [ ] T-214 [EAR] XL (tier high): listen to the 15 Dist / Quantize warps with band limit 2.0 (less aliasing on average, up to +6.2 dB on single Quantize, Linear Fold, Sine Fold, Sine Shaper notes); done = owner accepts, or the change is reverted (Sync / Flip / Mirror / Pulse: T-212).
  - megjegyzés: 
- [ ] T-215 [EAR] Key 61: listen to the 38 presets re-levelled for tier low with the effects on (Cosmic Drift Lead, Infinite Horizon, Hyper Dimension Pad, Metal Gong Strike, Glass Organ Tones, Bode Shifter Drone, EMS Squelch Bass); done = none jumps out, a jump is noted with name and direction.
  - megjegyzés: 
- [ ] T-216 [EAR] Key 61 + XL: play fast upward filter envelopes and sweep the cutoff knob; done = no zipper and no slow glide, or name the preset.
  - megjegyzés: 
- [ ] T-217 [EAR] Key 61 + XL: play long reverb / delay tails and a first note after 20 s of silence; done = no tail is cut and the effects are on at the first note, or name the preset.
  - megjegyzés: 

## Eszközmérések (eszköz és mérőeszköz kell; nem szemrevételezés)

- [ ] T-218 Device cost of the engine batches of 2026-12-04 (Key 61 and XL, A/B/A `tier_bench`): T-019 (decimator runs, two stage decimator, Spectral prefetch `SpectralVoice::setPrefetch`, pitch ratios `WtOsc::setPitchRatios`), T-020 (the libm timing report on the XL), T-021 (shared decimation), T-022 (smoother series, level blend), T-047 (idle CPU with the rack asleep), T-051 (mod value memo, Spectral external spectra). Done = one `measurements.csv` row per item and the switches that gain nothing are deleted.
- [ ] T-219 [m-129] The Key 61 runs the developer log build `develop-dadcbca8-armv7`: install a release build of develop when the owner wants the device back on a release package. (Preset name latency: 11.6 .. 12.4 s -> 5.6 .. 5.9 s (m-123) -> at most 230 ms (m-129); tool: `.hw-local/mpc-tools/preset-name-latency/measure.sh [--install PACKAGE_DIR]`, run live.)
- [ ] T-126 Key 61 FX CPU budget re-measurement: full 13-module `low` tier + `fx_cost_bench` (`m-082`, `m-085`) and 6 Limit/Phaser/Splitter presets under 35% budget vs `fx=all` (`m-092`, 0 over, `Mid Side Halo` max 88.01%) recorded; remaining: `kCompressor` post-limiter (`fx_budget.cpp`) & synthetic V1–V3 stacks against 35% budget (`docs/dsp-knowledge/fx-budget.md`).
- [ ] T-129 Benchmark `int16` vs `float` wavetable audio CPU (`6705e1e9` vs `4cb7934a`) A/B on XL (and Key 61) and record difference in `docs/dsp-knowledge/`.
- [ ] T-130 Key 61 256-frame wavetable RAM/perf checks: measure (1) `int16` per-voice A/B/A CPU, (2) cold build & `.sbwt` cache load times (and pick `cacheMaxBytes`), (3) host RSS with shared & 3× 256f tables, (4) click-free live table switch by ear.
- [ ] T-136 Listening comparison on Key 61 for 16-note Spectral chord tail notes under `900` vs `1700 us` start budget (`docs/dsp-knowledge/spectral-start.md:43,60`) and record chosen value.
- [ ] T-152 Measure Output stage single-read gain target (`b8fb6a12`) vs prior cost on Key 61.
- [ ] T-055 Measure audio-rate mod-matrix cost on Key 61 (`tier_bench`), then implement audio-rate pitch/cutoff modulation on XL.
- [ ] T-113 Test `numPrograms = 1` on Key 61 (`synthyboy_mpc.cpp:252`) to determine if host builds two-level grouped `PRESET` list from `.xpl` filenames (`docs/dsp-knowledge/skin-host-behaviour.md:139`).
- [ ] T-169 Probe Mouse Down delivery on transparent-only hit (`native_button_hit.png`) definitions on Key 61 so Header definitions collapse to one per role (`skin-host-behaviour.md`).
- [ ] T-172 Reproduce ~1m50s SynthyBoy load time from Sounds `INSTRUMENTS` grid on Key 61 (`skin-host-behaviour.md:140`) and record cause/limit.
- [ ] T-181 Break down XL post-flip overlay delay (`53.1 ms` -> target `<= 40 ms`) and collect Key 61 `guard-trace` latencies.
- [ ] T-182 Check Key 61 `overlay-status.txt` `markers_read_*` on Track view (plugin view `markers_read_*` recorded 2026-12-03; Track view needs manual exit from plugin editor).
- [ ] T-183 Measure whether host Q-Link touch popup dims underlying page (`HID`/`MIDI` or owner session).
- [ ] T-302 Rest picture in the host's primary framebuffer (owner, 2026-12-04): the overlay plane is on only while something animates; when it stops, the last picture is written into the host's primary buffer(s) and the plane goes off; a sentinel rewrites it after the host repaints (popup, flip, standby dim, there blurred at the host's brightness). Where: `shell-mpc/overlay/` (`rest_bake.h` new, `standby.h`, `page_detector.h`, `drm_linux.h`, `controller.h`). Done = on XL and Key 61 at rest plane `fb=0` and the curves show on the panel, in a raw primary-plane grab and during standby, a host popup covers them, motion brings the plane back with no flash; device numbers in `measurements.csv`; whether the web viewer shows them is measured and reported. (running: t302-rest-bake)
- [ ] T-191 Record Key 61 >0 dBFS (`+7.11 dB`) loopback audio to distinguish hardware converter clipping vs OS limiter and document.
- [ ] T-193 Measure `page_faults` on Key 61 `startbudget` runs to decide whether `mlock` is needed.
- [ ] T-198 Run Key 61 batch preset-load audio continuity & tap-to-first-note latency check (spinlock already removed in `shell-mpc/event_inbox.h:1-73`).
- [ ] T-040 Investigate/fix 6 preset outliers in Key 61 level sweep (Dyno EP, Lo-Fi Rhodes, Utility Width, Vintage Tine, Vocaloid, Lorenz). `Chorus::reset()` deterministic LFO phase test added & passing (`7d787625`, `core/tests/test_own_fx.cpp`); open: re-measure N>=5 shots on Key 61 at HEAD and decide with the owner (chorus phase/sync vs metering).
- [ ] T-041 Resolve shot-to-shot fluctuating presets (Lo-Fi Rhodes 5.2 dB, Spectral Vowel Freeze 3.2, etc.) in leveller or engine while keeping un-limited `-0.55 dBFS` chord margin. Offline cause found (free-running Chorus LFO and per-note RNG of rlfo/Spectral/Granular, `fx_effects.h:270`, `voice.cpp:336`); open: re-measure N>=5 shots on Key 61 at HEAD and decide with the owner (chorus phase/sync vs metering).
- [ ] T-042 Identify and eliminate constant Key 61 level drift vs offline table (`Vowel Table Lead +2.0`, `Frozen Aurora +1.7`, `Vocaloid Lead -2.5 dB`) to within `0.5 dB`. Offline part done (Vocaloid Lead depends on host BPM through delay.sync; others see T-013 level shifts); open: Key 61 measurement at HEAD with fixed 120 BPM.
- [ ] T-043 Identify cause of `Pitch Drop 808` first v64 hit `4.25 dB` vs subsequent `6.09 dB` after load (`master.volume` ramp vs first-hit initialization). Offline part done (Vocaloid Lead depends on host BPM through delay.sync; others see T-013 level shifts); open: Key 61 measurement at HEAD with fixed 120 BPM.

## Kód, dokumentáció, döntések (eszköz nélkül)

- [ ] T-314 The 40 LFO pick host parameters get the names "FX Band 4 Select n" (shell-mpc/synthyboy_mpc.cpp effGetParamName: `isFxBandsOffset` in native_ui_params.h spans to kNativeText, so the band branch shadows the isLfoPickOffset branch). Done = isFxBandsOffset ends at kLfoPick, the names come from nativeui::lfopick::kNames, doc/host-parameters.md regenerated, the LFO pick write and props paths checked for the same shadowing.
- [ ] T-240 Rebuild the tests and checks around today's expected behaviour (owner, 2026-12-04): Phase 1 done: compat and dead-shell tests deleted, one source for the preset count and the host layout pins, orphans registered or deleted, `testing.md` has the table "Which check runs when". Phase 2 done: parallel runner (dev log path `MPCKIT_LOG_FILE`, per-arch `build-native-<arch>`, timing cases serial with label `timing`, Python tests one ctest entry per file, `accept.sh` jobs and `build-mpc.sh` gates side by side). Phase 3a done: every test that failed on develop passes or is deleted, no test carries `known_failing` any more (skin_sync passes since T-230); the unsourced pins have their source in a comment or a measurement row, four are in T-280. Remaining: phase 3b, the 16 reference-copy tests and the 12 untargeted tests one by one, each kept limit names its source (m-NNN, commit, spec); T-272 (one full native run and `accept.sh` on the owner's signal); done when each expected behaviour has one targeted test, no test is flagged, and a full run before push is part of the push step. Items T-241..T-249 come from phase 1.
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
- [ ] T-221 [also covers the dense host list (T-111): the Q-Link knobs on the re-created SynthyBoy tracks (owner replaced them on the Key 61 and the XL, 2026-12-05) were not watched on a device; offline the skin and Q-Links.json references are proven by name (11710 references, 0 mismatches) and the validator checks every Q-Link value against the host count] [m-122: the host-drawn controls reach the new values through the host's own re-read after a program change, so no `audioMasterAutomate` reporting is needed for them] Open only: the host Q-Link overview after a program change was not captured. Done = captured on the Key 61 (new Q values and names after the host's re-read, no plugin refresh), result in `measurements.csv`.
- [ ] T-223 The display thread reports on a fixed 100 ms grid without a wake (`shell-mpc/kit/display_thread.h:57-71`; active and idle period both 100 ms, `synthyboy_mpc.cpp:3685-3686`), so what a page switch publishes waits 0..100 ms (estimate: 50 ms mean of the 250..890 ms tab latency `m-081`). Done = a short period (or a wake) for a second after a publish, measured on the Key 61.
- [ ] T-224 [OWNER] State and preset text writes all 2784 keys while a factory preset differs from the defaults in 60 on average (max 132): 54 kB per preset and per project chunk, 9.9 MB of presets, 1.8 ms parse (`core/src/state.cpp:1326-1349`; the reader already starts from the defaults). A sparse format cuts these about 20 times but freezes the defaults at release (a changed default then needs a version step). Decide; done = decision recorded, and if sparse: writer, regenerated presets, golden tests.
- [ ] T-225 Duplicated start-up work per instance (audit 2026-12-04): every layout view is constructed twice (`publishReadoutTargets` `synthyboy_mpc.cpp:3580` and the overlay's `buildViews` `overlay/controller.h:152`); `preparePlayPresentation` builds five UI models on the host thread at construction, `effSetProgram` and `effSetChunk` (`:3871`, `:4270`, `:5749`); the constructor repeats 2784 `setParam` calls for defaults the engine already holds (`:3859`); the preset index check calls `std::filesystem::relative` per file and hashes the listing twice (`program_list.h:262-283`), once per instance. Done = each is done once per process or moved off the host thread, with the `open_ms_detail_*` values of the Key 61 before and after in `measurements.csv` (they exist in the status file, no row records them).
- [ ] T-226 Leftovers of older designs to delete (first release, nothing needs compatibility; audit 2026-12-04, file:line in the session report): the internal id layout of `host_param_map.h` (engine head, the nine reused `sub.*` slots, engine tail: after the host list compaction of T-111 the host no longer sees it, so the plugin could address engine parameters by engine index alone); 14 inert `sub.*` keys (9 reused as `osc4.*` host slots) and 4 `oscN.sample.loop_link`; the capability masks for several engines (`engine_caps.cpp`); the "legacy table order" pass of the modulation destinations (`modulation.cpp:81-91`); retired slots and ordinals kept "so numbers stay" (`native_choice_list.h`, `native_text.h`, `native_osc_controls.h`, `native_ui_params.h`). Done = each is deleted with its tests green, or has a written reason to stay.
- [ ] T-312 Engine parameters not on the host list lost host automation (owner decision, T-111): 2446 engine keys (`mod01..64`, `fxi*`, `osc*`, `lfo`, `env`, effect modules); the Play proxies and Q proxies are the host route to the ones that matter. Done = owner confirms after a Key 61 session that no needed automation lane is missing, or names the keys to append to `shell-mpc/host_list.inc`.
- [ ] T-315 TSan (scripts/test-sanitizers.sh tsan, 2026-12-05, Mac arm64) reports 20 data races in synthyboy_test_threads: `WtOsc::ensureMorphBuf` (wt_osc.h:1032, from `OwnEngine::ensureVoiceResourcesSync` own_engine.cpp:375) reads `morphBuf.empty()` while `WtOsc::clearState` (wt_osc.h:986, from `Voice::start` voice.cpp:381) move-assigns it; fix the ownership (one thread owns the vector) or prove it benign; done when `scripts/test-sanitizers.sh tsan` passes.
- [ ] T-227 Small per-call costs (audit 2026-12-04; microseconds, do after the items above): the start-up record times every dispatcher call in release (`synthyboy_mpc.cpp:4122-4148`); `setParam` by id does a binary search where the index is known (`:6665`), string key lookups on polled paths (`nativeLfoInfo` `:2040`, `filterN.style` in every engine `effGetParamDisplay` `:4084`, `isPassiveFilterDial` `:3933`); `buildStateChunk` copies the 54 kB text five times and a preset load scans it three times (`:3983-3999`, `output_stage.h:65-95`). Done = `setParamAt (index)` and static indices, the record stops at the first audio block, one pass over the chunk.
- [ ] T-249 `tools/param-audit` has no verdict: exit code always 0, verdict script and baseline deleted (cef5982d7); a `--quick` scan (2026-12-04, 1021 of 1056 keys) printed 7 DEAD (`fx.order.16`, `reverb.force_enable`, `osc1.remap.fall`, `osc3.remap.fall`, `compressor.limit_latency_comp`, `fxi01.p22`, one more) and 14 UNSUPPORTED, rest ALIVE/EXEMPT; done when DEAD keys not in `exemptions.tsv` fail a registered test, or the tool and `exemptions.tsv` are deleted.
- [ ] T-271 The plugin writes other fixed `/tmp/synthyboy-*` diagnostic files (overlay status, switch files, `synthyboy-mpc-status.txt`, layer-block default path) that two concurrent plugin loads share (write-only for the tests, same content); and two runs of `accept.sh` or of `build-mpc.sh --arch X` in one checkout share their trees; done when each path is overridable per process like `MPCKIT_LOG_FILE` or the runs take a lock.
- [ ] T-280 UNSOURCED-PIN, the literals with no source left (T-240 phase 3a looked for every one: git log -S, measurements.csv, docs): (1) `core/tests/test_own_fx.cpp:180` reverb offset 8.3 dB, measured on the former engine, the oracle tool and QUESTIONS.md row 14 are gone (guards the reverb level against the table of docs/engine-spec/06-effects.md 9.5; needs a Mac render of the six reverb types against the table, row in measurements.csv); (2) `core/tests/test_own_diode_probe.cpp:111,:143` tolerances 0.5 % and 0.5 dB (needs the spread of the same checksums on x86-64, arm32 and arm64 builds); (3) `tools/preset-render/preset_render.cpp:58-60,:471` kSilentDb -90, kClipLimitDb 3.0, kNotSilentDb -60 and the median +-8 dB (needs the noise floor of a silent note and the spread of the factory levels, rows in measurements.csv); (4) `shell-mpc/overlay/tests/gpu_backend_host.cpp:863` `g <= 2500` ms (one poll of the nogpu file, kPollMs 1000, plus the fake helper start: needs the printed value of `g` on the fake clock). Done = each literal cites a measurement id or is derived, or its check is deleted.
- [ ] T-293 font heights as raw TUI heights: `fx_panel.subtab_font_height` 18.0, `mod_row.font.amount` 33.5, `selector.dropdown.size.44` font_em 22 (hand-snapped in 1f06ddae5 / 1f71d945e; 18.0 is not a whole em of `font.host.height.per.em`); decide the rule that produces them (em tokens or one list of snapped heights) and apply it to the unregistered definitions too; done = no hand-snapped height outside a token.
