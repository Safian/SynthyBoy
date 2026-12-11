# SynthyBoy – architecture

SynthyBoy is a wavetable synthesizer with its own engine (`core/engine`), released under **AGPL-3.0-or-later**. It ships as a VST2 plugin for standalone Akai MPC hardware (`shell-mpc/`); the shell and the display layer are described in [MPC.md](MPC.md).
Items marked **(unverified)** are assumptions that must be checked before they are relied on; items marked **** are decisions that belong to the project owner.

## 1. Requirements that shape everything

| # | Requirement | Consequence |
|---|-------------|-------------|
| R1 | One code base for the MPC VST2 plugin (armv7 and aarch64) and the offline tools and tests | `shell-mpc/` is a thin adapter over the core |
| R2 | Runs on **Akai MPC Key 61** (Linux ARMv7 hard-float, 2 isolated cores) and **MPC XL** (AArch64); builds and tests on macOS and Linux x86_64 | DSP core is a platform- and UI-independent static C++17 library; NEON + SSE2 only, no x86-only code |
| R3 | No global state, no allocation or locks on the audio thread | Engine is an object; allocation audited in tests (§3.7) |
| R4 | Parameter description and preset format are independent of any UI | One parameter table (`ParamInfo`) in the core is the single source for plugin params, preset I/O and docs (§4) |
| R5 | Large content (wavetables, presets) is a separate **ContentPack**: downloadable at install, deletable, restorable; the plugin never crashes with content missing | §5 |
| R7 | Never a half-solution | Every step ends in a tested, validated, shippable state; no "for now" branches |

## 2. Own factory content, free licence

- Factory presets and wavetables are **authored by us from scratch** and released under **CC0-1.0** (alternatively CC-BY-4.0 where a third-party work is a base; each pack states its licence in the manifest, §6).
- Each preset file has `license` and `author` fields; CI rejects a factory preset without them.

## 3. Sound engine (wavetable-synth class)

### 3.1 Layering and the `Engine` interface

```
core/                  synthyboy_core   static lib, C++17, no OS API, no globals
  include/synthyboy/   Engine interface, ParamInfo, StateIO, Quality, events, ContentStore (public API)
  src/                 params (the key table, see docs/params.json), state (JSON, versioned, v6), content section, content store, engine glue
  engine/          our engine (the only engine)
  tuning/              .scl / .kbm / .tun parsers, 128-key table, the MTS-ESP seam (ITuningSource; the library is not linked)
  formula/             wavetable formula compiler (bytecode) and frame renderer (grammar: formula/GRAMMAR.md)
  shapes/              custom LFO shapes and the velocity / note curves (point lists, baked tables)
  wavetable-edit/      wavetable data model, FFT, resampling, WAV export (UI-free)
  sample-osc/          sample oscillator DSP and the WAV reader (loop modes, slices, scan, unison)
  filters-extra/       additional filter models (27 filter models in total, real DSP)
  fx-extra-a/, fx-extra-b/   Hyper / Dimension, Utility, splitters; Bode (frequency shifter), Convolve (partitioned FFT)
  tests/               unit/RT/thread/fuzz tests (own tiny runner, no framework dependency)
shell-mpc/             the MPC VST2 shell: plugin, display layer (overlay), GPU helper (see MPC.md)
bench/, tools/         synthyboy_bench; tools/paramdump (docs/params.json)
cmake/toolchains/      armv7-linux-gnueabihf, aarch64-linux-gnu
```

`Engine` is the seam between the shell and the DSP; the shell never includes engine headers.

### 3.2 Oscillators

Baseline: 4 multi-mode oscillators (Wavetable / Sample / Granular / Spectral / Multisample / Sub) + noise, per-oscillator unison (up to 16 voices), band-limited
wavetable playback (mip-mapped per-note-frequency), frame interpolation (none/linear/spectral), 16 distortion/warp phase
modes ("spectral warp": spectral morph, FM, ring-mod, sync, formant, bend, quantize, fold, …), stack/random phase, spread, detune, level, pan, transpose, tune.

