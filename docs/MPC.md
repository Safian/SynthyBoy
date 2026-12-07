# SynthyBoy MPC Build Guide

## Build

The MPC package holds two builds of the same VST2 module: a 32-bit ARMv7 hard-float build with NEON (`VST/synthyboy-arm32.so`, `file32`: the MPC Key 61 and the other 32-bit MPCs) and a 64-bit AArch64 build (`VST/synthyboy-arm64.so`, `file64`: the MPC XL and the other 64-bit MPCs). The MPC loads the one that matches its CPU. The build script is `scripts/build-mpc.sh`; the host needs Docker. The environment variable `MPC_SDK` must point at a checkout of the MPC plugin SDK (it is not part of this repository and must not be copied into it). The environment variable `MPC_BUILD_IMAGE` (or the older `ARMV7_IMAGE`) selects the Docker image (default: the pinned Debian 12 image in the script); an image that already has the cross toolchains installed is faster because the script skips the `apt-get install` step inside the container.

The exact command line is `scripts/build-mpc.sh [--arch arm32|arm64|all] [--out DIR] [--jobs N] [--build-dir DIR] [--skins DIR] [--list-container panel|popup] [--bench] [--release] [--skin-only] [--no-validate]`; `--arch` defaults to `all`. The plugin is always built with the overlay (and on ARM the GPU helper `VST/synthyboy-overlay-gpu-<arch>`); there is no switch or CMake option for it. `--skin-only` copies `skin/` and runs the manifest and validation steps into `<out>/` without Docker or C++ cross build. The script does the following, step by step:

**One step release candidate.** `scripts/release-candidate.sh --source-url URL [--out DIR] [--jobs N] [--sequential] [--skip-check] [--allow-dirty]` runs the full check of the tree (`scripts/check-merged.sh --full`) and the release build of both architectures side by side, and when both pass packs the two archives with their SHA-256 files (`scripts/package-mpc-release.py`); nothing is installed, pushed or tagged.

**One step device build.** `scripts/build-k61.sh` (Key 61, armv7, Key 61 preset set) and `scripts/build-xl.sh` (XL, aarch64, XL preset set) build ONE architecture with `build-mpc.sh`, move the package into `.hw-local/mpc-builds/<branch>-<commit>[-dirty-<time>]-<arch>[-release]/` next to the main checkout, add its line (branch, commit, architecture, date, md5 of the binary) to that folder's `README.md`, then install it with `k61-install.sh` / `xl-install.sh`. Options: `--release` (build-mpc.sh `--release`), `--no-install`, `--name NAME`, `--jobs N` (default: the CPUs of the machine), `-- ARGS` passed to build-mpc.sh. `MPC_SDK` defaults to `.hw-local/mpc-knowledge/docs-official/mpc-sdk`, `MPC_BUILDS` to `.hw-local/mpc-builds`. An archived folder is never overwritten, so the installer's missing backup is covered by the archive. Shared code: `scripts/build-and-install.sh`. With `--open "<screen>"` and `--photo <out>` the script also opens the test project and that screen on the device after the install and writes the picture the owner sees (the project skill `mpc-open-screen`; `scripts/build-xl.sh --open "Osc A" --photo /tmp/osc-a`).

