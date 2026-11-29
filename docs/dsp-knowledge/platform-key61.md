# Platform: MPC Key 61 and MPC XL

## Facts

- **Key 61:** ARMv7 Cortex-A17, 4 cores at 1.608 GHz, NEON, 4 GB RAM (MemTotal 4,113,388 kB),
  **no swap** (the OOM killer is the only limit), cores 2-3 isolated by the kernel, the host's
  audio threads on all four cores, 44.1 kHz, 128-frame block = 2.902 ms, quality tier `low`.
  `measured: coordinator, /proc on the device, 2026-11-21; docs/MPC.md`
- **XL:** ARM64 RK3588 (4x A55 + 4x A76), audio threads pinned to cores 4-7, tier `high,voices=16`.
- **Memory per SynthyBoy instance (Key 61, tier low):** engine heap 72.4 MB (peak 105.6 MB),
  4761 allocations; host RSS grows 80-90 MB per added SynthyBoy track; 3 tracks leave 2.54 GB
  available. The 8.79 MB (8,785,778 B) built-in wavetable bank (reduced from 33.10 MB on 2026-11-28) is per process. This hardware measurement predates both the fixed device voice pool below and the wavetable storage reduction. `measured: docs/MPC.md "Memory on the Key 61"`
- **Fixed device voice pools:** the Key 61 and XL profiles retire stolen voices immediately into the ghost fade buffer, so they prepare their voice cap plus four spares. Full-control profiles keep all 36 slots for overlapping 50 ms tails. An engine that accepts live profile changes also keeps 36 slots. On Mac arm64, Release, the warmed single-instance heap probe at 44.1 kHz / 128 frames counted 34,339,400 requested bytes (972 allocations) on the Key 61 profile and 45,212,368 (1,477) on XL, down from 66,958,304 (2,486) on both. Full high remained 66,958,304. These are offline heap measurements; physical MPC RSS has not been remeasured. `test: core/tests/test_own_memory_footprint.cpp, own_memory_report_single_tiers, own_memory_fixed_profile_keeps_steal_and_release_audio, own_memory_growable_low_can_raise_polyphony_without_reprepare`
- **WtOsc shared MorphScratch and tier-sized history (T5):** `WtOsc::prepareMorph (shared, maxUnison)` takes an engine-shared `MorphScratch` (24,592 B) and sizes the oversampling history to `maxUnison * 127` floats; per oscillator `morphOwnedBytes()` 65,552 B (private scratch, 16 voices) -> 34,864 B (shared, unison 4), 30,688 B less, 2.63 MB over 108 oscillators; bit-identical sound (WTOSC-SHARED-SCRATCH-CHECKSUM, 4 morph types). **Not wired into Voice / OwnEngine yet** (T8/T9): `synthyboy_test_own_memory` on the Mac, develop -> merged tree: 66,933,896 -> 66,938,528 B per instance (+4,632 B, the new members), 2485 allocations both, so no instance saving exists until the wiring lands. `measured: 2026-11-21, Mac arm64, Release; test: own_wt_osc_external_shared_morph_scratch_and_tier_sized_history, synthyboy_test_own_memory (MEM-BASELINE)`
- **Division is not the bottleneck of the classic Diode loop on the A17:** replacing four
  independent `sat()` divisions by one (batch inversion, C1) made the filter section 5.5 %
  SLOWER (0.7249 -> 0.7648 ms/block, A/B/A, every A slower than every B). The loop is bound by
  the latency of the sample-to-sample recurrence, not by divider throughput.
  `measured: .hw-local/mpc-perf/noteon-burst/c1-abba-results.md; reverted 39f8323c`
- **Interleaving two channels did NOT help the classic Diode on the A17:** a bit-identical
  two-channel pair loop (`9ab6e01b`, not merged) was 4.8 % SLOWER (0.7234 -> 0.7579 ms/block, A/B/A,
  every A above every B; Acid control equal). With C1 (+5.5 %) that is two failed levers: the
  "latency-bound recurrence" explanation is NOT confirmed either (HYPOTHESIS now: register
  pressure on ARMv7 VFP/NEON; the plain per-channel code at `25aaa77b` is the best measured).
  Next step must start from a measurement of where the time goes (perf counters / sections),
  not from another guess. `measured: noteon-burst/pair-abba-results.md, 2026-11-21`
