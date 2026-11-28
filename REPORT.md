# Documentation Refresh Report (2026-11-28, branch `agy/md-refresh`)

Base commit: `34b26e94` (`origin/develop`). No build or test was run (documentation-only pass; only `*.md` files modified; `CLAUDE.md` symlinks and `theme_tokens.h` / `check-tokens.py` lines left untouched).

## 1. Summary of Changes by File

| File | What changed (removed / corrected / merged) | Justifying source (`file:line` / commit) |
|---|---|---|
| `AGENTS.md` | Removed deleted `scripts/header-skin.py` reference and past-tense history (`are removed`); removed deleted `docs/review/OVERLAY-CONTROLS-REMOVAL-2026-11-27.md` and `docs/review/BUTTON-MUTATION-AUDIT-2026-11-27.md` citations; updated `MenuOverlay` rule from false general claim to research verdict. | `d8588a16`, `git ls-files docs/review/`, `docs/review/HOST-LIST-RESEARCH-2026-11-28.md` §6 |
| `TODO.md` | Merged line 219 (list panel ground/dimming/title) into line 5 open sub-item (1), noted `07eabc09` `FromGesture` button fix under (2), removed dead branch marker `agy/list-levels` (kept `ng/listpanel`); clarified `SDK` prefix on line 6; updated line 8 (`MenuOverlay` / `Show Overlay` choice-list migration complete in skin, awaiting device verification); merged line 9 (WARP two-level list) into line 217 (`shell-mpc/warp_choice_groups.h`, `113a8353`, `07eabc09`, kept Key 61 failure facts + XL condition + `fut: agy/warp-apply`); removed false `"a fejléc-generátor már tudja: \"list\": true"` on line 11 (`components/native/header/header.py` `"list": true` is catalogue rendering); replaced history `"a generátor megszűnt"` on line 16 with present tense and updated line 17 from `"két overlay-jel"` to `ListOpen`; removed deleted `docs/review/{NATIVE-COMPONENT-FIDELITY,NATIVE-SCREENS-VS-OLD,BUTTON-MUTATION-AUDIT,FX-SCREEN-REVIEW,MASTER-VOICE-UI-REDESIGN,PLAY-PHASE2-PLAN}-*.md` and `docs/ui-map/voice.md` paths on lines 37, 40, 42, 44, 49, 55, 56, 71 (and dead branch `ng/play2`); updated line 211 (`check_alias_rules` + skin fixes merged in `1e07a83c`, MORE on Key 61 open); updated line 212 (`find_label_covers` error rule merged in `1e07a83c`, remaining open items = `COVER_ALLOWLIST` 4 deferred cases + `Native Osc Message` / `LOAD A/B/C` 5 px overlap, removed dead `fut: agy/label-overlap`). Line 221 (`theme_tokens.h` / `check-tokens.py` / `fut: agy/theme-runtime`) left untouched. | `07eabc09`, `113a8353`, `8753e7c9`, `1e07a83c`, `d8588a16`, `git branch -a`, `grep -c MenuOverlay skin/*.json` (0), `scripts/validate_synthyboy_skin.py:264-274,335,433,567`, `docs/review/LABEL-OVERLAP-AUDIT-2026-11-28.md:6-13`, `docs/review/OSC-MORE-EMPTY-2026-11-28.md` |
| `README.md` | Replaced broken `[Development history](docs/release/HISTORY-by-week.md)` link with `[Release changelog](docs/release/CHANGELOG-draft.md)`. | `git ls-files docs/release/*` |
| `THIRD_PARTY.md` | Removed deleted `docs/ui-design/12-decisions.md`, `docs/ui-design/13-new-keys.md`, and `scripts/audit-serum-import.py` references (kept `owner decision Q33/Q23` and gitignored `tests/serum-presets` test note). | `git ls-files docs/ui-design/`, `git ls-files scripts/` |
| `.agents/skills/wavetable-lab/SKILL.md` | Removed deleted `scripts/gen-wavetable-docs.py` command and workflow step. | `git ls-files scripts/` |
| `tools/xl-commit-shim/README.md` | Replaced `"from the generated skin layout"` with ``from `view_marker_pairs.h` ``. | `tools/xl-commit-shim/view_marker_pairs.h` |
| `docs/ARCHITECTURE.md` | Removed deleted `docs/ui-design/WP123-REPORT.md`, `WP48-REPORT.md`, `macro-names.md`, `13-new-keys.md`, and `scripts/gen-params-doc.py`, plus Vital engine comparison sentence in §3.8 (`engine-own` is sole engine behind `IEngine`). | `git ls-files core/`, `git ls-files docs/ui-design/`, `git ls-files scripts/` |
| `docs/RELEASE.md` | Removed deleted `--dump-tool`, `XPL_PATH_MODE`, `Presets-k61/`, and `scripts/mpc-fix-xpl-paths.py` usage/notes; documented actual `scripts/build-mpc.sh --xpl-presets` behaviour copying `content/mpc-presets/` into `Presets/`. | `scripts/build-mpc.sh:10,27`, `git ls-files scripts/` |
| `docs/MPC.md` | Removed 31 broken backticked repo paths checked by `scripts/tests/test_docs_mpc.py` (deleted `docs/release/{CPU-REVIEW-*,AUDIBLE-CHANGES-ROUND-13,TIER-LEVEL-COMPENSATION}.md`, `scripts/mpc-fix-xpl-paths.py`, `scripts/bench-profile.py`, `scripts/render-ui-gallery.py`, `scripts/guard-trace-correlate.py`, `scripts/build-arm32-test.sh`, `scripts/tests/test_{mpc_skin_overlay,gen_xpl_presets}.py`, deleted `shell-mpc/**/tests/*.cpp`, `docs/ui-components/used-selector.md`, and backticks around SDK `docs/ui-reference.md`); removed deleted `95_subtabs.py`, `82_play.py`, `83_pages.py`, `"variant": "overlay"`, `F1 Model`, `XPL_PATH_MODE`, and `"generated skin"` (`test_docs_mpc.py` assertions `"stock MPC app"`, `"30 pages"`, `"by ear"` preserved). | `scripts/build-mpc.sh:7-8,27`, `scripts/tests/test_docs_mpc.py`, `git ls-files skin/ scripts/ shell-mpc/ docs/` |
| `docs/perf/README.md` | Removed deleted `docs/plans/perf-measurement.md`, `docs/perf/baseline-k61.json`, `docs/perf/baseline-xl.json`, `docs/perf/{sections,modules}-*.md`, and `scripts/perf-gate.py` citations while keeping metric threshold tables. | `git ls-files docs/perf/ docs/plans/ scripts/` |
| `docs/ui-components/README.md` | Removed contradictory HTML-generator sentences (`catalog_sections`, `"A HTML generált fájl; közvetlenül ne szerkeszd"`, generator discovery paragraph) and updated `"korábbi ... törlődött"` phrasing to present tense while keeping the `TODO` note on `build_titled_selector` default `popup`. | `docs/ui-components/README.md:41,43`, `d8588a16`, `components/native/selector/selector.py:642,661` |
| `docs/ui-components/header.md` | Removed deleted `scripts/header-skin.py` and `"is removed"` history, `skin-osc.json`, deleted overlays `lfoNativeChoiceDrawer1/2` and `fxNativeHeaderRack` `"two overlays"`, replacing with `ListOpen` plugin list triggers verified in skin definitions. | `d8588a16`, `skin/defs_lfo.json:14355-14394`, `skin/defs_fx.json:840-895` |
| `docs/ui-components/filter_selector.md` | Replaced stale `Show Overlay` / deleted `filterNativeChainChoices` description with `filterNativeChain` `ListOpen` Button behaviour. | `skin/defs_filter.json:115-125` |
| `docs/ui-components/LOGGING.md` | Removed deleted `shell-mpc/callback_stats.h` table row. | `git ls-files shell-mpc/` |
| `docs/ui-components/env-graph.md` | Replaced deleted `shell-mpc/ui/env_screen.h` and `play-env.png` with `EnvUi` (`shell-mpc/overlay/env_ui.h`) and `docs/screens/play.jpg`. | `shell-mpc/overlay/env_ui.h:467,1365`, `git ls-files docs/screens/` |
| `docs/ui-components/nativ-nev-ertek-mezo.md` | Updated deleted `scripts/native_name_value.py` to `components/native/name_value/name_value.py`, dropped deleted `scripts/tests/test_native_name_value.py` (pointing to `test_native_component_isolation.py`), and fixed `[master-screen.md]` to `[screens/master.md]`. | `components/native/name_value/name_value.py`, `scripts/tests/test_native_component_isolation.py`, `docs/ui-components/screens/master.md` |
| `docs/ui-components/native-mixer-strip.md` | Replaced deleted `test_ui_screen_mixer.py` and `render_{native_mixer_strip,mixer}_preview.py` with `test_native_mixer_components.py`, `test_native_mixer_strip_design.py`, and `scripts/render-component-images.py`. | `git ls-files scripts/tests/*mixer*`, `scripts/render-component-images.py` |
| `docs/ui-components/native-panel.md` | Replaced deleted `scripts/native_{master,voice}/*_layout.json` with `shell-mpc/ui/{master,voice}_native_layout.h`. | `shell-mpc/ui/master_native_layout.h`, `shell-mpc/ui/voice_native_layout.h` |
| `docs/ui-components/note_mask.md` | Replaced deleted `scripts/mpc-skin-extras/72_osc_lists.py` with `shell-mpc/native_ui_params.h`. | `shell-mpc/native_ui_params.h:142-143` |
| `docs/ui-components/radio_family.md` | Removed deleted `docs/review/BUTTON-MUTATION-AUDIT-2026-11-27.md` citation. | `git ls-files docs/review/` |
| `docs/ui-components/scalar-curve-editor.md` | Removed deleted `shell-mpc/ui/tests/ui_scalar_curve_host.cpp` and `shell-mpc/overlay/tests/scalar_curve_ui_host.cpp` test citations; replaced with existing implementation headers and `shell-mpc/overlay/tests/demo_common.h`. | `git ls-files '*scalar_curve*'`, `shell-mpc/overlay/tests/demo_common.h:144-145` |
| `docs/ui-design/OWN-ENGINE-GAP.md` | Removed deleted `scripts/gen-own-engine-gap.py`, `docs/ui-design/13-new-keys.md`, `shell-juce/`, `tests/bitmap-gui/`, `core/engine-vital/`, `tools/ref-compare`, `tools/paramdump/synthyboy_paramdump`, and `scripts/check-no-vital.sh` references while preserving the parity table and historical note text. | `git ls-files`, Prompt F |
| `core/engine-own/README.md` | Removed deleted `docs/ui-design/*`, `docs/ui-design/13-new-keys.md`, `tools/own-oracle`, and `core/engine-vital` references; fixed `docs/engine-spec/07` to `docs/engine-spec/07-sample-granular-spectral.md`. | `git ls-files docs/engine-spec/ docs/ui-design/` |
| `core/fx-serum-b/README.md` | Removed deleted `docs/ui-design/08-effects.md` citation. | `git ls-files docs/ui-design/` |
| `core/sample-osc/REPORT.md` | Removed deleted `docs/ui-design/02-oscillators.md` citation and fixed `tests/test_sample_osc.cpp` to `core/sample-osc/tests/test_sample_osc.cpp`. | `core/sample-osc/tests/test_sample_osc.cpp` |
| `docs/engine-spec/README.md` | Removed deleted `core/engine-vital/upstream/`, `core/engine-vital/adapter/`, `docs/ui-design/*`, `docs/ui-design/_manuals`, `13-new-keys.md`, and `tools/ref-compare` citations while preserving the clean-room specification rules. | `git ls-files core/ docs/ui-design/ tools/` |
| `docs/engine-spec/01-voice-management.md` | Removed deleted `tools/ref-compare/fit_unison.py` citation. | `git ls-files tools/` |
| `docs/engine-spec/02-oscillator.md` | Removed deleted `13-new-keys.md` and `docs/release/SOUND-SET-BATCH-1.md` citations. | `git ls-files docs/ui-design/ docs/release/` |
| `docs/engine-spec/06-effects.md` | Removed deleted `docs/ui-design/08-effects.md`, `18-FX-INSTANCES.md`, and `docs/ui-design/13-new-keys.md` citations. | `git ls-files docs/ui-design/` |
| `docs/engine-spec/07-sample-granular-spectral.md` | Removed deleted `docs/release/CPU-REVIEW-CONTENT.md` and `docs/release/AUDIBLE-CHANGES-ROUND-13.md` citations. | `git ls-files docs/release/` |
| `docs/engine-spec/QUESTIONS.md` | Removed deleted `tools/own-oracle/fx_oracle.cpp` citation. | `git ls-files tools/` |
| `docs/user-guide/SynthyBoy-MPC-User-Guide.md` | Removed deleted `docs/release/SOUND-SET-BATCH-1.md` citations and replaced deleted `img/` + `scripts/render-ui-gallery.py` + `xl-osc-a.png` note with `docs/screens/<screen>.jpg`. | `git ls-files docs/release/ scripts/ docs/screens/` |
| `docs/user-guide/hu/SynthyBoy-MPC-felhasznaloi-kezikonyv.md` | Removed deleted `docs/release/SOUND-SET-BATCH-1.md` citations and replaced deleted `img/` + `scripts/render-ui-gallery.py` + `xl-osc-a.png` note with `docs/screens/<képernyő>.jpg`. | `git ls-files docs/release/ scripts/ docs/screens/` |
| `docs/user-guide/mpce-pads.md` | Removed deleted `scripts/factory-preset-pad-pressure.json` link. | `git ls-files scripts/` |
| `docs/user-guide/hu/mpce-padok.md` | Removed deleted `scripts/factory-preset-pad-pressure.json` link. | `git ls-files scripts/` |
| `docs/dsp-knowledge/mpc-display.md` | Removed only dead repository test/script paths (`gpu_scene_host.cpp`, `q_visual_policy_host.cpp`, `preset_graph_checks.h`, `scripts/measure-xl-main-fx-peek.py`, `scripts/tests/test_native_play_osc.py`, `controller_host.cpp`, `lfo_ui_host.cpp`, `play_env_lfo_host.cpp`); no other edits per rule 4. | `git ls-files scripts/ shell-mpc/`, Task Rule 4 |
| `docs/dsp-knowledge/testing.md` | Removed deleted `shell-mpc/overlay/tests/lfo_ui_host.cpp` and `docs/release/CPU-REVIEW-MEMORY.md` path citations; no other edits per rule 4. | `git ls-files shell-mpc/ docs/release/`, Task Rule 4 |
| `docs/dsp-knowledge/test-overlap-report.md` | Removed deleted `docs/plans/distortion-antialiasing-baseline.txt` path citation; no other edits per rule 4. | `git ls-files docs/plans/`, Task Rule 4 |
| `docs/dsp-knowledge/vector-paths.md` | Fixed `tests/run_output_stage_test.sh` to `shell-mpc/tests/run_output_stage_test.sh` and removed deleted `shell-mpc/overlay/inhost/blit.h` row; no other edits per rule 4. | `shell-mpc/tests/run_output_stage_test.sh`, `git ls-files '*blit*'`, Task Rule 4 |