1. For each architecture it runs a `docker run` container (running `scripts/mpc-container-build.sh`) mounting the source tree read-only, the build tree of that architecture (`<build-dir>/arm32`, `<build-dir>/arm64`), the output directory, and the SDK.
2. Inside the container it installs missing packages (the cross compiler, the matching `binutils`, `cmake`, `file`, `git`, `ninja` or `make`).
3. It runs `cmake` with the toolchain file `cmake/toolchains/armv7-linux-gnueabihf.cmake` (`-march=armv7-a -mfpu=neon -mfloat-abi=hard`) or `cmake/toolchains/aarch64-linux-gnu.cmake` (`-march=armv8-a`), with `-DSYNTHYBOY_BUILD_TESTS=OFF`, `-DSYNTHYBOY_BUILD_MPC_SHELL=ON`. The package is the engine.
4. It builds the `synthyboy_mpc` target.
5. It checks, with the same checks for both architectures, that the `.so` is an ELF file of the right class and machine (`file`; for arm32 also `readelf -A`: hard-float), that it needs only `libc`, `libm`, `libdl`, `libpthread`, and the dynamic loader (`ld-linux-armhf` / `ld-linux-aarch64`), that it references no GLIBC symbol version above 2.39 (the glibc of the MPC OS 3 firmware; Debian 12 has 2.36) and no dynamic `libstdc++`, and that `VSTPluginMain` is the only exported symbol (using `nm -D`).
6. It produces a stripped copy (`synthyboy_mpc.stripped.so`) for the package, checks it again (same checks, and the exports after strip); the unstripped module stays in the build tree for profiling.
7. On the host it assembles ONE plugin folder `Safian - VST - SynthyBoy` with `VST/synthyboy-arm32.so` and `VST/synthyboy-arm64.so` (the stripped copies of this run only; `VST/` is emptied first), `Content/presets` (a copy of the generated `content/presets` pack), and `Content/colors.json` + `Content/sizes.json` (copies of `components/colors.json` and `components/sizes.json`).
8. It copies the committed skin `skin/` into `Plugin Skins` (the generated parts are written by `scripts/sync-skin-from-components.py` into the repository), unless `--skins DIR` is given. `--list-container panel|popup` builds ONE package with the other list container: the skin is generated into a copy under the package scratch folder (never into `skin/`), `Content/sizes.json` carries the same token `list.container`, and the final validation checks the pair (default: the committed token, `panel`; through `build-k61.sh` / `build-xl.sh`: `-- --list-container popup`; `.claude/skills/synthyboy-skin-lists-ui/SKILL.md`, "Lists").
9. It copies the committed `mpc-package/plugin.json` and `version.xml` (only the binaries that were built stay in `plugin.json`).
10. It runs the SDK validator on the finished folder. The build accepts the tab-limit finding when it matches the tab count of the packaged skin. A single-architecture build also accepts the finding about the missing binary key for the other architecture. Every other validator error fails the build.

### MPC XL (64-bit, AArch64)

The MPC XL has four Cortex-A55 and four Cortex-A76 cores and runs only the 64-bit loader (`/lib/ld-linux-aarch64.so.1`, libstdc++ 6.0.32). The arm64 module is built with the Debian 12 `g++-aarch64-linux-gnu` (glibc 2.36, below the 2.39 limit of the SDK validator), `-march=armv8-a` (no newer architecture level, no `-mcpu=native`, so it runs on the A55 and the A76 cores), `-static-libstdc++ -static-libgcc` and hidden visibility, the same link options as the arm32 module. `scripts/build-mpc.sh --arch arm64` builds only this one (the folder then has `file64` only).

The NEON loops of the engine (`core/engine/dsp/simd.h`, `SB_NEON`) are compiled on arm64 Linux as well as on arm32 (not on Apple's arm64: macOS and iOS keep the scalar code). Like on arm32 the translation units that use them are compiled with `fp-contract=off`, so the NEON code and the scalar code (`-DSB_NO_NEON`) give the same samples to the last bit: all 112 factory presets rendered at tier low with `synthyboy_preset_render` gave identical WAV files with NEON and with `SB_NO_NEON` on AArch64, and so the arm64 module sounds like the arm32 one. (The arm64 scalar code that was used before, with the compiler's fused multiply-add, differs from both in the last bits.)

`--bench` also builds `synthyboy_bench` and `synthyboy_noteon_bench` with the same toolchain (a separate CMake tree `<build-dir>/<arch>-bench` with `-DSYNTHYBOY_BUILD_TESTS=ON`, libstdc++ linked statically) and puts them into `<out>/bench-arm32/` and `<out>/bench-arm64/`, outside the plugin folder; see Benchmark switches for what they do on the device.