- SVF pair loops (`classic_filters.h svfPairLoop`, NEON 2 lanes for model 3) remain; whether they
  help on the A17 was not measured with A/B/A (HYPOTHESIS).
- **Bit identity across builds needs `-ffp-contract=off`** when comparing standalone compiles:
  FMA contraction alone produced "differences" (Bode FIR, 2026-11-20).

- **Third failed lever, the precomputed 4x4 inverse** (tier-low fast path, branch worktree-agent-af82a810d4a3e202d, not merged): Mac 29 % faster, Key 61 13 % SLOWER (plain median 0.978 -> 1.127 ms, filter section 0.705 -> 0.824 ms, +254 k instructions per block, IPC 0.73 -> 0.81: the extra instructions outweigh the gained overlap). `measured: key61-night-2026-11-21/diode-inverse/job1-results.md (A/B/A x3)`. Rule learned: on the A17 the diode loop is best left as the plain elimination; the Mac is not a predictor for this loop.

## Open

- Diode Saturated Bass filter section is 0.72 ms/block (about 4x the gate). Saturator curve
  change = sound change (owner decision); estimated gain small because the chain, not the
  divide, dominates (HYPOTHESIS).
- **Key 61 wavetable int16/256-frame device checks:** int16 read CPU per voice on a wavetable patch vs previous float package (A/B/A), load time of a 256-frame table (cold build vs `.sbwt` disk cache), host RSS with two instances loading the same table (`WavetableRegistry`) and with three 256-frame tables, and a mid-note table switch (`saw <-> square`, user table) by ear (not yet measured on hardware).

## Adaptive keyframes, int16 mip storage, and on-demand spectrum (2026-11-28)