wavetable-synth class additions (none a stopgap):
- Wavetable length 2048 samples × up to 256 frames (as a wavetable synth); import of single-cycle wav / multi-cycle wav with automatic cycle detection (existing `pitch_detector`) and slice by size.
- **Per-oscillator spectral processing at playback** (existing spectral morph) with a published list of modes and ranges, tested for aliasing (below).
- Unison with selectable **blend law** and **stereo spread law**, per-voice random phase seeded deterministically (reproducible offline render).
- **Alias budget test:** a sweep (20 Hz–20 kHz) through each oscillator/warp mode must stay under a documented alias level (e.g. > 80 dB below the fundamental at 44.1 kHz, 1× oversampling off) in the test suite; thresholds are set from measurements of the imported code and then guarded.

### 3.3 Wavetable editor

- **Data model** (core, UI-free, `core/wavetable-edit`): `Wavetable` of up to 256 frames x 2048 samples, the FFT, resampling to 2048 samples and WAV export; the formula renderer (`core/formula`) feeds it.
- Wavetables are **content**, stored in ContentPacks / the user store (§5) and referenced by content id + SHA-256 from the state's `content` section (Q8). Shipped factory packs use 16-bit mono lossless **FLAC** (`fLaC`, block size 2048) and user tables also accept **WAV** (a length that is a multiple of 2048 is that many frames, anything else is one cycle resampled to 2048; see `docs/CONTENT-PACKS.md`). The engine also synthesises its built-in wavetables (`Sine` .. `Saw Down`) so it always makes sound with zero content installed; a missing reference plays the saw.

### 3.4 Filters

Baseline: analog (Sallen-Key-style), dirty, ladder, digital SVF, diode, formant, comb, phaser filter, with blend and keytrack, 2 filters in series/parallel/split. wavetable-synth class additions: oversampled drive stage (tier-dependent), filter-model specific resonance compensation tests (cutoff sweep, self-oscillation threshold documented and guarded), cutoff modulation at audio rate within the mod matrix, optional **filter-FM**.

### 3.5 Modulation and effects

- **Mod matrix:** Connection model (source → destination, amount, bipolar, stereo, power/curve, bypass, auxiliary source/invert/curve/output scale, rise/fall/delay, 64 slots), addressed through `ParamInfo`: each slot has 16 parameters (`modNN.*`), the source a stepped choice over core's `ModSource` table (61 sources: 6 envelopes, 10 LFOs with 12 built-in shapes plus custom shapes, 4 random LFOs with their Y outputs, 8 macros, velocity, note, aftertouch, poly aftertouch, pitch wheel, mod wheel, lift, slide, expression X, voice/note-on sources, oscillators/filters, and fixed), and the destination a stepped choice over every parameter flagged `kParamModulatable` (1261 in `docs/params.json`), so the shell, the UI and the state format see the same ids. A slot that would close a loop stays unwired.
- **FX chain:** reorderable chain (chorus, compressor, delay, distortion, EQ, filter FX, flanger, phaser, reverb), with a per-effect CPU class so a tier can drop heavy effects (§3.6).
- **Unison/voice:** voice manager with legato/portamento/voice stealing (oldest or lowest), polyphony 1–32 (tier-capped), note-id tracking.

### 3.6 Quality tiers (platform scaling)

A `Quality` struct (not a global) is passed to `Engine::prepare`/`setQuality`:

| Parameter | High (MPC XL) | Medium (between) | Low (MPC Key 61, ARMv7) |
|-----------|----------------|----------------|------------------|
| Max voices | 32 | 16 | measured on device, start 8 |
| Max unison voices per osc | 16 | 8 | 4 |
| Oversampling | 2× (4× offline render) | 2×/1× | 1× |
| Wavetable interpolation | spectral | linear | linear |
| Heavy FX (reverb, flanger) | all | all | reduced reverb quality |
| Control rate | 1/16 sample | same | 1/32 |

Numbers in the Low/Medium columns are **targets, not claims**: nothing is promised until measured on an MPC Key 61 and an MPC XL (benchmark harness: `bench/` renders a fixed set of presets/notes for N seconds and prints real-time factor and worst block time). Presets store the *requested* settings; the tier only caps them, so a preset sounds the same shape on every device, just cheaper.

