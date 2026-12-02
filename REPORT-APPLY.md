# Docs Audit Apply Report (`agy/docs-apply`)

- **Branch:** `agy/docs-apply` (based on `develop` `9efa78ca1`)
- **Audit source:** `.claude/worktrees/agy-docs-audit/REPORT.md` (read-only)
- **Commits:**
  - `92a7901cf` — `docs: delete verified obsolete docs and retire test_docs_release`
  - `271d4868c` — `docs: merge perf/fx-budget into dsp-knowledge and measurements`
  - `dafca5726` — `docs: merge WAVETABLE-PACK into usermanual/factory-content`
  - `4739b41f7` — `docs: merge ui-map/README into ui-components/screens/README`
  - Plus this report commit (`REPORT-APPLY.md`)

---

## 1. `DELETE-OBSOLETE` Items (10 / 10 Done)

Each file was opened and verified against repository code/assets and `git grep` before deletion.

1. **`docs/release/CHANGELOG-draft.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: L6/L37 state `72` wavetables (`86` `.flac` in `content/factory-wavetables/`); L6/L65 state `3` oscillators + `Sub` (`param_table.cpp:1046` has `osc4.*` / `2784` params, `overlay_layout.json` has `osca..oscd`, `oscnoise`); L38/L41 state `160` presets / `v4` / `2637` params (`184` `.sbpreset` files, `kStateVersion = 6`, `kCount == 2784`); limiter default self-contradicts (L42 enabled by default vs L54 off); L46 has backward-compat prose; L80 links nonexistent `../ui-components/modulations-page.md`; cites 8+ deleted docs/scripts.
   - References updated: `scripts/tests/test_docs_release.py` deleted and `shell-mpc/accept.sh:335-336` updated (`92a7901cf`). `TODO.md:239` left unedited (listed below).

2. **`docs/release/SOUND-SET-CATEGORIES.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Marked `"Proposed for review"`; Python check across all `184` preset rows confirmed `0` mismatches against `scripts/factory-preset-categories.json` (and published in `docs/usermanual/factory-sounds.md`).
   - References: Only cited by `docs/release/CHANGELOG-draft.md:36` (also deleted).

3. **`docs/release/SOUND-SET-SURVEY.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Surveys `112` presets / `2637` params claiming 0% use of `sub`, `osc3`, `filter2`, `eq`, `compressor`, `flanger`, `convolve`; disproved by `184` `.sbpreset` files in `content/presets/` (`eq.on=44`, `osc4.on=14`, `convolve.on=9`, `filter2.on=9`, `osc3.on=8`, `compressor.on=7`, `flanger.on=3`); L245 cites deleted `scripts/factory-preset-levels.json` and `scripts/tune-preset-levels.py`.
   - References: None in live repo.

4. **`docs/release/OUTPUT-LEVEL.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Completed 2026-11-20 implementation spec (`kMakeupGainDb = 0.0f` in `core/include/synthyboy/output_stage.h:47`, `tierTrimDb` in `shell-mpc/synthyboy_mpc.cpp:314,4032`, `voiceCountGain` in `core/engine-own/own_engine.cpp:2200`); cites dead `OUTPUT-LEVEL-TABLE-2026-11-20.md` and deleted `LEVELLING-STOCK-2026-11-19.md`, `SOUND-FIXES-1.md`, `PRESET-LEVEL-CONVENTIONS-2026-11-19.md`, `VOICE-COUNT-GAIN-SPEC.md`, `scripts/stock-level-targets.json`, `scripts/level-to-stock.py`. Documented in `docs/MPC.md` (`## Output level`) and `docs/usermanual/quality-and-devices.md:110-112`.
   - References updated: Removed `docs/release/OUTPUT-LEVEL.md` references in `docs/MPC.md:642,645` (`92a7901cf`). `CHANGELOG-draft.md:46` deleted.