The module must be built with GCC, not with Zig: `--exclude-libs,ALL` is not understood by Zig's linker and a Zig-built module crashed at host exit on the device.

The native acceptance is `sh shell-mpc/accept.sh` with `MPC_SDK` set. It builds the module natively on the development machine, runs the SDK host simulator with tests, checks the parameter table against `docs/params.json`, verifies the exported symbols, tests the factory presets as programs, runs the stub host for state round-trips, and builds and runs with ThreadSanitizer to check for data races.

### Tuning & MPE simulator

The local CLI runs the Master page's Tuning bindings, Q-Link router, MIDI decoder and audio engine together. It takes commands from the terminal or stdin and prints the control values, the current Q-Link assignments and effective modulation sources. It requires a native CMake build with `SYNTHYBOY_BUILD_TESTS=ON` (the default).

```sh
cmake -S . -B build-dev
cmake --build build-dev --target synthyboy_mpc_sim
build-dev/tools/mpc-simulator/synthyboy_mpc_sim
```

Paste this sequence to check how switching off MPE releases a slide-driven macro and restores the last CC1 value.

```text
set master.mpe.xyz_macro 2
set master.mpe.y_modwheel 1
set master.mpe.on 1
midi 91 45 64
midi B1 01 20
midi B1 4A 7F
show
set master.mpe.on 0
midi B1 4A 7F
show
quit
```

`device xl` selects the wide Q-Link layout. `device key61` selects the banked layout, with `group 5` for Scale, `6` for Tuning, `7` for MPE and `8` for the lower MPE row. `q <slot> <value>` sends a normalised host proxy write. `set` is a direct parameter write in plain units. Native skin rendering, touch and Scale Input's host note capture take place outside this simulator.

## Package layout

The output folder is named `Safian - VST - SynthyBoy` and contains:

- `plugin.json` — the MPC manifest with `file32` (`VST/synthyboy-arm32.so`) and `file64` (`VST/synthyboy-arm64.so`); a key is written only for a binary that exists.
- `version.xml` — the content version of the package (the root manifest version with a fourth part) and, when `Plugin Skins` is present, the `uiversion` of the skins.
- `VST/synthyboy-arm32.so` — the stripped 32-bit ARMv7 shared object that exports only `VSTPluginMain`.
- `VST/synthyboy-arm64.so` — the stripped 64-bit AArch64 shared object that exports only `VSTPluginMain`.
- `VST/synthyboy-overlay-gpu-arm32` / `VST/synthyboy-overlay-gpu-arm64` — in every ARM package (the overlay is always built in, see "Overlay (experimental)"): the executable of the GPU helper, stripped, next to the plugin binary of its architecture. It is not in `plugin.json` (the host never loads it; the plugin starts it).
- `Content/presets` — the generated `content/presets` pack, checked against `script/src/presets` before packaging and shown as programs in the MPC's preset browser.
- `Content/colors.json` and `Content/sizes.json` — theme colour and size token tables copied from `components/colors.json` and `components/sizes.json`; the plugin reads them once at start (before any display drawing) and rejects instance creation if either file or any token is missing. `scripts/validate_synthyboy_skin.py` rejects any package missing these files or any required token before packaging or install.
- `Presets` — Akai Plugin Program (`.xpl`) preset files in one flat folder for the host's Sounds browser, generated at build time from `script/src/presets/**/*.sbpreset` by `scripts/gen-xpl-presets.py` through the plugin's own `effGetChunk`, written into `Presets/` by `scripts/build-mpc.sh`; never committed; the group of every preset is in `scripts/factory-preset-categories.json`). The naming rule is `NNN-<Category>-<Name>.xpl` (3-digit zero-padded category order index, category name, and FAT/exFAT-sanitized preset name, e.g. `000-Bass-Space Wobble Bass.xpl`). The host builds Sounds mode (16 folder tiles for SynthyBoy: 15 categories and `User`) directly from these names in `Presets/` ([docs/dsp-knowledge/skin-host-behaviour.md](dsp-knowledge/skin-host-behaviour.md), "Preset lists of the host"). Each generated file specifies `/nvme/VST2 Plugins/Safian - VST - SynthyBoy/VST/synthyboy-arm64.so` in `<PLUGIN file="...">`; on the Key 61 the host still lists and loads this shared set.
- `Content/packs/<pack id>/` — the factory content packs `content/factory-wavetables` and `content/factory-samples` (12 samples, 3 multisample instruments with their SFZ files, 3 impulse responses for Convolve), written by `scripts/gen-content-pack.py` (CC0-1.0, synthesised, 11.5 MB in all) and referenced by pack id + file + SHA-256 from the presets of sound set batch 2 (`content.wavetables / samples / impulses / instruments`). The plugin's content store reads them from there (`addPackRoot (Content/packs)` in `shell-mpc/synthyboy_mpc.cpp`); a missing file is skipped on load (a wavetable becomes the saw, a sample, granular, spectral or multisample oscillator is silent, Convolve is bypassed).
- `Plugin Skins` — the touch-screen UI and Q-Links knob mapping, committed in `skin/` (edited directly, except the definitions and images of the components registered in `components/native/skin-sync.json`, which `scripts/sync-skin-from-components.py` generates) the repeating tabs of `skin/TUI.json` (`components/native/tabs/tabs.py`) and the definition families (the `*.skin_*` tables of `components/sizes.json`, one builder per shape in the component that draws it), including the browser artwork tile (`Plugin Skins/browser_images/soundsmode.png`) for Sounds > INSTRUMENTS.

