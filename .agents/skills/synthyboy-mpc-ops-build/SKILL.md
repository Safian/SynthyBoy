---
name: synthyboy-mpc-ops-build
description: Reference for MPC builds, releases, installs, hardware captures, host and SDK questions, and mechanical edits.
---

# SynthyBoy MPC ops: build, release, host questions, screens

## Build, package, install
- [MPC build and hardware guide](../../../docs/MPC.md): package and install commands, architecture selection and validation.
- [Release procedure](../../../docs/RELEASE.md): native and Open MPC archives.
- During explicitly requested display testing, check the active and inactive states, plus the host image while the overlay is hidden and when it returns.

## DSP and host knowledge
- Follow the [DSP evidence rules](../../../docs/dsp-knowledge/README.md#how-the-pages-are-written). Check the SDK and existing [host findings](../../../docs/dsp-knowledge/skin-host-behaviour.md) before defining a minimal device measurement.

## Opening a screen on a device
Follow [mpc-open-screen](../mpc-open-screen/SKILL.md) for tab names, view IDs, navigation, tap routes, photos and tab table maintenance.

## Device status and load-time comparison (`scripts/`, each has `--help`)
- `device-log.sh [--device xl|k61] lines [REGEX]`: the matching lines of the plugin's status file on the device. Defaults to XL. See [logging](../../../docs/ui-components/LOGGING.md) for host status.
- `inpage-load-measure.sh [--device xl|k61] LABEL OUT_DIR [RUNS] [SWITCHES]`: the load-time measurement of one installed variant (restarts with project open, then tab switches on three fixed pairs).
- `k61-skin-ab.sh [--rounds N] [--passes N] [--pages 1,2] --out DIR LABEL=PACKAGE_DIR...`: compares saved packages on the Key 61 by open time and tab switch latency.

## Screen image library
Follow the [photo workflow](../mpc-screen-photo/SKILL.md) for storage, provenance and individual captures. Use [update-images](../update-images/SKILL.md) for a batch.

## Shared checkout
- Before staging, committing or merging, check `git status`, unmerged paths and any merge or rebase in progress; another session may own the index. Then work in a separate worktree or wait.
- When a worker or branch is finished and merged, remove its temporary worktree and branch; keep still-relevant findings in the owning documentation.

## Mechanical changes
- Follow the [scripted replacement and verification rules](../../../AGENTS.md#rules). Remove the obsolete definition first and use references or check failures to find the required hand changes.