5. **`docs/release/DEVICE-CHECKLIST.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Stale 2026-11-17 checklist citing `72` wavetables (L92, L122), `160` presets (L100), `Spectrum n` (L106), and deleted docs/scripts (`SOUND-SET-BATCH-1.md`, `OPEN-QUESTIONS.md`, `macro-names.md`, `STATE-2026-11-17-pause.md`, `reviews/work-pointer-panel.md`, `xl-teszt-lista.md`, `xl-tier-bench.md`, etc.); superseded by `TODO.md` and `docs/usermanual/en/device-checks.md`. *(Minor report discrepancy noted: the string `2637` did not appear in `DEVICE-CHECKLIST.md`, though all other obsolescence evidence held.)*
   - References updated: `docs/dsp-knowledge/mpc-host-scripting.md:34,37,67` updated to point to `docs/MPC.md` / unverified hardware status (`92a7901cf`). `TODO.md:80,118` left unedited (listed below).

6. **`docs/release/OPEN-QUESTIONS.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Line 20 (`A13`) claims `"the package has no .xpl presets"` while `scripts/build-mpc.sh` generates `184` `.xpl` files by default (`xpl_presets="xl"`), and line 3 points to deleted `DEVICE-CHECKLIST.md` and `TODO.md`; superseded by `TODO.md` and `docs/usermanual/en/device-checks.md`.
   - References: `TODO.md:117,121` left unedited (listed below). Historical mention in `docs/MPC.md:360` (a past build log summary without path prefix) left intact.

7. **`docs/release/VOICE-COUNT-GAIN-SPEC.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Done 2026-11-19 implementation brief (`SYNTHYBOY_HAS_VOICE_COUNT_GAIN 1`, `kVoiceCountAlphaDefault = 0.5f` shipped in `core/include/synthyboy/engine.h:247-255`, `core/engine-own/own_engine.cpp:2200`, tested in `core/tests/test_own_voice_count_gain.cpp`); L12 references removed `Engine-vital`; L3/L39 cite deleted `LEVELLING-STOCK-2026-11-19.md` and `scripts/level-to-stock.py`.
   - References: Remaining occurrences are only C++/CMake comments and `#if !defined(SYNTHYBOY_HAS_VOICE_COUNT_GAIN)` fallback strings (`core/` and `tools/`), left untouched because no build was permitted (listed in Section 5).

8. **`docs/dsp-knowledge/static-backgrounds.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: Contains zero device visual evidence (L28-29); claims committed `overlay_bg_*.png` files exist in `skin/` (`0` exist); cites removed background-generator scripts (L20-25); duplicates `docs/dsp-knowledge/skin-host-behaviour.md:30-33`; omitted from `docs/dsp-knowledge/README.md`.
   - References: None in repo.

9. **`docs/release/COVERAGE-MATRIX.md`** — **DONE (deleted in `92a7901cf`)**
   - Verified claims: 9-line empty table of zeros untouched since `27e711cc5`.
   - References: None in repo.

10. **`docs/ui-components/native-smooth-indicator.md`** — **DONE (deleted in `92a7901cf`)**
    - Verified claims: 10-line stub (`27e711cc5`) asserting there is no Smooth component; superseded by `docs/ui-components/active-text.md` and `docs/ui-components/on_off_label.md`, with `on_off_smooth_110x22_on.png` / `on_off_smooth_110x22_off.png` built by `components/native/level/level.py:794` and wired in `skin/defs_play.json:3065-3066,3212-3213`.
    - References: None in live repo.

---

## 2. `MERGE` Items (3 / 3 Done)

1. **`docs/perf/fx-budget.md` -> `docs/dsp-knowledge/fx-budget.md` + `docs/measurements/measurements.csv`** — **DONE (`271d4868c`)**
   - Added 9 unique Key 61 calibration rows (`m-031`..`m-039`) to `docs/measurements/measurements.csv` with device, condition, method, and evidence filled from `docs/perf/fx-budget.md:23-40` (existing rows `m-005`..`m-008` for multiband Limit compressor, chorus, phaser, and delay summary were not duplicated).
   - Regenerated `docs/measurements/README.md` (`39` rows) via `python3 scripts/build-measurements.py`.
   - Merged unique `Quality::fxBudgetPct` / `fx_budget.cpp` / `IEngine::fxBudgetStatus` / `device_profile.h` / `tier_bench` pointers, a `## Calibration` table referencing `m-005`..`m-008` and `m-031`..`m-039` (plus unmeasured placeholder policies), and open checks (`perf/fx-budget.md:48-49`) into `docs/dsp-knowledge/fx-budget.md` without duplicating `quality.h` rule prose or inlining new measured numbers.
   - Updated `docs/perf/README.md:253` to point to `docs/dsp-knowledge/fx-budget.md`, and deleted `docs/perf/fx-budget.md`.