### 3.7 Real-time rules and tests

- No `new/delete/malloc`, no `std::mutex`, no file or syslog calls in `Engine::process`. Unit test links a `malloc` hook and fails on any allocation during `process`, for each tier and for state/preset changes during playback.
- ThreadSanitizer and AddressSanitizer/UBSan builds of the core tests in CI (Linux x86_64).
- Determinism test: same preset + same notes → bit-identical output on repeated runs, and within a tolerance across SIMD/scalar paths.
- Denormals: handled in the shell (`ScopedNoDenormals` / MXCSR / FPSCR flags) and by the core's own flush where recursion exists.

### 3.8 The engine

One engine sits behind `IEngine` (`createEngine ()`). The parameter table holds every key; `IEngine::supportsParam` says which keys the engine acts on (`core/engine/engine_support.cpp`), the others are stored, saved and read back but have no effect. **A key is claimed only together with a test that renders it off and on and asserts a measurable difference.**

- **Caps of a tier** (`Quality`): voices, unison, oversampling, interpolation, `fxMask` (bits 0 .. 15, one per effect module; see `docs/QUALITY.md` for tier caps and the tier-low FX budget), and `realtime` (default false = offline, deterministic: the audio block that posts a Convolve rebuild waits for the builder thread and takes the result over in that very block; true = live, the audio thread never waits). The shells set it from the host (live playback true, an offline bounce false). Tier numbers: section 3.6, `docs/QUALITY.md`.
- **Content store** (`content_store.h`): `IContentStore::readFile (ContentFileRef, bytes)` checks the SHA-256 of a reference; `MemoryContentStore` (tests, static builds) and `DirectoryContentStore` (`<root>/<pack>/<file>`). `IEngine::setContent (StateContent)` / `setContentStore ()` run on the message thread: the files are decoded there into a snapshot that the audio thread takes over through an atomic pointer without a lock; retired snapshots are freed by the message thread only (tested under the counting `operator new` and ThreadSanitizer).
- **Macro names** (`content.macro_names`): an array of eight strings in the `content` section, the last member of it, written only when a macro has a name, cleaned and cut to 16 characters on load and on save; additive, the state version stays 4 and an older reader skips it.
- **State version 3** (section 4.2): the `content` section is additive and bounded (caps in `content_state.h`, `validateContent`); a section outside the caps is dropped as a whole (`LoadResult::content = rejected`) while the parameters still apply; `loadState ()` stays allocation-free and skips the section, `loadStateWithContent ()` allocates for it.
- **State version 4** (REFCOMPARE round 3): the ranges of the EQ gains and of the compressor thresholds and gains grew and `compressor.limit` has three values; the pool of effect instances (`fxiNN.pKK`) stores normalised values, so a version 3 document is rescaled on load (`migrateV3ToV4`, `fxPoolMigrateFromV3`) and sounds as before; rack presets of version 1 likewise.

## 4. Parameters, state, presets (UI-independent)

### 4.1 `ParamInfo`

One constexpr table in the core:

```
struct ParamInfo {
  uint32_t id;          // == hashKey (key); stable, appended only
  const char* key;      // lowercase dotted key, e.g. "osc1.unison.detune"; used in files, never renamed
  const char* name;     // display name, unique in the table ("Osc 1 Unison Detune")
  const char* group;    // hierarchy "Osc 1 / Unison" (-> the parameter group of the shell)
  float min, max, def, skew, interval;
  Scale scale;          // linear | exp_skew | stepped(choice)
  Unit unit;            // none | dB | Hz | ms | percent | semitone | cents | beats | degrees | voices
  uint32_t flags;       // automatable | modulatable | per_note | hidden | stepped | engine_specific
  const char* const* choices; uint16_t numChoices;  // names of a stepped parameter ...
  ChoiceSet choiceSet;  // ... or: none | list | modSource | modDestination (names generated from core's tables)
  uint8_t decimals;     // digits of the display text
  uint16_t order;       // display order (table position)
};
```