## 2. Left as it is, unsure

- `OWNER-FEEDBACK.md`: Raw historical coordinator/owner feedback transcript (`init` commit `27e711cc`) containing session dumps and external GitHub URLs; left untouched rather than rewriting verbatim prompts/transcripts.
- `docs/plans/diode-ladder.md`, `distortion-antialiasing.md`, `host-skin-background.md`, `memory-footprint.md`, `overlay-static-anim-layers.md`, `reverb-convolve.md`, `rt-threading.md`, `spectral-start.md`: Dated design/implementation plans (`README.md:35`) containing session task batches, historical build commands, and explicit clean-room attestations referencing earlier paths (`core/engine-vital/`, `shell-mpc/callback_stats.h`, etc.); left untouched to avoid altering historical session records or attestations. (Still referenced from `TODO.md:34,103,165,173,175,188,194`.)
- `core/formula/REPORT.md`, `core/fx-serum-b/REPORT.md`, `core/shapes/REPORT.md`, `core/wavetable-edit/REPORT.md`: Verbatim build/test gate outputs recorded when those modules were delivered (`./build/...`, `SYNTHYBOY_WITH_VITAL=ON`, file lists from their originating commits); left untouched.
- `docs/community/sdk-issue-drafts.md`, `docs/dsp-knowledge/community-practices.md`, `docs/dsp-knowledge/native-text-entry.md`, `docs/dsp-knowledge/skin-host-behaviour.md`, `docs/dsp-knowledge/platform-key61.md`, `docs/dsp-knowledge/spectral-start.md`: Remaining path strings belong to external repos/directories (`MPC SDK` `docs/ui-reference.md`, `tools/validate.py`, `OpenMPC`, `.hw-local/mpc-tools/`, `.hw-local/mpc-knowledge/`) or `<build>/` outputs, plus bare symbol/target names inside historical notes of `docs/dsp-knowledge/mpc-display.md` (not edited per rule 4).
- `docs/user-guide/SynthyBoy-MPC-User-Guide.md` & `docs/user-guide/hu/SynthyBoy-MPC-felhasznaloi-kezikonyv.md` lines linking `https://github.com/Safian/SynthyBoy/blob/b91c23c3/docs/user-guide/img/...`: Explicit permanent GitHub commit URLs left untouched.
- `TODO.md:205` (`36 lfoNativePickTarget`): `skin/defs_lfo.json` has 37 occurrences (1 definition + 36 references); left untouched as no new measurement changed that item. `TODO.md:221` (`theme_tokens.h`, `scripts/check-tokens.py`, `fut: agy/theme-runtime`): left untouched per Rule E. `TODO.md:10` (`docs/ui-components/selector.md`) and `TODO.md:48` (`docs/screens/fx_splitter_lmh.jpg`): kept as open deliverables to create.

