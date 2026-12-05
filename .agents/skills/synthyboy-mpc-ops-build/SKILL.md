---
name: synthyboy-mpc-ops-build
description: SynthyBoy MPC operations: building, packaging and installing for the Key 61 (armv7) and XL (aarch64), device builds, factory preset generation (.sbpreset -> .xpl), host/SDK questions and the docs/dsp-knowledge rules, bulk find-and-replace, and screen captures (mpc-screen.py, mpc-screen-photo, docs/screens). Use before any build, release, install, preset change, device screen capture, MPC host/SDK question or mechanical multi-file change.
---

# SynthyBoy MPC ops: build, release, presets, host questions, screens

## Factory presets
- `content/presets/**/*.sbpreset` is the ONLY edited source. The MPC Sounds-browser files (`NNN-<Category>-<Name>.xpl`) are build output: `scripts/build-mpc.sh` generates them with `scripts/gen-xpl-presets.py` through the plugin's own `effGetChunk` (`dump_mpc_chunks`) and checks them with `scripts/check-xpl-set.py`; a failure aborts the build. Never commit `.xpl` files.
- A new preset needs a group entry in `scripts/factory-preset-categories.json`; the generator fails on a preset without a group, a group entry without a preset, or a group with fewer than 4 presets.

## Build, package, install
- Plugin package: `scripts/build-mpc.sh [--arch arm32|arm64|all] [--release] [--list-container panel|popup] ...` (Docker, Debian 12 toolchain; `MPC_SDK` required). Details: `docs/MPC.md`.
- Build only the architecture of the device in use (Key 61: arm32/armv7, XL: arm64/aarch64); both only for a release or a release candidate.
- One step for a device: `scripts/build-k61.sh` / `scripts/build-xl.sh` (build, archive, install; `--release`, `--no-install`, `--open "<screen>" --photo <out>`). Install a saved package folder: `scripts/k61-install.sh <folder>` / `scripts/xl-install.sh <folder>`; the installer keeps no backup of the replaced package.
- A release is TWO archives, `armv7` (Key 61 and the other 32-bit devices) and `aarch64` (XL), each with the same plugin and the overlay layer: `scripts/release-candidate.sh --source-url URL`.
- Skin: committed in `skin/` ([skin/TUI.json](../../../skin/TUI.json), [skin/Q-Links.json](../../../skin/Q-Links.json)); edit and generation rules in the `synthyboy-skin-lists-ui` skill. Theme tokens live only in `components/colors.json` + `components/sizes.json`, are shipped in `Content/` of the package and read by the plugin at start; a package without them is rejected.
- Ship only the SynthyBoy native editor. Disabled controls get their own visible, read-only presentation. Build, release and installation reject a missing or broken native skin before replacing the working package. For display-path changes check the active and inactive states on the target MPC, and what the host shows while the overlay is off and after it returns.
- Open items: [TODO.md](../../../TODO.md); delete an item when done.

## DSP and host knowledge
- Before planning or changing DSP, real-time code, memory use or the MPC display path read the matching topic of [docs/dsp-knowledge/](../../../docs/dsp-knowledge/README.md) and follow its rules (every claim measured, from an opened source, or a test; hypotheses marked). A finding that changes a fact updates its topic file in the same commit.
- MPC host, SDK, skin and hardware questions: look them up first (the official SDK documentation and the Open MPC sources: https://open-mpc.github.io, [docs/dsp-knowledge/skin-host-behaviour.md](../../../docs/dsp-knowledge/skin-host-behaviour.md), [docs/MPC.md](../../../docs/MPC.md)). Do not guess and do not probe on a device what the sources describe.
- If the sources do not settle it, define ONE minimal measurement (the exact question, the smallest test), run it once, and record it: the number as one row of `docs/measurements/measurements.csv`, the finding in the matching `docs/dsp-knowledge/` page. A result that lives only in a scratch file or a chat does not count.

## Opening a screen on a device
Use the [mpc-open-screen skill](../mpc-open-screen/SKILL.md): `python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "Osc A" --photo <out>` (tab name or view id; also `photo`, `status`, `list`). It confirms every step and taps nothing on an unknown screen. No hand-made tap coordinates, no other capture script. When tabs or sub-tabs change, update the tool's tab table in the same change.

## Screen image library
For every current screen capture or refresh use the [mpc-screen-photo skill](../mpc-screen-photo/SKILL.md).
- After changing a screen, refresh its current image from the deployed hardware when available; capture host and overlay together.
- All screen captures and full-screen previews live only in `docs/screens/`, one flat directory: one current image `<screen>.jpg` per screen, plus the fixed historical `<screen>_old.jpg` references. No aliases, metadata files, comparison sheets or state variants there; screen names and provenance live in `scripts/screen-catalog.json`.
- Screen renderers write their canonical image to that one path; documentation and HTML link to it. No copies in `docs/ui-map`, `docs/usermanual/img`, `docs/ui-components/` or elsewhere. Alternative states, comparison renders and debugging captures use temporary paths outside the repository.
- Component artwork stays in `components/native/<name>/img/`; icons, fonts, filmstrips and runtime skin/overlay backgrounds are not screen captures. Do not present an unverified or rejected preview as a current hardware capture.
- When screenshot paths or documentation change, update the producer and every consumer together so removed screenshots are not recreated.

## Shared checkout
- Before staging, committing or merging, check `git status`, unmerged paths and any merge or rebase in progress; another session may own the index. Then work in a separate worktree or wait.
- When a worker or branch is finished and merged, remove its temporary worktree and branch; keep still-relevant findings in the owning documentation or `TODO.md`.

## Mechanical changes: one scripted find-and-replace
A mechanical change (renaming a class or token, replacing a widget by a model, removing a file and every reference to it) is ONE scripted replacement over the whole file set (`git grep -l` to list, then `perl`/`sed`/`python`), followed by the compile or the touched tests; the errors are the work list for the places that need hand work. Delete first and let `git grep` or the compiler show the remaining references. Do not edit dozens of files one by one or split a mechanical change into stages. Keep the replacement script in the commit message or the report.