Skin install checks (`scripts/validate_synthyboy_skin.py`, run by `scripts/install-mpc-package.sh` before every install):
- Every `Parameter N` handle in `TUI.json` must be below the plugin parameter count: the host parameter count: the lines of `shell-mpc/host_list.inc` (`hostmap::hostParamCount()`, read through the header probe of `components/native/host_params`; needs `c++`; no binary is read). Every Q-Link value of `Q-Links.json` must be below it too.
- Choice-list validation requires a matching skin opener for each active slot. Reserved slots have no opener and preserve the numbering of the active slots.
- There is no baseline comparison of the definitions (the skin changes continuously); the schema and semantic checks are the gate.

Skin format schema (`schemas/skin-tui.schema.json`, `schemas/skin-qlinks.schema.json`, JSON Schema draft-07, checked first by the same script with `jsonschema`; a missing `jsonschema` fails the run):
- The host drops the WHOLE `TUI.json` (blank page) for a malformed shape and says nothing, so every shape is checked, not only the ones that once failed. The schema follows the shapes of the skin that runs on both devices (git `1fd0d592:skin/TUI.json`) and the SDK UI reference documentation; `additionalProperties` is false for every object whose field set the working skin proves.
- Every finding prints with its JSON path (`ERROR $.pageData.tabs[0]...`); errors exit non-zero. Duplicate keys are errors, except the proven duplicate `version` key in the data of an overlay widget (`MenuOverlay`, `NumericOverlay`; the first one wins when validating). Never rewrite skin JSON with a plain JSON load/dump (which drops the duplicate `version` key); run `python3 scripts/skin-format.py` and verify it prints `rewritten`.
- Rules found so far: `additionalInvalidatingHandles` is a flat array of strings (a nested list blanks the Key 61); an `Image` is `version 2` with `imageType`, `colour`, `image` (`version 1` has only `colour` and `image`; `version 1` with `imageType` and no `colour` is rejected); handles follow the grammar in the schema (a `/`-prefix that is not a known modifier fails); `Button` is `version 2` with all keys; `bounds` is four numbers; colours are `AARRGGBB` or `0`; an instance with a non-empty `handle remapping` must map `Data` (or the host hides the instance); definitions use plain alias names only while every modifier goes on `Parameter N` in the instance remap; exact 0/1 handles gate with `IndexedEnabling/1/2/`, not `NonZero/`; a `Label` or `Image` drawn later in paint order over an interactive control takes its touch even when empty or `acceptsHWFocus: "No"` ([docs/dsp-knowledge/skin-host-behaviour.md](dsp-knowledge/skin-host-behaviour.md)).
- Semantic checks in code (`tui_semantics`): every definition and every `skin/*.png` is reachable (ERROR otherwise, `find_unreachable`: a string equal to a definition key in a tab or in a reached definition, as `type` or `additionalData`, reaches it; no exemption; a picture is reached when a reached definition or a tab names it); a component `type` is a built-in or a local definition key; definition keys are unique and do not shadow built-ins; image files exist; `Show Overlay` names a local definition; the skin matches its selected list container. The popup skin uses the shared native SELECT overlay and the panel skin ends each tab with its shared drawer, title and List Close button (`check_list_container`); `IndexedEnabling/i/n` has `i < n`, `RangedEnabling/a/b/n` has `a <= b < n`, and `n` equals the range of a `Local/n/...` base; function key plus sub-tab positions are unique.
- Warnings (accepted but not proven on a device): SDK-documented-only handle modifiers (`ResetOnGestureEnd/`, `Hold/`, `Invert/`, ...), a `Local` id other than `synthyboyWarpPage`, `Button` `buttonId` above 98 or `numButtonsInGroup` above 99, SDK-documented-only component types, more than 37 tabs (the SDK note says 32; the proven skin runs 37).
- A new host finding (a form the host accepts or drops) is added as a schema rule, or moves from the warning list to the proven forms once the owner has proven it on a device. Check without the other install checks: `scripts/validate_synthyboy_skin.py --schema-only <package or folder with TUI.json and Q-Links.json>`.

