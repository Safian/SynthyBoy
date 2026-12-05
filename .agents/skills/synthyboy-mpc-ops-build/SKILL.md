---
name: synthyboy-mpc-ops-build
description: SynthyBoy MPC operations: building, packaging and installing for the Key 61 (armv7) and XL (aarch64), saved device builds, factory preset generation (.sbpreset -> .xpl), the mpc-expert and docs/dsp-knowledge rules, shared-checkout git and worktree handling, bulk find-and-replace, and screen captures (mpc-screen.py, mpc-screen-photo, docs/screens). Use before any build, release, install, preset change, device screen capture, MPC host/SDK question or mechanical multi-file change.
---

# SynthyBoy MPC ops: build, release, presets, expert, git, screens

Rules moved verbatim from AGENTS.md (owner decisions keep their dates).

## Factory presets (owner, 2026-11-28)

`content/presets/**/*.sbpreset` is the ONLY edited source of the factory presets. The MPC Sounds-browser files (`NNN-<Category>-<Name>.xpl`) are build output: `scripts/build-mpc.sh` generates them with `scripts/gen-xpl-presets.py` through the plugin's own `effGetChunk` (`dump_mpc_chunks`) and checks them with `scripts/check-xpl-set.py`; a failure aborts the build. Never commit `.xpl` files. A new preset needs an entry (its group) in `scripts/factory-preset-categories.json`; the generator fails on a preset without a group, an entry without a preset, or a group with fewer than 4 presets. The "no generator" rule of the "Skin editing" section below is about the SKIN only (skin JSON, header PNGs, UI C++ headers stay hand-kept); content (presets, wavetables) may be generated.

## Release packaging and which architecture to build (owner, 2026-11-20)

- A release has TWO zips, built with the Open MPC tool: `armv7` (MPC Key 61 and the other 32-bit devices) and `aarch64` (MPC XL). Both hold the same plugin, with the display layer (overlay) enabled.
- Use the committed skin ([skin/TUI.json](../../../skin/TUI.json), [skin/Q-Links.json](../../../skin/Q-Links.json)) to review the release UI, tabs and Q-Link mappings. The legacy 32/34-tab host-only layouts are historical. The host can draw static backgrounds beneath the overlay. `skin/` is the only skin source and is edited directly: there is no skin generation, and the UI C++ headers (`overlay_layout.h`, `*_native_layout.h`, `macro_card_contract.h`, `sdf_font_data.h`, `backgrounds_manifest.h`) and the catalogue HTML files are hand-maintained too. Theme tokens live only in `components/colors.json` + `components/sizes.json`, are shipped in `Content/` of the package and read by the plugin at start; a package without them is rejected.
- Ship only the SynthyBoy native editor. Give disabled controls their own visible, read-only presentation. Build, release and installation must reject a missing or broken native skin before replacing the working package. For display-path changes, check the active and inactive states on the requested MPC and check what the host displays while the overlay is off and after it returns.
- During development and testing build ONLY for the architecture of the device being worked on (Key 61: armv7, XL: aarch64). Both architectures are built together only for a release or a release candidate.
- Leave the XL on the package required by the current task. Keep the accepted build installed between tasks. Save new device measurements, including package identity, raw evidence and sampling limitations, under the shared `.hw-local/mpc-perf/` directory. Remove disproved derived results and link their replacement.
- Open items live in [TODO.md](../../../TODO.md): a finished item is deleted there, the commit message is the history.

## DSP knowledge (owner, 2026-11-21)

- Before planning or changing DSP, real-time code, memory use or the MPC display path, read the matching topic files of [docs/dsp-knowledge/](../../../docs/dsp-knowledge/README.md) and follow its rules (clean room, every claim measured / opened source / test, hypotheses marked). A finding that changes a fact updates the topic file in the same commit.

## Work in the shared checkout (owner, 2026-11-21)

- Before staging, committing or merging in the shared checkout, check git status, unmerged paths and any merge or rebase in progress. Another session may own the index. In that case work in a separate worktree or wait for the operation to finish.
- An explicit owner request to try an idea starts the work that turn, including any measurement it depends on. Record unfinished acceptance criteria in [TODO.md](../../../TODO.md), correct a plan that presents an assigned task as optional, and check for unstarted requests before reporting. Bring forward concrete technical proposals when the evidence supports them.
- Close each worker handoff with cleanup. Once the worker has exited and its accepted changes are in develop or the active integration branch, keep still-relevant findings in the owning documentation or TODO, discard obsolete handoff notes and temporary outputs, then remove the temporary worktree and local branch. Do not create separate archives of proven obsolete material. Preserve outstanding work and any potentially valuable unique content.

## Screen image library (owner, 2026-11-24)

For every current MPC screen capture or photo refresh, use the [mpc-screen-photo skill](../mpc-screen-photo/SKILL.md).

