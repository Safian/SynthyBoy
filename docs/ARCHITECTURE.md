# SynthyBoy – architecture

## 1. Requirements that shape everything

A C++17 engine serves the standalone MPC VST2 plugin and offline tools through the same interface. The core is independent of the host and UI. Real-time calls observe the [audio-thread rules](#37-real-time-rules-and-tests). A single [parameter table](#41-paraminfo) defines the UI-independent state. Optional [installed content](#5-content-packs) cannot be required for the engine to start.

## 2. Factory content

See the [factory catalogue and license](usermanual/factory-content.md). The pack manifest and each preset record their license and author.

## 3. Multiwave sound engine

### 3.1 Layering and the `Engine` interface

```
core/                  synthyboy_core   static lib, C++17; OS calls and process-wide state only in the files listed below
  include/synthyboy/   Engine interface, ParamInfo, StateIO, Quality, events, ContentStore (public API)
  src/                 params (the key table, see docs/params.json), state (JSON), content section, content store, engine glue
  engine/              synthesis engine
  tuning/              .scl / .kbm / .tun parsers, 128-key table
  shapes/              custom LFO shapes and the velocity / note curves (point lists, baked tables)
  wavetable-edit/      wavetable data model, FFT, resampling, WAV export (UI-free)
  sample-osc/          sample oscillator DSP and the WAV reader (loop modes, slices, scan, unison)
  filters-extra/       additional filter models (see the filter catalogue)
  fx-extra-a/, fx-extra-b/   Hyper / Dimension, Utility, splitters; Bode (frequency shifter), Convolve (partitioned FFT)
  tests/               unit/RT/thread/fuzz tests (own tiny runner, no framework dependency)
shell-mpc/             the MPC VST2 shell: plugin (synthyboy_mpc.cpp and its parts synthyboy_mpc_*.inc), display layer (overlay), GPU helper (see MPC.md)
bench/, tools/         synthyboy_bench; tools/paramdump (docs/params.json)
cmake/toolchains/      armv7-linux-gnueabihf, aarch64-linux-gnu
```

[`synthyboy_mpc.cpp`](../shell-mpc/synthyboy_mpc.cpp) includes the shell parts in a single translation unit. `PluginInstance` owns program, mixer, output, content, native display and lifecycle state. The remaining parts implement chunk I/O, parameter metadata and writes, dispatch, choice lists, diagnostics, audio processing and `VSTPluginMain`.

Native UI writes use [`nativeui::kWriteRanges`](../shell-mpc/native_ui_params.h). Each offset selects one writer in [`kNativeWriters`](../shell-mpc/synthyboy_mpc_param_write.inc), covered by `native_param_dispatch_host`.

The shell uses the public [engine interface](../core/include/synthyboy/engine.h) and [content decoder](../core/include/synthyboy/content_decode.h) for state and wavetable cache setup. It never includes private engine headers.

#### Process-wide state and OS seams

Instances share tables, caches and helpers within a process. [Core seam checks](../scripts/check-core-seams.py) restrict OS calls, threads and mutable process-wide state to these files.

| File | What | Why |
|---|---|---|
| `core/engine/osc/wavetable_bank.cpp` | the bank of the built-in tables, its builder thread, the thread's priority (Linux) | every instance reads the same immutable tables; a table is built once per process |
| `core/engine/osc/wavetable_registry.cpp` | the registry of user and pack tables, its cache writer thread | identical tables are one object in memory for all instances |
| `core/engine/osc/cache_file.cpp` | file descriptors, atomic rename, modification time | the registry's disk cache; the only file access by descriptor |
| `core/engine/dsp/helper_thread.h` | futex (Linux), dispatch semaphore (Apple) | `WakeSignal`: a wake-up that never blocks, for the audio thread |
| `core/engine/fx/fx_module.h`, `core/engine/fx/fx_modules.cpp` | the effect worker thread and its single instance | one helper thread for the heavy effects of all instances |
| `core/engine/synth_engine.h`, `core/engine/synth_engine.cpp` | the effect worker thread of an engine | a thread, owned by the engine object (no process-wide state) |
| `core/engine/osc/lib_osc.cpp`, `core/spectral/src/kernels.cpp`, `core/spectral/src/spectral.cpp`, `core/engine/osc/content_set.cpp`, `core/filters-extra/src/pole_zero.cpp` | "built" flags of constant tables, id counters | tables computed once on first use and only read afterwards |
| `core/src/user_content.cpp` | the counter that names imports | unique names across instances |
| `core/include/synthyboy/helper_thread_hook.h` | the thread start hook | the shell sets its thread policy once for every helper thread |
| `core/include/synthyboy/measure_switch.h` | measurement switches | A/B switches of a measuring build |
| `core/engine/dsp/section_timing.cpp` | per-thread timing totals | measurement |
| `core/filters-extra/src/pole_zero.cpp` | atomic `next` serial counter in `PoleZeroGraphs::stamp()` | unique revision ids across instances |

### 3.2 Oscillators

Four oscillator slots select Wavetable, Sample, Granular, Spectral, Multisample or Sub, alongside a noise source. Wavetable playback selects band-limited mip levels per note and can interpolate frames. Multiple unison voices use selectable blend and spread laws and deterministic phase randomization. The two warp stages and spectral morph are described in [oscillator controls](usermanual/en/oscillators.md) and [antialiasing](dsp-knowledge/antialiasing.md).

### 3.3 Wavetable editor

`core/wavetable-edit` owns the UI-independent table model, FFT, resampling and WAV export. See [runtime import](CONTENT-PACKS.md#wavetable-files) for file formats and limits. Built-in tables are available without installed content.

### 3.4 Filters

Two voice filters can run in series, parallel or split routing. Models include classic analog, ladder, SVF, diode, comb, phaser and formant. See the [user controls](usermanual/en/filters.md), [DSP filter facts](dsp-knowledge/filters.md) and [additional filter catalogue](../core/filters-extra/CATALOGUE.md).

### 3.5 Modulation and effects

- **Modulation:** route a source to a parameter through the [matrix](usermanual/en/mod-matrix.md). Source choices and modulatable destinations derive from the [core parameter metadata](params.json). A route that would close a dependency cycle stays unwired.
- **Effects:** the [racks and splitters](usermanual/en/fx.md) share an instance pool. The [FX budget](dsp-knowledge/fx-budget.md) controls admission on tier low.
- **Voices:** note IDs track legato, portamento, same-note handling and voice stealing. The requested polyphony is subject to the tier and device caps.

The shell provides [external modulation](usermanual/en/modulation.md#external-mpc-destinations) independently of the core and package. External destinations need runtime arming. Local endpoints use a directed graph and a project identity. Missing services leave normal playback intact.

### 3.6 Quality tiers (platform scaling)

The per-instance `Quality` goes to `IEngine::prepare` or `setQuality`. See [engine tier defaults](QUALITY.md), [MPC device profiles](MPC.md#quality-profile-per-device), and [what the device caps do](usermanual/quality-and-devices.md).

### 3.7 Real-time rules and tests

- No `new/delete/malloc`, no `std::mutex`, no file or syslog calls in `Engine::process`. Unit test links a `malloc` hook and fails on any allocation during `process`, for each tier and for state/preset changes during playback.
- See [test gates](dsp-knowledge/testing.md#which-check-runs-when) for CI, host and sanitizer coverage.
- Determinism test: same preset + same notes → bit-identical output on repeated runs, and within a tolerance across SIMD/scalar paths.
- Denormals: handled in the shell (`ScopedNoDenormals` / MXCSR / FPSCR flags) and by the core's own flush where recursion exists.

### 3.8 The engine

`createEngine ()` returns the single implementation of `IEngine`. Every key of the parameter table acts on the sound: the [parameter audit](../tools/param-audit/param_audit.cpp) compares renders at different values and flags a key with identical output unless exempt.

- `Quality::fxMask` uses bits 0–15 for effect modules. Offline rendering (the default) waits for a Convolve rebuild and applies it in the requesting block. During live playback the shell sets `realtime` and the audio thread never waits.

- **Content store** (`content_store.h`): `IContentStore::readFile (ContentFileRef, bytes)` checks the SHA-256 of a reference that carries one (a reference with an empty `sha256` is read unchecked: user content hashes the file itself); `MemoryContentStore` (tests, static builds) and `DirectoryContentStore` (`<root>/<pack>/<file>`). `IEngine::setContent (StateContent)` / `setContentStore ()` run on the message thread: the files are decoded there into a snapshot that the audio thread takes over through an atomic pointer without a lock; retired snapshots are freed by the message thread only (tested under the counting `operator new` and ThreadSanitizer).
- **Macro names** (`content.macro_names`): an array of sixteen strings in the `content` section, the last member of it, written only when a macro has a name, cleaned on load and save, at most 16 Unicode code points per name.

## 4. Parameters, state, presets (UI-independent)

### 4.1 `ParamInfo`

The [core table](../core/src/param_table.cpp) defines each [`ParamInfo`](../core/include/synthyboy/params.h). Dotted keys determine hashed IDs. The table lists the base of a sound first, then the further instances of the same modules (oscillators C and D, envelopes 4 to 6, LFOs 5 to 10, more routes and effect slots) and the voice, arpeggiator and step sequences last, so a build for a weak device can leave out the tail. The parameters of an effect type are rows of its [schema](../core/src/fx_schema.cpp); a pool slot stores them as normalised values. Names and groups identify controls. Bounds, defaults, skew, step, scale, unit, flags, choices, precision and order drive display and editing. Choice names come from a fixed list or the modulation tables.

`synthyboy_paramdump` exports [the reference](params.json). The shell and hardware share the core text formatters. See [host mapping](dsp-knowledge/host-parameters.md) for host indices.

### 4.2 State and preset format

[The state](../core/include/synthyboy/state.h) is deterministic JSON (`synthyboy-state`, 2 MiB maximum including modulation curves). It stores only non-default values by key, including matrix slot parameters. Omitted keys take their table defaults.

`loadState()` skips [content](../core/include/synthyboy/content_state.h) without allocating. `loadStateWithContent()` decodes it. Out-of-bounds content is rejected as a unit while parameters still apply. Names accept literal UTF-8 and Unicode escapes. A surrogate pair becomes one character and an isolated surrogate becomes U+FFFD.

- A [preset](../core/include/synthyboy/preset.h) wraps the state with name, category, author, license, tags and description.
- The [MPC chunk](../shell-mpc/state_chunk.h) adds program information, Play selections, tab state, limiter, local modulation identity and pad pressure settings to the state object.
- Both use [file references](#51-content-store-and-user-content) for audio. Missing wavetable content falls back to the built-in saw and is reported through `missingContent()`.

## 5. Content packs

See [installed packs and file formats](CONTENT-PACKS.md) and the [manifest schema](../schemas/contentpack.schema.json).

A wavetable pack (`kind` `wavetables`) is listed by the plugin's wavetable browser: the optional `category` and `title` of a `files` entry name the category the table is listed under and the name it is shown with (default: the first folder of `path`, else the pack's `name`; the file name without its extension; at most 63 bytes each). A manifest without them reads as before. The player's own tables need no pack: `.wav` files in `SynthyBoy/Wavetables/<Category>/` on the SD card, a USB drive or the plugin's `Content` folder are listed too.

Rules: the plugin never downloads anything; it **looks up** installed packs (location: the plugin folder `Content/`) and **tolerates absence** (built-in minimal wavetables, built-in "Init" preset, `missing_content` flag). Delete / restore is a file operation owned by the host. Packs are versioned independently from the plugin; the loader rejects unsupported `schemaVersion` values and stores `requires_plugin` as metadata. The plugin checks the hashes of loaded files. See [package layout](MPC.md#package-layout) for shipped content.

### 5.1 Content store and user content

A `ContentFileRef` identifies a pack, path and SHA-256. Ship referenced wavetables with the preset. Samples and Convolve impulses also stay external. Curves, LFO points, macro names, external modulation targets and tuning text are inline (64 KiB for SCL, 4 KiB for KBM).

`scripts/verify-content-pack.py` checks the [factory preset manifest](../content/presets/contentpack.json), the file hashes and that every file a preset names is in its pack with that checksum.

The MPC shell imports a MULTI instrument into the user content store with every sample named by its parsed regions. The store addresses the folder by the SFZ and sample contents, publishes it after all files have been copied, and stores the SFZ reference in the project. Preparation validates the complete state before publishing it to the engine. Re-importing the same source verifies stored files by SHA-256 and replaces missing or damaged files with verified copies. Valid files remain available throughout repair.

