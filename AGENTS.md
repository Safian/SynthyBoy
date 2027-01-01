# AGENTS.md

See the [project scope](README.md) and [architecture](docs/ARCHITECTURE.md). MPC Desktop, desktop project swapping and other plugin hosts are out of scope.

## Rules
- Builds before 1.0 need no backward compatibility. See [project risks](docs/VERSIONS.md).
- Keep rules, docs and comments short. State current facts. Omit dates, history and attribution except in measurement records and required notices.
- Reuse existing files, assets, tokens and logic. Keep one source per fact.
  - skin pictures: `skin/`; fonts: `shell-mpc/overlay/fonts/`; colour and size tokens: `components/colors.json` + `components/sizes.json`.
  - measured numbers: one row in `docs/measurements/measurements.csv` (device, condition, method, evidence); other pages cite its `m-NNN` id and never copy the number. `docs/measurements/README.md` is generated (`python3 scripts/build-measurements.py`); edit only the CSV.
  - `CLAUDE.md` is a symlink to `AGENTS.md`; keep it that way at every level.
- Describe SynthyBoy on its own terms. Identify formats by their specifications or structure, including the WAV `clm ` chunk.
- Write project instructions and skills in public-safe English. For a full MD clean use the global `md-cleaning-tools` workflow.
- Keep licence headers on source files. Omit local paths, device addresses and ticket IDs from public files.
- A mechanical change over many files is one scripted replacement (`git grep -l` plus `perl`/`sed`/`python`); put the script in the commit message.
- Update the comment and the matching doc page in the same commit as a behaviour change.
- Never write over an installed plugin while the MPC application runs (`unzip`, copy, `scp`): it crashes the application. Install SynthyBoy only with `scripts/k61-install.sh` or `scripts/xl-install.sh`. Every brief for a device task repeats this rule.

## Development questions
- Use repository sources. For development questions, ask the expert (`mpc-expert start "<keywords>" --prepare`).

## Layers
- Follow [native component rules](components/AGENTS.md) and the [display layer contract](shell-mpc/ui/AGENTS.md) when working in either layer.
- Read the matching [DSP knowledge](docs/dsp-knowledge/README.md) topic before changing DSP, real-time code, memory use or the display path, and update it with the change.

## Skin
- Follow [skin editing and generation](.agents/skills/synthyboy-skin-lists-ui/SKILL.md#skin-editing) and the [shared list contract](.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists).

## Build and check

**Pre-1.0 defaults for all workers and coordinators. A direct user instruction overrides them for that task.**

- Review the diff, fix issues and remove completed backlog items. Keep unresolved items open, including those awaiting hardware evidence or user input.
- Regenerate required product files. Leave tests untouched. No automatic builds, tests, audits, sanitizers, device access or photos.
- Only the coordinator builds or deploys on request, from the integrated tree for the specified devices. Live testing alone never triggers installation.
- At 1.0, write and run the full suite. Cover visual and input overlaps across modes, parameter identity and routing, automation and hardware controls on both devices. Skip trivial assertions and implementation snapshots.
- After 1.0, reproduce each bug with a failing test, fix it and rerun that test.

Use the [local](CONTRIBUTING.md#build-and-test), [MPC](docs/MPC.md#build) and [release](docs/RELEASE.md) guides as needed. Run checks locally. Keep GitHub CI disabled. Capture manual photos only during final release preparation as described in the release guide.

Enable `git config core.hooksPath scripts/hooks` once per clone. Push to develop only via `scripts/push-develop.sh`. It merges origin/develop and other worktrees and regenerates derived skin files as needed. Use `--full-check` only on request.

## Skills (`.agents/skills/`, linked from `.claude/skills/`)
- `synthyboy-skin-lists-ui`: skin, native controls, lists, text entry, page loading.
- `synthyboy-mpc-ops-build`: build, package, install, host questions, screen image library.
- `mpc-open-screen`, `mpc-screen-photo`, `mpc-tab-latency`: reach, photograph and time a screen on a device.
- `update-images`: build, install and capture every screen photo in one run (`scripts/update-images.py`).
- `akai-mpc-ssh-deploy`: install packages on a device over SSH.