The plugin finds its own folder by walking up from the binary's path (obtained via `dladdr` on `VSTPluginMain`) to the first directory that contains a file named `plugin.json`. This logic is in `shell-mpc/plugin_paths.h`.

## Install on the MPC

Copy the whole folder `Safian - VST - SynthyBoy` into a folder named exactly `VST2 Plugins` at the root of a USB drive, SD card, or the MPC's internal drive. The MPC must be running MPC OS 3.10.1 or later. In **Preferences → Enhancements (Beta)** turn on both **Enable Enhancements** and **External Plugin Support**; the plugin stays hidden until both switches are on. After inserting the drive, open the plugin browser (instrument track → plugin program → browse, or an insert slot). The plugin is listed under **External Plugins**.

Replacing a plugin: copy the new folder over the old one, then remove and re-add the plugin on the track (or restart the MPC if the skins changed). Uninstalling: delete the folder from `VST2 Plugins`. Projects that used it will load without the plugin.


## Importing an external preset

The native converter writes a SynthyBoy preset, any referenced user content, a conversion report, and a Standard MIDI File for each nonempty embedded note clip.

```sh
cmake --preset dev
cmake --build --preset dev --target synthyboy_serum_import
build-dev/tools/serum-import/synthyboy_serum_import \
  --in input.SerumPreset --serum-root "/path/to/source/library" --out converted --report
```

The optional source library path must contain the source tables, samples, instruments, and impulses. The importer also looks for that library above the input file. Review `*.report.json` for fallback mappings, missing files, and features without an equivalent.

Place the generated `.sbpreset` in the installed plugin's `Content/presets` directory. Merge the converted `content` directory into the plugin's `Content/content` directory, preserving relative paths. Reopen the plugin to refresh its program list. Import any `.mid` file into the MPC sequencer and route the track to SynthyBoy. The MIDI file preserves the authored note positions, durations, channels, and velocities. Clip playback settings and additional note expression appear as separate report entries when present.

## Known host behaviour

### Observed on the device

Verified on the **MPC Key 61** (`armv7`, MPC OS 3.10.1+) and **MPC XL** (`aarch64`, MPC OS 3.10.1+):