- **Keyframes + int16 mips (`core/engine-own/osc/wavetable_bank.h/.cpp`):** recursive bisection on harmonic coefficients (`kKeyframeErrorDb = -50.0` relative RMS; silence floor `1e-6 * maxRms`) selects keyframes before mip synthesis; all 18 mip levels are stored as `int16_t` scaled to table peak -> 32767 (`scale()`, 27,792 B/key vs 63,776 B/frame float+spectrum). `locate(virtualPos)` maps virtual frame positions in O(1) via `segOf` (`uint16_t`) and `segInvSpan`.
- **On-demand spectrum:** `spectrum(key)` returns `nullptr` until `buildSpectrum()` runs off the audio thread (`spectrumReady()` atomic acquire). When `morph.type` becomes non-zero or the table changes while a morph is set, `OwnEngine` / `Voice::tick` requests the spectrum lock-free on the background builder (`sb-wt-build`); until ready, `WtOsc` plays the plain wavetable without spectral morphing (`updateMorph` resets cleanly on the transition to ready).
- **Process-wide shared RAM registry (`core/engine-own/osc/wavetable_registry.h/.cpp`, `content_set.h/.cpp`):** user/pack tables are keyed by SHA-256 of the storage format version (`kFormatVersion = 1`) + either the decoded float samples and frame count or the store-verified `ref.sha256`. `WavetableRegistry` stores `std::weak_ptr<const Wavetable>` (single-flight concurrent build under mutex/condition_variable, last `shared_ptr` frees; audio thread reads raw pointers from `ContentSet`). `ContentSet::bytes` counts each newly constructed table once per distinct `Wavetable*` (no double counting across oscillators or instances). `test: core/tests/test_own_wavetable_registry.cpp`
- **On-disk wavetable cache:** little-endian `.sbwt` files (144-byte header: `"SBWC"`, version 1, 64-char key hex, `frames`, `keys`, `frameStride`, `dataScale`, element counts, `payloadBytes`, payload SHA-256; followed by `keyFrames`, `segOf`, `segInvSpan`, `data`; no spectrum), written atomically (temp + rename, `O_NOFOLLOW`), refused and rebuilt on any header/size/hash mismatch. On MPC, stored at `<pluginFolder>/Content/cache/wavetables` (`shell-mpc/plugin_paths.h` `wavetableCacheDirFor`, next to `<pluginFolder>/Content/content/` because the plugin writes no persistent files under `/data/` today). Optional LRU byte cap (`setCacheMaxBytes`, default `0` = no cap). Measured on Mac arm64 Release for the 256-frame smooth saw sweep (174 keys): `4,837,708 B` RAM, `4,837,852 B` disk cache (`144 B` header + payload); cold build `31.33 ms` best (`31.71 ms` mean) vs cache load `15.69 ms` best (`16.45 ms` mean, `2.0x`). `test: core/tests/test_own_wavetable_registry.cpp (own_wavetable_cache_256f_build_vs_load_timing)`
- **Click-free table switch (`osc/wt_osc.h`, `own_engine.cpp`):** mid-note `tick.wt` changes crossfade `old -> new` over `kControlPeriod` (`32` samples) using the existing 2-cycle / `MultiCycles` machinery with per-table `scaleOld`/`scaleNew`; `OwnEngine` keeps `contentHold[contentHeldSlot ^ 1]` pinned until `controlPos` wraps to `0` and defers adopting a new `ContentSet` while `controlPos != 0`. Building stays off the audio thread (`sb-wt-build` / `sb-content`), and the old table keeps playing until ready. Measured on Mac arm64 Release (`WtOsc` Saw <-> Square at 48 kHz): `saw_to_square` max jump `1.0073 -> 0.0403` (`28.0 dB`), HF 2nd-diff energy `2.0506 -> 0.0026` (`28.9 dB`); `square_to_saw` max jump `1.0155 -> 0.0496` (`26.2 dB`), HF energy `2.0426 -> 0.0026` (`29.0 dB`); scaled multi-frame switch `0.9473 -> 0.0322` (`29.4 dB`); `OwnEngine` built-in `0.0379` and sub-period `ContentSet` switch `0.0518` with `0` audio-thread allocations/frees. `test: core/tests/test_own_wavetable_switch_fade.cpp`
- **Measured offline (Mac arm64, Release):** built-in 15-table bank `8,785,778 B` (8.79 MB / 8.38 MiB, 316 kept keys across 519 virtual frames) down from `33,099,744 B` (33.10 MB, -73.5%). Synthetic 256-frame smooth saw sweep (1..300 harmonics): 174 keys, `4,837,708 B` (4.84 MB) without spectrum, `6,263,116 B` (6.26 MB) with spectrum vs `16,326,656 B` (16.33 MB) before; `makeWavetableFromSamples` 15.05 ms (best of 5) and `buildSpectrum()` 1.57 ms (best of 5) on Mac. `test: core/tests/test_own_wavetable_storage.cpp, core/tests/test_own_osc_types.cpp (own_wavetable_bank_memory)`

## Thermal limits (read-only, 2026-11-21)

