---
name: synthyboy-mpc-ops-build
description: SynthyBoy MPC operations: building, packaging and installing for the Key 61 (armv7) and XL (aarch64), device builds, host/SDK questions and the docs/dsp-knowledge rules, bulk find-and-replace, and screen captures (mpc-screen.py, mpc-screen-photo, docs/screens). Use before any build, release, install, device screen capture, MPC host/SDK question or mechanical multi-file change.
---

# SynthyBoy MPC ops: build, release, host questions, screens

## Build, package, install
- [MPC build and hardware guide](../../../docs/MPC.md): package and install commands, architecture selection and validation.
- [Release procedure](../../../docs/RELEASE.md): native and Open MPC archives.
- For display changes check the active and inactive states, plus the host image while the overlay is hidden and when it returns.

## DSP and host knowledge
- Follow the [DSP evidence rules](../../../docs/dsp-knowledge/README.md#how-the-pages-are-written). Check the SDK and existing [host findings](../../../docs/dsp-knowledge/skin-host-behaviour.md) before defining a minimal device measurement.

## Opening a screen on a device
Use the [mpc-open-screen skill](../mpc-open-screen/SKILL.md): `python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "Osc A" --photo <out>` (tab name or view id; also `photo`, `status`, `list`). It confirms every step and taps nothing on an unknown screen. No hand-made tap coordinates, no other capture script. When tabs or sub-tabs change, update the tool's tab table in the same change.

## Device status and load-time comparison (`scripts/`, each has `--help`)
- `device-status.sh [--device xl|k61] [REGEX]`: the matching lines of the plugin's status file on the device. Read only.
- `inpage-load-measure.sh [--device xl|k61] LABEL OUT_DIR [RUNS] [SWITCHES]`: the load-time measurement of one installed variant (restarts with project open, then tab switches on three fixed pairs).
- `k61-skin-ab.sh [--rounds N] [--passes N] [--pages 1,2] --out DIR LABEL=PACKAGE_DIR...`: compares saved packages on the Key 61 by open time and tab switch latency.

## Screen image library
Follow the [hardware photo and UI closure workflow](../mpc-screen-photo/SKILL.md) whenever the screen changes.
- All screen captures and full-screen previews live only in `docs/screens/`, one flat directory: one current image `<screen>.jpg` per screen, plus the fixed historical `<screen>_old.jpg` references. No aliases, metadata files, comparison sheets or state variants there; screen names and provenance live in `scripts/screen-catalog.json`.
- Screen renderers write their canonical image to that one path; documentation and HTML link to it. No copies in `docs/ui-map`, `docs/usermanual/img`, `docs/ui-components/` or elsewhere. Alternative states, comparison renders and debugging captures use temporary paths outside the repository.
- Component artwork stays in `components/native/<name>/img/`; icons, fonts, filmstrips and runtime skin/overlay backgrounds are not screen captures. Do not present an unverified or rejected preview as a current hardware capture.
- When screenshot paths or documentation change, update the producer and every consumer together so removed screenshots are not recreated.

## Shared checkout
- Before staging, committing or merging, check `git status`, unmerged paths and any merge or rebase in progress; another session may own the index. Then work in a separate worktree or wait.
- When a worker or branch is finished and merged, remove its temporary worktree and branch; keep still-relevant findings in the owning documentation.

## Mechanical changes
- Follow the [scripted replacement and verification rules](../../../AGENTS.md#rules). Remove the obsolete definition first and use references or check failures to find the required hand changes.