- After changing a screen, refresh its current image from the deployed hardware when it is available. Capture the host and overlay together so the image shows what the owner sees.
- All project screen captures and full-screen previews live only in `docs/screens/`. This is one flat directory: no aliases, metadata, README, comparison sheets, state variants or other files. The only subdirectory is `docs/screens/old/` (owner, 2026-11-27): a safety archive of earlier screens, one `<name>_old.jpg` per screen (copies of the earlier current images and old-UI hardware captures, including popups and zoomed views). The flat `<screen>_old.jpg` references stay where they are.
- Each screen has one current image named `<screen>.jpg` and, when available, one fixed historical reference named `<screen>_old.jpg`. `_old` means the chosen historical reference; never overwrite it with a previous current image or update it during rendering. Screen names and provenance metadata belong outside the image directory.
- Screen renderers write their canonical current image to that one path. Documentation and HTML link directly to it. Do not create copies in `docs/ui-map`, `docs/usermanual/img`, `docs/ui-components/komponensek` or elsewhere in the project. Alternative states, comparison renders and debugging captures must use explicit temporary paths outside the repository.
- Component artwork remains in `components/native/<name>/img/`. Icons, fonts, filmstrips and actual runtime skin/overlay background assets are not screen captures; keep their production paths. Do not present an unverified or rejected preview as an approved current hardware capture.
- Changing screenshot paths and documentation must preserve the screen implementation, fixture semantics, native bindings and ongoing screen work. Update the producer and every consumer together so removed screenshots are not recreated.

## MPC: dokumentációból dolgozunk (owner, 2026-11-24)

MPC hardver-, működési és host-bekötési kérdéssel először az `mpc-expert` szakértőhöz fordulj: `/Users/szabi/Documents/Projects/Safian/.claude/agents/mpc-expert.md`. A szerep a konfiguráció betöltésével Sonnet-workerként is futtatható. Indulásakor az expert a `mpc-expert start "kérdés" --prepare` paranccsal párhuzamos forrásfrissítést és RAG-kontextusbetöltést indít; saját kutatását és tudástárát is karbantartja. Ő végzi a helyi és netes kutatást, karbantartja a tudástárát, kikeresi a modellhelyes aktuális kézikönyvet, SDK-t és igazolt host-adatutat, majd konkrét, forrásolt megoldást ad. A fő szál erre támaszkodva fejleszt és az érintett megvalósítást ellenőrzi. A szakértő közös tudástára: `/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-knowledge/`; friss forrásjegyzéke: `findings/mpc-expert-current-sources.md`; projektbeli host-tények: `docs/dsp-knowledge/`.

## Opening a screen on a device: the mpc-open-screen skill, no blind taps (owner, 2026-11-29)

To open the test project, to reach a plugin screen and to take its picture on the MPC Key 61 or the MPC XL use the project skill [mpc-open-screen](../mpc-open-screen/SKILL.md): `python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "Osc A" --photo <out>` (a tab name or a view id; also `photo`, `status`, `list`). It confirms every step from the plugin's status file and from the footer it reads on the screen, opens the project when the device shows the project selector (after every install), takes the picture the owner sees (host and plugin layer together) and taps nothing on a screen it does not know. Do not work out tap coordinates again, do not send taps to a screen that was not just confirmed, and do not write another capture script. When tabs or sub-tabs change, update the tool's tab table in the same change. A task brief that needs a device screen names this skill.

## Saved device builds (owner, 2026-11-27)

Finished packages live outside the repository in `/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-builds/` (see its README.md). Install one without checking out its branch: `scripts/xl-install.sh <package folder>` or `scripts/k61-install.sh <package folder>`. The installer keeps no backup of the replaced package, so save a build there before replacing one worth keeping. Build, archive and install in one step: `scripts/build-k61.sh` (Key 61, armv7) or `scripts/build-xl.sh` (XL, aarch64), `--release` for the release mode, `--no-install` to only archive (details: [docs/MPC.md](../../../docs/MPC.md), "One step device build").

- `old-ui-3bb27424`: the old UI (before the sub-tab conversions of 2026-11-26/27, in-screen tab strips on Osc/Env/Master/Filter/LFO, Mixer peek bar), built from develop commit 3bb27424 for both architectures. Kept for comparison and as a fallback.

## MPC questions: no guessing, ask the expert, teach it once (owner, 2026-11-27)

Everything about the MPC host, the SDK, the skin and the hardware goes to the `mpc-expert` FIRST. No guessing, no "probably", no trial and error on a device for something that can be looked up. If the expert does not know the answer:
1. The expert finds it out: manuals, the official SDK, the community sources, the web, our host disassembly (its own research duty, see `.claude/agents/mpc-expert.md`).
2. If research cannot settle it, the expert and the coordinator define ONE minimal measurement (the exact question, the smallest test), it is run once, and the result is written by the expert into its knowledge: `docs/dsp-knowledge/skin-host-behaviour.md` (or the matching topic page) with the raw evidence under `.hw-local/mpc-perf/`, then `mpc-expert index`.
3. From then on the question is answered from the knowledge base; the same thing is never asked, researched or measured twice. A result that exists only in `/tmp`, `TODO.md` or a chat does not count: it must be in the expert's knowledge before the task is called done.
A task brief that touches the host or the skin tells the worker to run `mpc-expert start "<keywords>" --prepare` first.

## Mechanical changes: bulk find-and-replace, not file-by-file editing (owner, 2026-11-27)

A change that is mechanical (renaming a class or token, replacing a widget by a model, removing a file and every reference to it, switching a recipe call) is done as ONE scripted bulk find-and-replace over the whole file set (`git grep -l` to list the files, then perl/sed/python regex to rewrite them), followed by the compile or the touched tests as the check; the compile/test errors are the work list for the few places that need hand work. Delete first and let `git grep` / the compiler show the remaining references. Do not edit dozens of files by hand one after another and do not split a mechanical change into stages or workers. Keep the replacement script in the commit message or in the report so the change can be repeated.