## 3. Verification Output (Verbatim)

```text
=== grep -c MenuOverlay skin/*.json ===
skin/Q-Links.json:0
skin/TUI.json:0
skin/defs_common.json:0
skin/defs_env.json:0
skin/defs_filter.json:0
skin/defs_fx.json:0
skin/defs_lfo.json:0
skin/defs_macro.json:0
skin/defs_master.json:0
skin/defs_mixer.json:0
skin/defs_mod.json:0
skin/defs_osc.json:0
skin/defs_play.json:0
skin/defs_tuning.json:0
skin/defs_voice.json:0
```

- `git diff 34b26e94..HEAD | grep -E "theme_tokens|check-tokens"` matched only the untouched context line `TODO.md:221` (0 modifications).
- `CLAUDE.md`, `components/CLAUDE.md`, and `shell-mpc/ui/CLAUDE.md` remain symlinks (`-> AGENTS.md`).
- `test_docs_mpc.py` backtick-path check re-implemented in Python on `docs/MPC.md`: `0 []` failing paths.
- Regex check across all 39 edited `*.md` files for missing repo paths returned only intentional template/prose/external-SDK/history tokens (`.agents/skills/wavetable-lab/SKILL.md:31` `content-src/wavetables/C`, `AGENTS.md:45-46` forbidden paths `docs/user-guide/img` / `docs/ui-components/komponensek` / `skin/overlay`, `docs/MPC.md:156` `mpc-tools/shot.sh`, `docs/MPC.md:320` `bench/dump`, `docs/MPC.md:588,592` substring inside `docs/ui-components/screens/README.md`, `docs/dsp-knowledge/mpc-display.md:503` SDK `docs/host-contract.md`).