- The host runs plugins at 44.1 kHz with 128 frame blocks (`processReplacing`, stereo output).
- The native editor skin (`skin/TUI.json`, `skin/Q-Links.json`) runs 37 tabs across the hardware controls and Q-Link banks (`docs/dsp-knowledge/skin-host-behaviour.md`).
- Project save and reload round-trip full plugin state via `effGetChunk` / `effSetChunk` (`shell-mpc/synthyboy_mpc.cpp`, `core/src/state.cpp`).
- The display overlay draws on a hardware DRM overlay plane via the per-architecture GPU helper (`VST/synthyboy-overlay-gpu-arm32` / `VST/synthyboy-overlay-gpu-arm64`), sleeping/waking cleanly on screen dim (`docs/dsp-knowledge/mpc-display.md`).
- All measured CPU, latency, memory, and skin-load numbers are recorded in one canonical table: `docs/measurements/measurements.csv` (rendered in `docs/measurements/README.md`).

### Per the SDK documentation / not yet verified on the device

- Multi-track CPU load during playback with 2 to 4 simultaneous SynthyBoy tracks on the Key 61 (especially Spectral start spikes and 4th-track RAM).
- Full hardware listening audition of all remaining factory presets on the Key 61 (nobody has listened through the entire batch on hardware yet).
- Data-wheel + push navigation inside the open list panel (`nativeListPanel`): the wheel does not reach the rows on the Key 61 (m-167); inside the host popup (`list.container` = `popup`) the wheel is dead too.

## Sound differences at tier low

`Tier::low` (`core/include/synthyboy/quality.h`, profile `low`) keeps saved parameter values and chunks bit-identical to `high`, while reducing CPU cost on Gen 1 hardware:

- **Unison cap**: at most 3 unison voices per oscillator on the Key 61 (`setLowTierUnisonCap`).
- **Warps**: warped wavetable oscillators run 2x oversampled with a 32-tap Kaiser decimator instead of 4x with a two-stage decimator (`warp=2x`).
- **Unison decimation**: the unison voices of a warped oscillator share their decimator like at the other tiers; the output differs from per-voice decimators by rounding only (at most 3.6e-7, `m-109`).
- **Spectral morph**: morph cycles rebuild at half rate (`morph=half`, every 512 samples) from a half-size transform, reading one cycle in the second half of the period.
- **tanh**: fast approximation (`core/engine/dsp/fastmath.h`, `math=fast`).
- **sin and cos**: fast table/polynomial approximations (`core/engine/dsp/fastmath.h`, `math=fast`).
- **Moving filters**, **wavetable-synth filters**, and **Economy modulators**: control-rate decimation (`control=economy`) and faster filter paths (`core/engine/voice/filter_unit.h`).
- **Chorus and phaser**: reduced per-sample LFO refresh rate (`fast` mode in `core/engine/fx/fx_effects.h`).
- **Noise**: cheaper noise/band interpolation at `low`.
- **Stolen voices** and **Events**: stolen voices fade smoothly; control events quantize to the decimated grid (`core/engine/voice/voice.cpp`).
- **Bypassed effects**: all 16 effects are enabled under the chain-order FX CPU budget documented in `docs/QUALITY.md` (`reverb.force_enable` exempts Reverb), with loudness makeup applied whenever an effect is bypassed by `fxMask` or the budget (`core/engine/fx/fx_budget.cpp`).

Not a difference between the tiers any more: effect racks on silence. At every tier a rack whose input is silent and whose tail has faded below the silence threshold goes to sleep after the tail hold and is not processed until sound reaches it again (`core/engine/fx/fx_chain.cpp`, `docs/dsp-knowledge/measurement.md`); the engine reports the sleeping racks to the display (`LiveValues::fxAsleep`).

## Quality profile per device

The device table lives in `shell-mpc/device_profile.h` and selects a profile from the host-reported device name:

