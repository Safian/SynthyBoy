# AGENTS.md

Standalone synthesizer plugin for the Akai MPC (Key 61: `armv7`, XL: `aarch64`), AGPL-3.0-or-later. MPC Desktop, desktop project swapping and other plugin hosts are out of scope. Releases follow the [Open MPC workflow](https://open-mpc.github.io/workflow.html).

## Rules
- No backward compatibility: no old projects, saved states or user patches exist; compatibility is never an argument in a design.
- Documents and comments state the current fact: no dates, history or authorship (git has it). Exception: the rows of `docs/measurements/`. Check: `git grep -nE '20[0-9]{2}-[0-9]{2}-[0-9]{2}'`.
- One source per fact: before adding a file, asset, token or logic, find the existing source and use it. Never duplicate.
  - skin pictures: `skin/`; fonts: `shell-mpc/overlay/fonts/`; colour and size tokens: `components/colors.json` + `components/sizes.json`.
  - measured numbers: one row in `docs/measurements/measurements.csv` (device, condition, method, evidence); other pages cite its `m-NNN` id and never copy the number. `docs/measurements/README.md` is generated (`python3 scripts/build-measurements.py`); edit only the CSV.
  - `CLAUDE.md` is a symlink to `AGENTS.md`; keep it that way at every level.
- Public text (README, `docs/usermanual/`, anything for the community) names no other commercial synthesizer; write "other similar synthesizers" or "classic analog / modern wavetable synths". Exception: the wavetable-WAV import description (the `clm` chunk, `docs/usermanual/factory-content.md`), where the format name is the feature.
- Every source file carries the licence header (`scripts/check-license-headers.py`); no machine paths, device addresses or ticket ids in tracked files.
- A mechanical change over many files is one scripted replacement (`git grep -l` plus `perl`/`sed`/`python`), then compile or test; put the script in the commit message.
- Update the comment and the matching doc page in the same commit as a behaviour change.

## Layers
- `core/`: DSP engine; independent of any UI or host.
- `shell-mpc/`: the MPC VST2 plugin shell. `shell-mpc/ui/`: the plugin-drawn display layer, only what the host cannot draw (graphs, meters, curves, animation, indicators, binding rows, Q tables); contract in `shell-mpc/ui/AGENTS.md`, `docs/ui-components/README.md`.
- `components/`: native components (recipes, images, tokens, skin generators); rules in `components/AGENTS.md`.
- `skin/`: the MPC skin JSON and pictures. `schemas/`: skin schemas. `content/`: generated factory content packs. `script/src/`: wavetable recipes, factory sample synthesis and editable presets.
- `scripts/`, `tools/`: build, check and helper tools (each has `--help`). `docs/`: documentation; `docs/dsp-knowledge/`: measured facts about the host and the DSP; read the matching topic before changing DSP, real-time code, memory use or the display path, and update it with the change.

## Skin
- Skin JSON is edited directly in `skin/TUI.json` and `skin/defs_*.json`, then `python3 scripts/skin-format.py`. Every skin change passes `scripts/validate_synthyboy_skin.py`.
- Generated, never hand-edited: the components listed in `components/native/skin-sync.json`; the repeating tabs (`components/native/tabs/tabs.py`: LFO, RND, Env, Osc, Noise, Filter, Note, Velo); the definition families (the `*.skin_*` tables of `components/sizes.json`, one builder per shape, one table row per definition). Generator: `python3 scripts/sync-skin-from-components.py` (`--check` verifies); hand-kept shapes: `python3 scripts/skin-shapes.py --hand`.
- Lists: one container, chosen by the token `list.container` (`popup` | `panel`, default `popup`) in `components/sizes.json`; `scripts/build-mpc.sh --list-container` builds one package with the other.
- Details: skill `synthyboy-skin-lists-ui`.

## Build and check
- Native build and tests: `cmake --preset dev`, `cmake --build --preset dev`, `ctest --preset quick`; one target: `scripts/core-test.sh TARGET... [-- REGEX]`. Python tests: `python3 scripts/tests/run_py_test.py test_<name>.py`.
- The coordinating agent runs the relevant checks once after the related work is complete. Workers leave builds and tests to the coordinator. Build only for the platform required by the task. For documentation-only changes, check the affected documentation. Component change: `python3 scripts/tests/test_native_component_isolation.py <name>`. Do not run builds or tests in the middle of a UI rewrite.
- Merged tree before a push: `scripts/check-merged.sh --full` (needs `MPC_SDK`, the MPC plugin SDK path).
- MPC package: `scripts/build-mpc.sh --arch arm32|arm64|all` (Docker, Debian 12 toolchain; needs `MPC_SDK`). Build only the architecture of the device in use; `all` only for a release.
- Device: `scripts/build-k61.sh`, `scripts/build-xl.sh`, installers `scripts/k61-install.sh`, `scripts/xl-install.sh`; device addresses come from `scripts/device-env.sh`. Screens and captures: skills `mpc-open-screen`, `mpc-screen-photo`.
- Factory presets: edit only `script/src/presets/**/*.sbpreset` and regenerate `content/presets/` with `python3 script/gen-preset-pack.py`; the `.xpl` browser files are build output, never committed.
- Release: two archives, `armv7` and `aarch64`, one plugin each, built with the Open MPC tool: `scripts/release-candidate.sh --source-url URL` (full check, both release builds, archives with checksums).

## Skills (`.agents/skills/`, linked from `.claude/skills/`)
- `synthyboy-skin-lists-ui`: skin, native controls, lists, text entry, page loading.
- `synthyboy-mpc-ops-build`: build, package, install, presets, host questions, screen image library.
- `mpc-open-screen`, `mpc-screen-photo`, `mpc-tab-latency`: reach, photograph and time a screen on a device.
- `akai-mpc-ssh-deploy`: install packages on a device over SSH.
- `wavetable-lab`: generate, score and promote wavetables.