2. **`docs/release/WAVETABLE-PACK.md` -> `docs/usermanual/factory-content.md`** — **DONE (`dafca5726`)**
   - Verified all `86` FLAC files in `content/factory-wavetables/` (`contentpack.json` + FLAC `STREAMINFO`: 16-bit mono 44.1 kHz, `2048` samples/frame; `70` x 256f, `12` x 64f, `2` x 48f, `1` x 32f, `1` x 31f; `17,450,459` B audio / `17,470,585` B with `contentpack.json`).
   - Replaced the stale 12-row Analog / 64-frame catalogue in `docs/usermanual/factory-content.md` with all `86` tables (`Analog` 26, `Digital` 12, `Spectral` 12, `Vocal` 12, `Metallic` 12, `Noise` 12) and true frame counts from disk. Fixed leftover 64-frame prose in `Triangle To Saw` (`(frame 63)` -> `(frame 255)`) and `Diphthong Series` (`of eight frames each` -> `of 32 frames each`, verified against `content-src/wavetables/Vocal/diphthong_series.json`).
   - Merged format/levelling/mip/metallic notes, removed `docs/release/WAVETABLE-PACK.md` references from `docs/usermanual/factory-content.md:36` and `docs/CONTENT-PACKS.md:29`, omitted Peak/Harmonic/DC QA metrics and internal sound-set suggestions, kept public text free of disallowed Vital/Serum references (only the permitted `clm` import-format mention on line 225 remains), and deleted `docs/release/WAVETABLE-PACK.md`.

3. **`docs/ui-map/README.md` -> `docs/ui-components/screens/README.md`** — **DONE (`4739b41f7`)**
   - Added the `Page logic (shell-mpc/overlay/)` column (`play_view.h`, `play_osc.h`, `play_env_lfo.h`, `macro_ui.h`, `osc_ui.h`, `osc_model.h`, `osc_page.h`, `osc_spec_page.h`, `env_ui.h`, `lfo_ui.h`, `lfo_layout.h`, `fx_ui.h`, `fx_editor_model.h`, `mixer_ui.h`, `filter_ui.h`, `filter_geometry.h`, `scalar_curve_ui.h`, `mod_ui.h`, `mod_model.h`, `mod_rows_page.h`, `master_ui.h`, `voice_ui.h` — all verified present in `shell-mpc/overlay/`) and `tabName` / `overlay_layout.json` / missing-capture notes into `docs/ui-components/screens/README.md`, and deleted `docs/ui-map/README.md`.

---

## 3. Doc Tests & `shell-mpc/accept.sh`

- **`scripts/tests/test_docs_release.py`** — **DONE (deleted in `92a7901cf`)**
  - Every test in `test_docs_release.py` read `docs/release/CHANGELOG-draft.md` (deleted) and `docs/release/HISTORY-by-week.md` (already missing on `develop`), leaving nothing valid to check.
- **`shell-mpc/accept.sh:335-336`** — **DONE (updated in `92a7901cf`)**
  - Removed `scripts/tests/test_docs_release.py` from the `python3 -m unittest` invocation on line 336 and updated its adjacent comment/failure text (`# the document of the MPC...`). No other lines in `shell-mpc/accept.sh` were edited.

---

## 4. Intentionally Skipped (Out of Scope)

- All **81 `FIX`** items in the audit report (including non-merge `FIX` issues inside `docs/dsp-knowledge/fx-budget.md`, `docs/usermanual/factory-content.md`, `docs/ui-components/screens/README.md`, `docs/MPC.md`, `docs/CONTENT-PACKS.md`, `docs/perf/README.md`, and `docs/dsp-knowledge/measurement.md:43`).
- Both **`UNSURE`** items (`docs/release/preset-todo.md`, `docs/synthyboy-eq-lwq-handoff.md`).
- **Section prunes 14–15** (`docs/ui-components/screens/*.md` / `docs/MPC.md:876`, `docs/PARAMETERS.md:3224-3242`, `docs/QUALITY.md:12-29`, `docs/ui-components/kepes-katalogus.html:299-670`, `docs/dsp-knowledge/native-text-entry.md:144-204`).
- **`TODO.md`** edits (forbidden by task instructions; lines listed below).

---

## 5. `TODO.md` Lines That Must Change (and Other Unchanged Mentions)