- Key 61 (RK3288): zone0 `cpu-thermal` and zone1 `gpu-thermal`, governor step_wise, ONE trip point each: 113 C critical. NO passive (throttle) trip point: the cooling devices `cpufreq-cpu0` (max state 11) and `devfreq-ffa30000.gpu` (max 4) exist but nothing steps them before 113 C. Reading while a benchmark ran: cpu 68.8 C, gpu 66.5 C (tonight's benches peaked at 69-72 C). No fan.
- Rule for every device run (owner, 2026-11-21): record the start and end temperature of every zone; the Key 61 has no passive trip, so the limit is set by us: stop and cool down at 85 C (28 C under critical, still 15 C above the highest value seen tonight).
- GPU devfreq (`/sys/class/devfreq/ffa30000.gpu`): governor simple_ondemand, 100..600 MHz, steps 100/200/300/400/600 MHz.

## GPU (Key 61 Mali-T760 and XL Mali-G610; EGL probe 2026-11-21)

- Both: Mesa Panfrost through a surfaceless EGL context on the render node (probe: `.hw-local/mpc-tools/gpu-info/`, outputs `k61.txt`, `xl.txt`). OpenGL ES 3.1 context works, 3.2 fails. COMPUTE SHADERS compile and link (`#version 310 es`). No OpenCL, rusticl or ICD file on either device.
- Both: the EGL display extensions include `EGL_EXT_buffer_age`, `EGL_KHR_partial_update` (damage region for tile-based partial redraws, used by the GPU helper since 2026-11-28) and `EGL_ANDROID_native_fence_sync` (a possible fence-based replacement of the helper's per-picture `glFinish`; not used). `measured: .hw-local/mpc-tools/gpu-info/k61.txt, xl.txt`
- Key 61: Mesa 24.0.7, EGL 1.4, compute work group size 128 and 128 invocations, GL_EXT_color_buffer_float, EXT_shader_framebuffer_fetch, OES_texture_float present; missing against the XL: EXT_gpu_shader5, OES_sample_shading, EXT_disjoint_timer_query, EXT_multi_draw_indirect, EXT_texture_storage. devfreq 100-600 MHz (100/200/300/400/600), simple_ondemand.
- XL: Mesa 24.3.4, EGL 1.5, work group 256 x 3 / 256 invocations, shared memory 32 KiB, 8 compute SSBO blocks, 192 image units, devfreq 300-1000 MHz.
- A GPU dispatch plus read-back through shared memory suits non-realtime parallel work; whether a GPU FFT pays off is unmeasured (open item in TODO.md: the overlay thread time split decides).


## SynthyBoy vs a stock Akai synth (Key 61, 2026-11-21)

- 8-note chord (MIDI 48 52 55 59 60 64 67 71, vel 100), 30 s, 3 interleaved rounds, spread < 0.2 points, MPC process % of one core, net of each plugin's idle: AIR TubeSynth "Rich Swell" 18.8; SynthyBoy "Acid Saw Reso" 22.8 (overlay hidden) / 30.0 (visible); "Lorenz Garden" (unison 3, 3 wavetables, 2 filters, chorus + delay, 6 voices) 52.7 / 60.3. Heavy preset about 3x TubeSynth, light preset 1.2-1.6x. Our overlay costs about 8 points idle and 15 during the chord (overlay thread 9-10 %). The claim "costs about as much as Akai's own synths" is NOT supported; not to be written in the user guide. Not compared: Akai wavetable synths (Hype, Mini D, Jura). `measured: key61-night-2026-11-21/cpu-compare/results.md`

## Device notes (2026-11-21)

- `openmpc-pm-daemon` runs on the Key 61 (seen since about 09:11): most likely the Open MPC Plugin Manager's own daemon (the owner's install tool); not ours and not an agent's job: leave it alone, never stop it.
- Host filmstrip cache: `/data/system/var/overlay/tmp/filmstrips` (= `/var/tmp/filmstrips`, persistent on the 4.8 GB `/data`), about 449 MB per app start with Sbtest (205 MB the bare host start + 244 MB the project load of the Sbtest test project: about 204 MB of it are the images of the OTHER stock plugins in that project (Fabric, TouchFX, the AIR effects) and 39.97 MB were our OLD skin, removed by the S0 skin; the earlier reading "244 MB our skin, 5x a stock plugin" was wrong), old files never reused or deleted by the host (cleaned only when a plugin is unloaded); filled `/data` after about 12 restarts. After deleting the files `sync; echo 2 > /proc/sys/vm/drop_caches` is needed to release the space. A BOOT clears it (measured 2026-11-21 with a software reboot, `.hw-local/mpc-perf/key61-reboot-2026-11-21/`): `/usr/lib/tmpfiles.d/acvs-filmstrips.conf` has `D! /var/tmp/filmstrips 1777 - - -` ("Delete MPC filmstrip cache on each boot"); before the reboot 449,200,992 B / 220 files, after the boot with no project 204,950,824 B / 86 files, after reopening Sbtest 449,200,992 B / 220 files again; an APP restart does NOT clear it and reopening a project writes a full new set (440 files / 898 MB after one app restart). Details: TODO.md and `docs/plans/host-skin-background.md`.

**XL with the new wavetable storage (2026-11-29, package 4cb7934a).** The session's wavetable build time (`open_ms_detail_wavetables`) fell from 440.7 ms (previous package, float storage) to 3.1 ms after opening and 7.8 ms after the owner's test (views, Frame sweeps, table switches, chords); one disk-cache file of 1,640,468 B was written; MPC RSS stayed at 407,272 kB (VmHWM 410,868 kB) during the test. Not measured: the audio CPU of the int16 read (needs a bench A/B). `measured: .hw-local/mpc-perf/xl-wtstore-20261129/`