The table is our own design (`core/src/param_table.cpp`; constexpr, generated per group with macros; `docs/params.json` lists it). From it the build
generates: the parameter list of the shell and the reference (`docs/params.json`, written by `synthyboy_paramdump`; CI checks that it is
current). Display-name/value text functions live in the core, so a hardware knob
and the plugin GUI show the same string.

### 4.2 State and preset format

- **Versioned.** `{"format":"synthyboy-state","version":N, ...}` (current state version 6: **sparse**, only the parameters of `docs/params.json` that differ from their table default are written, by key, deterministic text, a factory preset is about 1.8 KB instead of 54 KB (`m-133`, `m-134`, `m-135`), limit 2 MiB including main and auxiliary slot curves; the defaults in the table are frozen at the release, and the loader sets every parameter without a key to its default; plus the additive bounded `content` section for what is not a parameter: references to wavetables / samples / impulses, custom LFO shapes, curves, macro names, a tuning file); only the current version is read (an older document is `invalid`); unknown *future* versions load what they can and warn (never crash).
- Parameters stored by **key** (string), not index; a renamed parameter has a migration alias.
- Mod matrix stored as a list of `{source, destination key, amount, bipolar, stereo, power, bypass}`.
- Wavetables referenced by **content id + SHA-256** (from a ContentPack) or **embedded** (custom, user-made; compressed). A reference to a missing wavetable falls back to the built-in sine/saw table and sets a `missing_content` flag the host can show ("Restore"); sound is produced either way.
- Two containers, one schema: `.sbpreset` (single preset, JSON + optional embedded wavetables, `license`/`author`/`tags`/`category`) and the plugin state blob (same JSON, binary-wrapped when large).

## 5. Content packs

A **ContentPack** is a directory/zip with `contentpack.json` + data files, described by its own `contentpack.json`:

```
{ "id": "com.safian.synthyboy.factory-wavetables", "version": "0.1.0",
  "schemaVersion": 1, "license": "CC0-1.0", "attribution": "...",
  "size": 12345678, "sha256": "…", "files": [{ "path": "...", "sha256": "...", "category": "optional", "title": "optional" }],
  "kind": "wavetables" | "presets" | "samples", "requires_plugin": ">=0.2.0" }
```

A wavetable pack (`kind` `wavetables`) is listed by the plugin's wavetable browser: the optional `category` and `title` of a `files` entry name the category the table is listed under and the name it is shown with (default: the first folder of `path`, else the pack's `name`; the file name without its extension; at most 63 bytes each). A manifest without them reads as before. The player's own tables need no pack: `.wav` files in `SynthyBoy/Wavetables/<Category>/` on the SD card, a USB drive or the plugin's `Content` folder are listed too.

Rules: the plugin never downloads anything; it **looks up** installed packs (location: the plugin folder `Content/`) and **tolerates absence** (built-in minimal wavetables, built-in "Init" preset, `missing_content` flag). Delete / restore is a file operation owned by the host. Packs are versioned independently from the plugin; the loader checks `requires_plugin` and `schemaVersion` and ignores incompatible packs with a log message rather than failing. A pack is verified by SHA-256 before use (the host verifies the signature; the plugin only checks hashes of what it loads). The release packages the finished content from `content/` (GitHub assets are limited to 2 GiB each; packs are separate from binaries).

### 5.1 Content store and user content

Content that is not a parameter is addressed by **pack id + file + SHA-256** (`ContentFileRef`), never embedded in the state (Q8): wavetables (WAV), samples, impulse responses for Convolve, filter curves, a tuning file; short things (custom LFO shapes as point lists, curves, a scale up to 64 KiB) live inline in the `content` section of the state. A preset shared with a user is packaged together with the tables it references (a ContentPack). The factory pack `content/presets` (the factory presets, 184 `.sbpreset` files, `contentpack.json` with SHA-256 per file) is verified by `verifyContentPack`. Tuning: the `.scl` / `.kbm` text is stored inline; MTS-ESP is a seam only (`ITuningSource`, `master.tuning.mts_esp`): no MTS-ESP code is linked (THIRD_PARTY.md).