### `TODO.md` lines mentioning deleted/merged files or retired tests (do not edit here)
- `TODO.md:72`: mentions `docs/ui-map/` and `docs/ui-map/README.md` (merged into `docs/ui-components/screens/README.md`).
- `TODO.md:80`: mentions `docs/release/DEVICE-CHECKLIST.md` (deleted; superseded by `TODO.md` and `docs/usermanual/en/device-checks.md`).
- `TODO.md:117`: mentions `docs/release/OPEN-QUESTIONS.md` A5–A6 (deleted).
- `TODO.md:118`: mentions `docs/release/DEVICE-CHECKLIST.md` (deleted).
- `TODO.md:121`: mentions `docs/release/OPEN-QUESTIONS.md` A11 (deleted).
- `TODO.md:239`: mentions `docs/release/CHANGELOG-draft.md` (deleted; `INSTALL.md` wavetable count issue remains open).
- `TODO.md:244`: mentions `docs/release/` and `scripts/tests/test_docs_release.py` (obsolete release docs and `test_docs_release.py` removed; `preset-todo.md` remains `UNSURE`).
- `TODO.md:245`: mentions `docs/ui-map/` (now merged & deleted; `docs/perf/README.md` remains).
- `TODO.md:247`: mentions `scripts/tests/test_docs_release.py` and `docs/release/HISTORY-by-week.md` (test retired).
- `TODO.md:260`: mentions `docs/release/HISTORY-by-week.md` and `test_docs_release.py` error (retired).

### Other non-doc / pre-existing references left untouched (no C++ builds run)
- `core/engine-own/fx/fx_budget.h:1`, `core/include/synthyboy/quality.h:109`, `core/tests/test_own_fx_budget.cpp:29`: comments cite `docs/perf/fx-budget.md` (moved to `docs/dsp-knowledge/fx-budget.md`).
- `core/engine-own/dsp/simd.h:68`, `core/engine-own/voice/voice.h:178`, `core/include/synthyboy/engine.h:251`, `core/tests/CMakeLists.txt:297`, `core/tests/test_own_voice_count_gain.cpp:1,32-36`, `tools/param-audit/test_param_semantics.cpp:610`: comments and `#if !defined(SYNTHYBOY_HAS_VOICE_COUNT_GAIN)` strings cite `docs/release/VOICE-COUNT-GAIN-SPEC.md` (alongside other already-purged `docs/release/*` comments tracked by `TODO.md:243`).
- `.agents/skills/synthyboy-mpc-ops-build/SKILL.md:40`: negative prohibition (`Do not create copies in docs/ui-map, ...`) left intact.
- `docs/MPC.md:360`: historical Round 13 summary mentions `` `OPEN-QUESTIONS.md` `` without path prefix; left intact.
- `docs/dsp-knowledge/measurement.md:43`: pre-existing dead link `../ui-map/bold-cut-mac-audit.md#overlay-work-per-update` (`FIX` item 77, out of scope).

---

## 6. Verification Commands and Results

1. **Doc unit tests:**
   *(Note: `scripts/tests/test_docs_release.py` was deleted per item 3.)*
   Command: `python3 -m unittest -v scripts/tests/test_docs_mpc.py scripts/tests/test_docs_mpce_pads.py`
   ```text
   test_benchmark_switches_documented (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_device_measurement_of_2026_11_13 (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_every_section_has_text (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_exists_with_one_title (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_final_measurement_and_tier_low_list (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_heavy_patch_ran_four_unison_voices (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_host_behaviour_separates_observed_from_unverified (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_measured_numbers_only_in_the_device_observations (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_no_placeholders (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_project_save_and_load_is_an_observation (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_relative_links_resolve (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_repository_paths_in_backticks_exist (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_sections_in_order (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_terms_present (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_tier_low_section_lists_the_changes (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_unison_cap_measurement_and_conclusions (scripts.tests.test_docs_mpc.MpcDocTests) ... ok
   test_five_recipes_complete (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_gen1_vs_gen2_comparison_table (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_no_private_paths (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_official_akai_manual_citations (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_plugin_side_facts_documented (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_required_major_sections (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_single_top_level_heading (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok
   test_to_confirm_on_device_section (scripts.tests.test_docs_mpce_pads.MpcePadsDocTests) ... ok

   ----------------------------------------------------------------------
   Ran 24 tests in 0.030s

   OK
   ```

2. **Measurements regeneration check:**
   `scripts/build-measurements.py` has no `--check` CLI flag; ran `python3 scripts/build-measurements.py` followed by `git diff --exit-code`:
   ```text
   wrote 39 rows to docs/measurements/README.md
   ```
   `git diff --exit-code` exited `0` (generated output matches committed `docs/measurements/README.md`).
