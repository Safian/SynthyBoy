# SynthyBoy MPC Build Guide

## Build

Use [project policy](../AGENTS.md#build-and-check) for build and deployment requests. For remote installs, configure the [SSH target](../.agents/skills/akai-mpc-ssh-deploy/SKILL.md) on the development computer. Building a package and playing the installed plugin require no SSH address. Save work before installation. The installer restarts the MPC application.

| Target | Build and install | Module |
|---|---|---|
| Key 61 | `scripts/build-and-install.sh k61` | `--arch arm32`, ARMv7 hard-float with NEON |
| XL | `scripts/build-and-install.sh xl` | `--arch arm64`, AArch64 |

[build-and-install.sh](../scripts/build-and-install.sh) archives one architecture under `MPC_BUILDS` (default `.hw-local/mpc-builds` above the checkout) and runs `k61-install.sh` or `xl-install.sh`. Use `--no-install` for a build alone. The installer keeps no backup. Archives never overwrite an existing folder. Their README records branch, commit, architecture, date and module MD5.

- `--merge` integrates other worktrees and develop first. `--name NAME` replaces the default `<branch>-<commit>[-dirty-<time>]-<arch>[-release]` archive name.
- `--release` disables developer diagnostics. `--jobs N` defaults to the host CPU count. Forward package options after `--`.
- `--open "Osc A" --photo /tmp/osc-a` opens the test project and captures host and composite frames after installation. See [screen navigation](../.agents/skills/mpc-open-screen/SKILL.md).
- For both architectures use the [release candidate workflow](RELEASE.md#packaging-with-package-mpc-releasepy).

**Missing graphs after reload.** Run `bash scripts/k61-install.sh --cache-status` or `bash scripts/xl-install.sh --cache-status` before opening the project and after each reload, outside timing measurements. This read-only command reports the shared cache size in KiB, filesystem capacity, system memory, host RSS, module file RSS where available and the last developer overlay status. Check the status timestamp against the current session. File RSS excludes heap allocations. Compare an empty project, a SynthyBoy track alone and the same track with EQ before any [installer cleanup](dsp-knowledge/mpc-display.md#native-page-latency). A full filesystem and missing graphs together do not establish which process filled the cache or why the view disappeared.

Before each explicit or repeated restart, `scripts/inpage-open-timing.py` calls the same installer with `--check-restart`. The [installer](../scripts/install-mpc-package.sh) checks the available bytes and free inodes against its reserve for one restart and project load. Unknown capacity stops the run. Both diagnostic options leave the cache untouched. Installation keeps its separate recovery path.

**Package only.** [build-mpc.sh](../scripts/build-mpc.sh) defaults to `--arch all`. Select one target for development. Set `MPC_SDK` to an external plugin SDK checkout containing `framework/mpc_vst2_abi.h`. `build-and-install.sh` looks for `.hw-local/mpc-knowledge/docs-official/mpc-sdk` above the main checkout. Never commit the SDK. Docker uses a pinned Debian 12 image unless overridden by `MPC_BUILD_IMAGE` or `ARMV7_IMAGE`. An image with the cross toolchains skips package installation.

See `scripts/build-mpc.sh --help` for output, job, build tree, CMake, preset and validation options. `--skin-only` skips Docker and cross-compilation, retaining skin staging, manifest generation and validation. ARM builds always include the overlay and GPU helper.

1. For each architecture it runs a `docker run` container (running `scripts/mpc-container-build.sh`) mounting the source tree read-only, the build tree of that architecture (`<build-dir>/arm32`, `<build-dir>/arm64`), the output directory, and the SDK.
2. Inside the container it installs missing packages (the cross compiler, the matching `binutils`, `cmake`, `file`, `git`, `ninja` or `make`).
3. It runs `cmake` with the toolchain file `cmake/toolchains/armv7-linux-gnueabihf.cmake` (`-march=armv7-a -mfpu=neon -mfloat-abi=hard`) or `cmake/toolchains/aarch64-linux-gnu.cmake` (`-march=armv8-a`), with `-DSYNTHYBOY_BUILD_TESTS=OFF`, `-DSYNTHYBOY_BUILD_MPC_SHELL=ON`.
4. It builds the `synthyboy_mpc` target.
5. It checks, with the same checks for both architectures, that the `.so` is an ELF file of the right class and machine (`file`; for arm32 also `readelf -A`: hard-float), that it needs only `libc`, `libm`, `libdl`, `libpthread`, and the dynamic loader (`ld-linux-armhf` / `ld-linux-aarch64`), that it references no GLIBC symbol version above 2.39 (the glibc of the MPC OS 3 firmware; Debian 12 has 2.36) and no dynamic `libstdc++`, and that `VSTPluginMain` is the only exported symbol (using `nm -D`).
6. It produces a stripped copy (`synthyboy_mpc.stripped.so`) for the package, checks it again (same checks, and the exports after strip); the unstripped module stays in the build tree for profiling.
7. Assemble the [package](#package-layout) using only this run’s binaries. Empty `VST/` first.
8. Stage the archive selected by `mpc-package/skins/active-skin.txt`, or choose one override. `--skin-archive FILE` supplies the skin and palette. `--skins DIR` uses loose files.
9. Generate `plugin.json` from the package template and [product version](RELEASE.md#product-versioning). Copy `version.xml` unchanged.
10. It runs the SDK validator on the finished folder. The build accepts the tab-limit finding only if it matches the packaged skin's tab count and stays within the device-proven limit. A single-architecture build also accepts the finding about the missing binary key for the other architecture. A skin-only build accepts missing binary keys or files. Other errors and incomplete validator reports fail the build.

### MPC XL (64-bit, AArch64)

The MPC XL has four Cortex-A55 and four Cortex-A76 cores and runs only the 64-bit loader (`/lib/ld-linux-aarch64.so.1`, libstdc++ 6.0.32). The arm64 module is built with the Debian 12 `g++-aarch64-linux-gnu` (glibc 2.36, below the 2.39 limit of the SDK validator), `-march=armv8-a` (no newer architecture level, no `-mcpu=native`, so it runs on the A55 and the A76 cores), `-static-libstdc++ -static-libgcc` and hidden visibility, the same link options as the arm32 module. `scripts/build-mpc.sh --arch arm64` builds only this one (the folder then has `file64` only).

Linux ARM builds use the NEON paths in `core/engine/dsp/simd.h` (`SB_NEON`). Apple ARM uses scalar code. With `fp-contract=off`, low-tier AArch64 NEON and `SB_NO_NEON` renders matched bit-for-bit across the 112 presets compared. Fused multiply-add can change the last bits. This comparison covers those builds and presets only.

`--bench` also builds `synthyboy_bench` and `synthyboy_noteon_bench` with the same toolchain (a separate CMake tree `<build-dir>/<arch>-bench` with `-DSYNTHYBOY_BUILD_TESTS=ON`, libstdc++ linked statically) and puts them into `<out>/bench-arm32/` and `<out>/bench-arm64/`, outside the plugin folder; see Benchmark switches for what they do on the device.

The module must be built with GCC, not with Zig: `--exclude-libs,ALL` is not understood by Zig's linker and a Zig-built module crashed at host exit on the device.

The native acceptance is `python3 shell-mpc/accept.py` with `MPC_SDK` set. It builds the module natively on the development machine, runs the SDK host simulator with tests, checks the parameter table against `docs/params.json`, verifies the exported symbol using the native host ABI (Mach-O on macOS, ELF on Linux), tests the factory presets as programs, runs the stub host for state round-trips, and builds and runs with ThreadSanitizer to check for data races. Each variant loads only the CMake module in its `shell-mpc/` build directory, never a staged package copy that a parallel test may replace. For the layer-block stress test, GCC’s fence-instrumentation warning is non-fatal because the compiler does not model atomic fences; runtime ThreadSanitizer reports remain fatal. The release proof requires successful string extraction from both builds. Developer log strings must appear in the logging-enabled build and be absent from the release build.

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
- `version.xml` — four-part product version and skin `uiversion`. See [product versioning](RELEASE.md#product-versioning).
- `VST/synthyboy-arm32.so` — the stripped 32-bit ARMv7 shared object that exports only `VSTPluginMain`.
- `VST/synthyboy-arm64.so` — the stripped 64-bit AArch64 shared object that exports only `VSTPluginMain`.
- `VST/synthyboy-overlay-gpu-arm32` / `VST/synthyboy-overlay-gpu-arm64` — stripped helper for each built architecture. The plugin starts it directly, so the manifest omits it.
- `Content/presets` — the prepared `content/presets` pack, shown as programs in the MPC preset browser.
- `Content/colors.json` and `Content/sizes.json` — [theme tokens](ui-components/theme.md) from the selected palette and component tables. A missing file or required token blocks package validation and instance creation. The plugin loads both at startup.
- `Presets` — the prepared `content/browser-presets` files for the host’s Sounds browser. The host groups the three-digit numbered `NNN-<Category>-<Name>.xpl` files by category. The Key 61 loads the same set as the XL. [Host preset lists](dsp-knowledge/skin-host-behaviour.md)
- `Content/packs/<pack id>/` — the factory content packs `content/factory-wavetables` and `content/factory-samples` (12 samples, 3 multisample instruments with their SFZ files, 3 impulse responses for Convolve) (CC0-1.0) and referenced by pack id + file + SHA-256 from the presets of sound set batch 2 (`content.wavetables / samples / impulses / instruments`). The plugin's content store reads them from there (`addPackRoot (contentDir + "/packs")` in `shell-mpc/synthyboy_mpc_lifecycle.inc`); a missing file is skipped on load (a wavetable becomes the saw, a sample, granular, spectral or multisample oscillator is silent, Convolve is bypassed).
- `Plugin Skins` — touch UI, Q-Link map and Sounds browser tile (`Plugin Skins/browser_images/soundsmode.png`). Follow the [skin editing rules](../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#skin-editing) for source changes.

Skin install checks (`scripts/validate_synthyboy_skin.py`, run by `scripts/install-mpc-package.sh` before every install):
- Every `Parameter N` in `TUI.json` and every Q-Link index in `Q-Links.json` must be below `hostmap::hostParamCount()`. The `components/native/host_params` probe reads `shell-mpc/host_list.inc` with `c++`, without loading a binary.
- Choice-list validation requires a matching skin opener for each active slot. Reserved slots have no opener and preserve the numbering of the active slots.
- There is no baseline comparison of the definitions (the skin changes continuously); the schema and semantic checks are the gate.

Skin format schema (`schemas/skin-tui.schema.json`, `schemas/skin-qlinks.schema.json`, JSON Schema draft-07, checked first by the same script with `jsonschema`; a missing `jsonschema` fails the run):
- Every `importFiles` entry must name a regular file directly in the skin directory. The validator rejects path separators, drive prefixes and symbolic links before loading definitions.
- The host drops the WHOLE `TUI.json` (blank page) for a malformed shape and says nothing, so every shape is checked, not only the ones that once failed. The schema follows the shapes of the skin that runs on both devices (git `1fd0d592:skin/TUI.json`) and the SDK UI reference documentation; `additionalProperties` is false for every object whose field set the working skin proves.
- Every finding prints with its JSON path (`ERROR $.pageData.tabs[0]...`); errors exit non-zero. Duplicate keys are errors, except the proven duplicate `version` key in the data of an overlay widget (`MenuOverlay`, `NumericOverlay`; the first one wins when validating). Never rewrite skin JSON with a plain JSON load/dump (which drops the duplicate `version` key); run `python3 scripts/skin-format.py` and verify it prints `rewritten`.
- Rules found so far: `additionalInvalidatingHandles` is a flat array of strings (a nested list blanks the Key 61); an `Image` is `version 2` with `imageType`, `colour`, `image` (`version 1` has only `colour` and `image`; `version 1` with `imageType` and no `colour` is rejected); handles follow the grammar in the schema (a `/`-prefix that is not a known modifier fails); `Button` is `version 2` with all keys; `bounds` is four numbers; colours are `AARRGGBB` or `0`. See the [measured remapping, gating and touch rules](../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#skin-rules-measured-on-the-device).
- Semantic checks in code (`tui_semantics`): every definition and every `skin/*.png` is reachable (ERROR otherwise, `find_unreachable`: a string equal to a definition key in a tab or in a reached definition, as `type` or `additionalData`, reaches it; no exemption; a picture is reached when a reached definition or a tab names it); a component `type` is a built-in or a local definition key; definition keys are unique and do not shadow built-ins; image files exist; `Show Overlay` names a local definition; every list uses the shared `nativeListOverlay` host popup (`check_list_popup`); `IndexedEnabling/i/n` has `i < n`, `RangedEnabling/a/b/n` has `a <= b < n`, and `n` equals the range of a `Local/n/...` base; function key plus sub-tab positions are unique.
- Warnings identify the first component and its JSON path, with a count when the same finding repeats. The validator warns about `Button` IDs above 98 or group sizes above 99, and tab counts above the 37 running on both devices (SDK note: 32).
- The shared keyboard's 100-button text-entry group, cancel code 99, and `Local/3/layer` switching have [Key 61 evidence](dsp-knowledge/native-text-entry.md). The validator recognizes the specific bindings for these controls.
- Mod matrix row instances get a separate warning if their live dot extends outside the row. The dot uses a two-frame image bound to the row's 0/1 live modulation handle.
- A new host finding (a form the host accepts or drops) is added as a schema rule, or moves from the warning list to the proven forms once the owner has proven it on a device. Check without the other install checks: `scripts/validate_synthyboy_skin.py --schema-only <package or folder with TUI.json and Q-Links.json>`.

The plugin finds its own folder by walking up from the binary's path (obtained via `dladdr` on `VSTPluginMain`) to the first directory that contains a file named `plugin.json`. This logic is in `shell-mpc/plugin_paths.h`.

## Install on the MPC

Follow the [installation guide](usermanual/INSTALL.md) for the `VST2 Plugins` folder, `Safian - VST - SynthyBoy` package name, **Enable Enhancements**, and **External Plugin Support**. It also covers updating and removing a package without replacing a loaded binary. Use the hardware install scripts above only for development builds.

## Repeatable developer sessions

With the disposable project already open in the plugin editor, run
`python3 scripts/mpc-session.py xl open:voice status photo:before snapshot:params`.
Use `k61` for the Key 61. The command holds the device lock for the sequence.
Host frames and developer snapshots go to `build/mpc-session` or `--out DIR`.
Choose unique evidence names to retain previous runs. For manual photos use
[screen capture](../.agents/skills/mpc-screen-photo/SKILL.md) with its separate verification.

A step such as `voice:331,285,0,45` drags by the given offset after checking the
visible view. Two coordinates tap, a third number sets hold time in milliseconds.
`drawer:x,y` requires SELECT. For host screens, inspect `photo:before` and use
`frame=before:x,y` only for that exact frame. A mismatch stops the sequence.
`wait:0.5` pauses for half a second. Confirm the project and subpage before edits.
The command neither installs a package nor saves a project automatically.

## Loading a native preset

Place the `.sbpreset` in the installed plugin’s `Content/presets` directory. When the preset comes with user content, merge its `content` directory into `Content/content`, preserving the relative paths. Reopen the plugin to refresh its program list.

## Known host behaviour

### Observed on the device

The [tested devices](usermanual/INSTALL.md#supported-hardware) run the plugin at 44.1 kHz with 128-frame stereo `processReplacing` blocks. Projects round-trip plugin state through `effGetChunk` and `effSetChunk`. See [skin host behavior](dsp-knowledge/skin-host-behaviour.md) for the native editor, [display path](dsp-knowledge/mpc-display.md) for the GPU helper and [measurement records](measurements/README.md) for device results.

On Key 61 the data wheel does not reach list rows in panel or popup mode ([m-167](measurements/README.md#m-167) for the panel).

### Per the SDK documentation / not yet verified on the device

- Multi-track CPU load during playback with 2 to 4 simultaneous SynthyBoy tracks on the Key 61 (especially Spectral start spikes and 4th-track RAM).
- Full hardware listening audition of all remaining factory presets on the Key 61.

## Sound differences at tier low

`Tier::low` (`core/include/synthyboy/quality.h`, profile `low`) keeps saved parameter values and chunks bit-identical to `high`, while reducing CPU cost on Gen 1 hardware:

- **Unison cap**: at most 3 unison voices per oscillator on the Key 61 (`setLowTierUnisonCap`).
- **Warps**: warped wavetable oscillators run 2x oversampled with a 32-tap Kaiser decimator instead of 4x with a two-stage decimator (`warp=2x`).
- **Unison decimation**: the unison voices of a warped oscillator share their decimator like at the other tiers; the output differs from per-voice decimators by rounding only ([m-109](measurements/README.md#m-109)).
- **Spectral morph**: morph cycles rebuild at half rate (`morph=half`, every 512 samples) from a half-size transform, reading one cycle in the second half of the period.
- **tanh**: fast approximation (`core/engine/dsp/fastmath.h`, `math=fast`).
- **sin and cos**: fast table/polynomial approximations (`core/engine/dsp/fastmath.h`, `math=fast`).
- **Moving filters**, **wavetable-synth filters**, and **Economy modulators**: control-rate decimation (`control=economy`) and faster filter paths (`core/engine/voice/filter_unit.h`).
- **Chorus and phaser**: reduced per-sample LFO refresh rate (`fast` mode in `core/engine/fx/fx_effects.h`).
- **Noise**: cheaper noise/band interpolation at `low`.
- **Stolen voices** and **Events**: stolen voices fade smoothly; control events quantize to the decimated grid (`core/engine/voice/voice.cpp`).
- **Bypassed effects**: all 16 effects are enabled under the chain-order FX CPU budget documented in `docs/QUALITY.md` (`reverb.force_enable` exempts Reverb), with loudness makeup applied whenever an effect is bypassed by `fxMask` or the budget (`core/engine/fx/fx_budget.cpp`).

At every tier a rack whose input falls to silence and whose tail has faded below the silence threshold goes to sleep after the tail hold and is not processed until sound reaches it again (`core/engine/fx/fx_chain.cpp`, `docs/dsp-knowledge/measurement.md`); the engine reports the sleeping racks to the display (`LiveValues::fxAsleep`).

## Quality profile per device

The [device profile table](../shell-mpc/device_profile.h) uses the kernel model in `/proc/device-tree/model`.

| Device name | Profile |
| :--- | :--- |
| `Akai Professional MPC XL` | `high,voices=16,control=economy` |
| `Akai Professional MPC Key 61` | `low,startbudget=900` |
| Unknown / unreadable name | `low` |

See [quality and devices](usermanual/quality-and-devices.md) for playback implications.

Once per process, the first valid profile wins. Read the first line of `/tmp/synthyboy-mpc-profile` (override its path with `SYNTHYBOY_MPC_PROFILE_FILE`), then `SYNTHYBOY_MPC_PROFILE`, then the table. The override must be a regular file. Symlinks and FIFOs are ignored. Developer builds replace the report atomically at `/tmp/synthyboy-mpc-profile.txt` or `SYNTHYBOY_MPC_PROFILE_REPORT`.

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

See [MPCe pad messages and controls](usermanual/mpce-pads.md#host-messages) and [m-124](measurements/README.md#m-124) for hardware evidence. The host queried `effCanDo` for `bypass` (0) and `receiveVstMidiEvent` (1) without an `MPE` query or an `effVendorSpecific` call.

## Overlay and display

See the [display path](dsp-knowledge/mpc-display.md), [native component library](ui-components/README.md), and [theme tokens](ui-components/theme.md).

## Logging in the plugin

See [developer log and release policy](ui-components/LOGGING.md).
