# AGENTS.md

See the [project scope](README.md) and [architecture](docs/ARCHITECTURE.md). MPC Desktop, desktop project swapping and other plugin hosts are out of scope.

## Rules
- No backward compatibility: no old projects, saved states or user patches exist; compatibility is never an argument in a design.
- Documents and comments state the current fact: no dates, history or authorship (git has it). Exception: the rows of `docs/measurements/`. Check: `git grep -nE '20[0-9]{2}-[0-9]{2}-[0-9]{2}'`.
- One source per fact: before adding a file, asset, token or logic, find the existing source and use it. Never duplicate.
  - skin pictures: `skin/`; fonts: `shell-mpc/overlay/fonts/`; colour and size tokens: `components/colors.json` + `components/sizes.json`.
  - measured numbers: one row in `docs/measurements/measurements.csv` (device, condition, method, evidence); other pages cite its `m-NNN` id and never copy the number. `docs/measurements/README.md` is generated (`python3 scripts/build-measurements.py`); edit only the CSV.
  - `CLAUDE.md` is a symlink to `AGENTS.md`; keep it that way at every level.
- Describe SynthyBoy on its own terms. Identify formats by their specifications or structure, including the WAV `clm ` chunk.
- Every source file carries the licence header (`scripts/check-license-headers.py`); no machine paths, device addresses or ticket ids in tracked files.
- A mechanical change over many files is one scripted replacement (`git grep -l` plus `perl`/`sed`/`python`), then compile or test; put the script in the commit message.
- Update the comment and the matching doc page in the same commit as a behaviour change.

## Layers
- Follow [native component rules](components/AGENTS.md) and the [display layer contract](shell-mpc/ui/AGENTS.md) when working in either layer.
- Read the matching [DSP knowledge](docs/dsp-knowledge/README.md) topic before changing DSP, real-time code, memory use or the display path, and update it with the change.

## Skin
- Skin JSON is edited directly in `skin/TUI.json` and `skin/defs_*.json`, then `python3 scripts/skin-format.py`. Every skin change passes `scripts/validate_synthyboy_skin.py`.
- Generated, never hand-edited: the components listed in `components/native/skin-sync.json`; the repeating tabs (`components/native/tabs/tabs.py`: LFO, RND, Env, Osc, Noise, Filter, Note, Velo); the definition families (the `*.skin_*` tables of `components/sizes.json`, one builder per shape, one table row per definition). Generator: `python3 scripts/sync-skin-from-components.py` (`--check` verifies); hand-kept shapes: `python3 scripts/skin-shapes.py --hand`.
- Lists: one container, chosen by the token `list.container` (`popup` | `panel`, default `popup`) in `components/sizes.json`; `scripts/build-mpc.sh --list-container` builds one package with the other.
- Details: skill `synthyboy-skin-lists-ui`.

## Build and check
- Use [build and test](CONTRIBUTING.md#build-and-test) locally and the [MPC build guide](docs/MPC.md#build) for packages. Build only the target architecture. Follow the [release procedure](docs/RELEASE.md) for both architectures.
- The coordinator runs the relevant checks once after the related work. Check affected docs for documentation-only changes. For a component change run `python3 scripts/tests/test_native_component_isolation.py <name>`. Leave full builds and suites for integration. Before a push run `scripts/check-merged.sh --full` on the merged tree with `MPC_SDK`.

## Skills (`.agents/skills/`, linked from `.claude/skills/`)
- `synthyboy-skin-lists-ui`: skin, native controls, lists, text entry, page loading.
- `synthyboy-mpc-ops-build`: build, package, install, host questions, screen image library.
- `mpc-open-screen`, `mpc-screen-photo`, `mpc-tab-latency`: reach, photograph and time a screen on a device.
- `akai-mpc-ssh-deploy`: install packages on a device over SSH.
