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
- Tracked instruction files and skills (`AGENTS.md`, `.agents/skills/*/SKILL.md`) are English only and public-safe: no Hungarian words, no attribution of a rule to a person, no dates, no ticket ids, no machine-local paths. Check before committing one: `python3 scripts/export-public-repo.py --check` on the committed tree (the `synthyboy_py_export_public_repo` ctest runs it).
- Every source file carries the licence header (`scripts/check-license-headers.py`); no machine paths, device addresses or ticket ids in tracked files.
- A mechanical change over many files is one scripted replacement (`git grep -l` plus `perl`/`sed`/`python`), then compile or test; put the script in the commit message.
- Update the comment and the matching doc page in the same commit as a behaviour change.

## Development questions
- Develop from what is in the repository. For any development question, ask the expert (`mpc-expert start "<keywords>" --prepare`).

## Layers
- Follow [native component rules](components/AGENTS.md) and the [display layer contract](shell-mpc/ui/AGENTS.md) when working in either layer.
- Read the matching [DSP knowledge](docs/dsp-knowledge/README.md) topic before changing DSP, real-time code, memory use or the display path, and update it with the change.

## Skin
- Follow [skin editing and generation](.agents/skills/synthyboy-skin-lists-ui/SKILL.md#skin-editing) and the [shared list contract](.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists).

## Build and check
- Use [build and test](CONTRIBUTING.md#build-and-test) locally and the [MPC build guide](docs/MPC.md#build) for packages. Build only the target architecture. Follow the [release procedure](docs/RELEASE.md) for both architectures.
- The coordinator runs the relevant checks once after the related work. Check affected docs for documentation-only changes. For a component change run `python3 scripts/tests/test_native_component_isolation.py <name>`. Leave full builds and suites for integration. Work reaches develop only through `scripts/push-develop.sh` (with `MPC_SDK`): it merges `origin/develop` and the branch of every other worktree, runs `scripts/check-merged.sh --full` on the merged tree and pushes. Enable the guard once per clone: `git config core.hooksPath scripts/hooks`.

## Skills (`.agents/skills/`, linked from `.claude/skills/`)
- `synthyboy-skin-lists-ui`: skin, native controls, lists, text entry, page loading.
- `synthyboy-mpc-ops-build`: build, package, install, host questions, screen image library.
- `mpc-open-screen`, `mpc-screen-photo`, `mpc-tab-latency`: reach, photograph and time a screen on a device.
- `update-images`: build, install and capture every screen photo in one run (`scripts/update-images.py`).
- `akai-mpc-ssh-deploy`: install packages on a device over SSH.