| Device name | Profile | Notes |
| :--- | :--- | :--- |
| `Akai Professional MPC XL` | `high,voices=16,control=economy` | 16 voices, up to 16 unison, all 16 FX without a chain budget, exact math, 4x warps, full morph, high sample interpolation |
| `Akai Professional MPC Key 61` | `low,startbudget=900` | 8 voices, up to 3 unison, all 16 FX under the tier-low chain budget, fast math, 2x warps, half morph, staggered Spectral start |
| Unknown / unreadable name | `low` | Safe fallback matching the Key 61 limits |

Overrides for benchmarking and diagnostics (checked once per process): a debug profile file (`profile.txt` next to the plugin) or the `SYNTHYBOY_MPC_PROFILE` environment variable.

## Benchmark switches

`synthyboy_bench` (`bench/`) accepts:

- `--preset <path>` — render and time a single `.sbpreset`
- `--preset-dir <dir>` — batch benchmark a directory of presets
- `--csv <path>` — write machine-readable timing rows
- `--voices <n>` — override voice count
- `--sections` — print per-section DSP timings
- `--unison-cap <n>` — override the low-tier unison cap
- `--morph-spread <0|1>` — toggle unison morph spread
- `--kill-fade <ms>` — override voice-steal fade length
- `--idle` — play no notes (the cost of an empty block)
- `--warmup <s>` — seconds of audio before the measured blocks (with `--idle`, a warm-up longer than the tail hold measures sleeping effect racks)
- `--set <key>=<value>` — set a parameter on top of the patch (repeatable)
- `--no-fx-silent-skip` — keep silent effect racks running (the reference for the cost of the silent rack rule)

## MPC XL pads

The measurement was done on an MPC XL running MPC OS 3.10.1.12, using a diagnostic build of the plugin with callback statistics and MIDI counters (format 2). The owner pressed the pads by hand because pad input cannot be simulated remotely. The plugin was on a plugin track in the `Sbtest` project.

| | Full Level on | Full Level off |
|---|---|---|
| note on / note off | 19 / 19, channel 1 | 16 / 16, channel 1 |
| note-on velocity | always 127 | varied (96 and 127 seen) |
| poly aftertouch | 0 | 112 messages, values 1..127, one stream per held pad (per note), about one message every 6 milliseconds |
| channel pressure | 0 | 0 |
| pitch bend | 0 | 0 |
| CC (including CC 74) | 0 | 0 |
| channel | 1 | 1 |

What this means: the host passes note, velocity and per-pad pressure (poly aftertouch) to an external plugin; the X/Y position of a pad does not arrive in any form (no pitch bend, no CC 74, no other CC) and there is no MPE channel rotation; with Full Level on neither velocity nor pressure passes.

The host asked `effCanDo` only for `"bypass"` (answer 0) and `"receiveVstMidiEvent"` (answer 1), never for `"MPE"`, and made no `effVendorSpecific` call.

Poly aftertouch drives the modulation source "Poly Aftertouch"; the factory preset "MPE Pressure Lead" routes it to Filter 1 Cutoff and Osc 1 Unison Detune, and on the device pressing harder audibly opened the filter (heard by the owner, not measured).

Not measured: the MPCe Q-Link mode from a drum track to plugin parameters, 16 Levels, Note Repeat, pad lighting from a plugin.

Source of the numbers: `m-124` in `docs/measurements/measurements.csv`.

## Overlay and display

- The overlay process (`VST/synthyboy-overlay-gpu-<arch>`) renders live curves, meters, and custom editors on top of the host skin (`docs/dsp-knowledge/mpc-display.md`).
- Typography uses the single shared SDF atlas (`shell-mpc/overlay/sdf_font_data.h`) generated from `shell-mpc/overlay/fonts/TitilliumWeb-SemiBold.ttf`.
- Theme tokens live in `components/colors.json` and `components/sizes.json`, packaged into `Content/`.

## Logging in the plugin

- Development builds write runtime diagnostics (`overlay-status.txt` and the active profile report) next to the plugin binary.
- Release builds (`scripts/build-mpc.sh --release`, `DEV_LOG=OFF`) disable verbose development logging while keeping crash-safe status reporting.
