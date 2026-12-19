# Platform: MPC Key 61 and MPC XL

## Facts

- **Key 61:** ARMv7 Cortex-A17, 4 cores at the clock of [m-015](../measurements/README.md#m-015), NEON, RAM [m-016](../measurements/README.md#m-016),
  **no swap** (the OOM killer is the only limit), cores 2-3 isolated by the kernel, the host's
  audio threads on all four cores. See [host audio format](../MPC.md#observed-on-the-device).
- **XL:** ARM64 RK3588 (4 × A55 + 4 × A76), audio threads pinned to cores 4–7. See [device profiles](../MPC.md#quality-profile-per-device).
- **Memory per SynthyBoy instance (Key 61, tier low):** engine heap [m-043](../measurements/README.md#m-043) (steady / peak),
  [m-044](../measurements/README.md#m-044) allocations; host RSS grows [m-018](../measurements/README.md#m-018) per added SynthyBoy track; 3 tracks leave [m-045](../measurements/README.md#m-045)
  available. The 8.79 MB (8,785,778 B) built-in wavetable bank is per process. This hardware measurement predates both the fixed device voice pool below and the wavetable storage reduction. `measured: m-017, m-043`
- **Fixed device voice pools:** the Key 61 and XL profiles retire stolen voices immediately into the ghost fade buffer, so they prepare their voice cap plus four spares. Full-control profiles keep all 36 slots for overlapping 50 ms tails. An engine that accepts live profile changes also keeps 36 slots. On Mac arm64, Release, the warmed single-instance heap probe at 44.1 kHz / 128 frames counted 34,339,400 requested bytes (972 allocations) on the Key 61 profile and 45,212,368 (1,477) on XL, down from 66,958,304 (2,486) on both. Full high remained 66,958,304. These are offline heap measurements; physical MPC RSS has not been remeasured. `test: core/tests/test_memory_footprint.cpp, memory_report_single_tiers, memory_fixed_profile_keeps_steal_and_release_audio, memory_growable_low_can_raise_polyphony_without_reprepare`
- **Voice memory:** `Voice::prepare` uses engine-shared morph and shape scratch, tier-sized `WtOsc` history and lazy `LibOsc` pools per type. Filters and delay arenas allocate when their configurations need them, off-thread for live processing and synchronously offline. The per-voice LFO settings cache stores bounded parameter-choice indices in compact integer fields without narrowing the DSP values or adding allocations. The footprint test checks both the size budget and the choice ranges. Offline heap: [m-066](../measurements/README.md#m-066). Instance size: [m-125](../measurements/README.md#m-125). Tests: `voice_t044_voice_footprint_and_lazy_allocations` and `test_memory_footprint`.

- **Zero-volume voice DSP skip (`kSavingZeroVoice`):** active voices with zero output (`declickPos == 0`, `!fresh`, no audio mod sources, `!needSourceMeters`, and `velZero || (ampZero && allEnv1)`) skip `WtOsc::updateMorph`/`render`, `Noise`, `FilterUnit::set`/`process`, and `LibOsc::render` while keeping envelopes, LFOs, RLFOs, mod matrix, `WtOsc` phase advancement, and release/steal progression exact; filter/DSP state resets on entry and snaps via `filtStale` on wake-up for click-free fade-in (`delay->fadein onset maxStep 0.002681`). `test: core/tests/test_voice_*.cpp (voice_t048_zero_volume_voice_skip_parity)`
- The Key 61 Diode uses per-channel elimination. Device comparisons for batch inversion and interleaving are [m-020](../measurements/README.md#m-020) and [m-021](../measurements/README.md#m-021). SVF model 3 has a two-lane NEON pair loop; its Key 61 speedup is unverified.
- Use `-ffp-contract=off` when comparing standalone builds for bit identity.

## Adaptive keyframes, int16 mip storage, and on-demand spectrum

- **Keyframes + int16 mips (`core/engine/osc/wavetable_bank.h` and `wavetable_bank.cpp`):** recursive bisection on harmonic coefficients (`kKeyframeErrorDb = -50.0` relative RMS; silence floor `1e-6 * maxRms`) selects keyframes before mip synthesis; all 18 mip levels are stored as `int16_t` scaled to table peak -> 32767 (`scale()`, 27,792 B/key vs 63,776 B/frame float+spectrum). `locate(virtualPos)` maps virtual frame positions in O(1) via `segOf` (`uint16_t`) and `segInvSpan`.
- **On-demand spectrum:** `spectrum(key)` returns `nullptr` until `buildSpectrum()` runs off the audio thread (`spectrumReady()` atomic acquire). When `morph.type` becomes non-zero or the table changes while a morph is set, `SynthEngine` / `Voice::tick` requests the spectrum lock-free on the background builder (`sb-wt-build`); until ready, `WtOsc` plays the plain wavetable without spectral morphing (`updateMorph` resets cleanly on the transition to ready).
- **Process-wide shared RAM registry.** User and pack tables share a key derived from the storage format version and either the verified file SHA-256 or the decoded samples, frame count and source-spectrum flag. Concurrent requests build once; the last owner releases the table. `ContentSet::bytes` counts newly created shared tables once. For float WAVs each retained key stores the source cosine and sine coefficients computed before baking the integer mip levels. The exact-band read uses those coefficients, including DC. The full-length octave table also reads the signed real Nyquist coefficient. This costs 2048 floats per retained key shared across instances. See `core/engine/osc/wavetable_registry.h` and `float_wavetable_exact_band_keeps_source_harmonics_on_cold_and_cached_load`.
- **On-disk wavetable cache.** Little-endian `.sbwt` files carry the version, key, dimensions, scale, array lengths and payload SHA-256 in the header. The payload contains the keyframe map, mip data and any retained source spectrum. Writes use atomic rename. Header, size or digest mismatches trigger a rebuild. The MPC path is `<pluginFolder>/Content/cache/wavetables` (`wavetableCacheDirFor`). The optional LRU byte cap is set by `setCacheMaxBytes`. See `core/tests/test_wavetable_registry.cpp` for the corruption, round-trip and build/load timing tests.
- **Click-free table switch (`osc/wt_osc.h`, `synth_engine.cpp`):** a mid-note change of `tick.wt` (a table choice or a content change) crossfades `old -> new` over `kTableSwitchFadeSamples` (`256` samples, 8 control periods, `core/engine/dsp/util.h`) using the 2-cycle / `MultiCycles` machinery with per-table `scaleOld`/`scaleNew`: the old table stays at the frame each lane had at the switch, the new table is read at the frame of each control period's end. Frame movement inside a table keeps its crossfade over `kControlPeriod` (`32` samples). `SynthEngine` hands the voices one switch at a time: it resolves the table of every oscillator per block (`wtHeld`: a built-in choice when it is built, else the one the oscillator had; the preset table: the user table of the content), and after a switch with voices active neither `wtHeld` nor the content set moves for `tableSwitchHold` = `kTableSwitchFadeSamples + kControlPeriod` samples; `contentHold[contentHeldSlot ^ 1]` keeps the set of the old table pinned until then. A preset swap clears the hold (no voice is left). Building stays off the audio thread (`sb-wt-build` / `sb-content`), and the old table keeps playing until ready. Measured: `m-145` (largest step and second-difference energy without a crossfade, with 32 and with 256 samples; the engine with two switches 64 samples apart), `0` audio-thread allocations/frees. `test: core/tests/test_wavetable_switch_fade.cpp`
- **Measured offline (Mac arm64, Release):** built-in 15-table bank `8,785,778 B` (8.79 MB / 8.38 MiB, 316 kept keys across 519 virtual frames) down from `33,099,744 B` (33.10 MB, -73.5%). Synthetic 256-frame smooth saw sweep (1..300 harmonics): 174 keys, `4,837,708 B` (4.84 MB) without spectrum, `6,263,116 B` (6.26 MB) with spectrum vs `16,326,656 B` (16.33 MB) before; `makeWavetableFromSamples` 15.05 ms (best of 5) and `buildSpectrum()` 1.57 ms (best of 5) on Mac. `test: core/tests/test_wavetable_storage.cpp, core/tests/test_osc_types.cpp (wavetable_bank_memory)`

## Thermal limits (read-only)

- Key 61 (RK3288): zone0 `cpu-thermal` and zone1 `gpu-thermal`, governor step_wise, ONE trip point each: critical at [m-023](../measurements/README.md#m-023). NO passive (throttle) trip point: the cooling devices `cpufreq-cpu0` (max state 11) and `devfreq-ffa30000.gpu` (max 4) exist but nothing steps them before 113 C. Reading while a benchmark ran (cpu / gpu): [m-024](../measurements/README.md#m-024) (tonight's benches peaked at 69-72 C). No fan.
- Rule for every device run: record the start and end temperature of every zone; the Key 61 has no passive trip, so the limit is set by us: stop and cool down at 85 C (28 C under critical, still 15 C above the highest value seen tonight).
- GPU devfreq (`/sys/class/devfreq/ffa30000.gpu`): governor simple_ondemand, range [m-025](../measurements/README.md#m-025) (steps 100/200/300/400/600 MHz).

## GPU (Key 61 Mali-T760 and XL Mali-G610)

- Both: Mesa Panfrost through a surfaceless EGL context on the render node. OpenGL ES 3.1 context works, 3.2 fails. COMPUTE SHADERS compile and link (`#version 310 es`). No OpenCL, rusticl or ICD file on either device.
- Both: the EGL display extensions include `EGL_EXT_buffer_age`, `EGL_KHR_partial_update` (damage region for tile-based partial redraws, used by the GPU helper) and `EGL_ANDROID_native_fence_sync` (now used via `IN_FENCE_FD` atomic commit in `gpu-helper`, replacing blocking `glFinish`; see [m-070](../measurements/README.md#m-070)).
- Key 61: Mesa 24.0.7, EGL 1.4, compute work group size 128 and 128 invocations, GL_EXT_color_buffer_float, EXT_shader_framebuffer_fetch, OES_texture_float present; missing against the XL: EXT_gpu_shader5, OES_sample_shading, EXT_disjoint_timer_query, EXT_multi_draw_indirect, EXT_texture_storage. devfreq range [m-025](../measurements/README.md#m-025) (100/200/300/400/600), simple_ondemand.
- XL: Mesa 24.3.4, EGL 1.5, work group 256 x 3 / 256 invocations, shared memory 32 KiB, 8 compute SSBO blocks, 192 image units, devfreq range [m-026](../measurements/README.md#m-026).
- A GPU dispatch plus read-back through shared memory suits non-realtime parallel work; whether a GPU FFT pays off is unmeasured (the overlay thread time split decides).


## Device load

[Key 61 measurements](../measurements/README.md#m-028) report preset- and overlay-dependent CPU use. Refer to the exact patch and overlay state with each result.

## Device notes

- The Open MPC Plugin Manager daemon is external to SynthyBoy.
- The Key 61 host's filmstrip cache lives at `/var/tmp/filmstrips`, backed by persistent storage. An application restart does not clear it. A device reboot clears it through `acvs-filmstrips.conf` and the MPC repopulates it. Host startup and project load account for most of the growth in the tested project. Evidence: `key61-reboot` and `acvs-filmstrips.conf`.
- On XL the built wavetable disk cache reduces repeated wavetable preparation. Device evidence: `xl-wtstore`; real-time CPU of the int16 read remains unverified.

## Project open

- The [Key 61 project-load measurement](../measurements/README.md#m-159) separates time in plugin callbacks from host work before the first block. The prolonged Sounds-grid dialog was outside the measured plugin calls.

## Engine resources

See the [voice memory implementation](#facts), [device heap and idle result m-067](../measurements/README.md#m-067), and [A17 compiler sensitivity m-073](../measurements/README.md#m-073).
