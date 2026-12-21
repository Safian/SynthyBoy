# Vector (NEON) paths of the engine: scalar reference, bit-identity test, status

NEON lanes aim to reproduce scalar operations in order with separate multiplication and addition, true division and [bitwise comparisons](arm-denormals.md). The inventory identifies exceptions. Native and QEMU results establish correctness only. Cross builds use `-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/<arch>.cmake` and `CMAKE_CROSSCOMPILING_EMULATOR=qemu-<arch>;-L;<sysroot>`.

## Rules the tests follow

- The [core build](../../core/CMakeLists.txt), its audio subtargets, [lane tests](../../core/tests/CMakeLists.txt), [MPC shell](../../shell-mpc/CMakeLists.txt) and [benchmarks](../../bench/CMakeLists.txt) disable floating-point contraction with `-ffp-contract=off`. Confirm code generation separately on the shipped objects.
- 32 bit ARM: the NEON always flushes subnormals and produces the default NaN; tests run there in flush-to-zero mode (`core/tests/fp_flush_mode.h`) and compare a NaN as a NaN. AArch64 runs the default and the flush-to-zero mode.
- A quick / full split where a sweep is long (`SB_TEST_FULL=1`, entries `<name>_full`, label `slow`).

## Inventory

| Vector path (file: function) | Scalar reference | Bit-identity test | Status |
|---|---|---|---|
| `dsp/simd.h` addScaled, mulAddTo, addTo, mulBy, halfSum, rampLerp (ramp4, lerp4), mulRamp | the tail loops / `mulRampScalar` | `test_simd_lanes` (both ARM), `test_mix_lanes` (rampLerp, mulAddTo; 64 bit only: NaN payloads), `test_voice_count_gain` (mulRamp) | covered |
| `dsp/simd.h` clampTo, allAbsBelow | `std::clamp`, the `!(fabs < c)` loop | `test_simd_lanes`, `test_neon_cmp` | covered; **open finding**: clampTo flushes a subnormal in flush-to-zero mode, `std::clamp` passes it on (see arm-denormals.md) |
| `dsp/neon_cmp.h` (all forms) | the float compares | `test_neon_cmp` (2^32 sweeps, native AArch64 only: too slow for qemu), `test_neon_compare_sites` (2^32 with `SB_TEST_FULL=1`, quick subset) | covered |
| `dsp/peak.h` peakAbs, peakAbsPair, stereoPeaks | `peakAbsScalar` etc. | `test_peak` (both ARM, qemu) | covered |
| `dsp/master_stage.h` | `stageReference` | `test_master_stage` (both ARM, qemu) | covered |
| `include/synthyboy/output_stage.h`, `shell-mpc/output_peak.h` | `scalarOnly` loop | `shell-mpc/tests/output_stage_lanes_host.cpp` through `shell-mpc/tests/run_output_stage_test.sh` (not in ctest) | covered (script): AArch64 passes both modes under qemu; ARMv7 passes with `FPSCR.FZ` set (run with a startup constructor), the test has no flush-to-zero case of its own there and its default-mode cases fail on 32 bit ARM by design (NEON flush) |
| `osc/wt_osc.h` dot32 / dot32Run (decimators) | explicit partial sums | `test_wt_osc_savings` (new case; dot32Run against dot32) | covered |
| `osc/wt_osc.h` pre19Run / post64Run (the two stages of the exact 4x decimator transposed, AArch64 only) | `pre19` / `post64` (the sequential sums per output; `setDecimatorRuns (false)` in the oscillator) | `test_wt_osc_savings` (`the_transposed_4x_decimator_runs_equal_the_sequential_sums_per_output`, `the_decimator_runs_give_the_bits_of_the_decimator_per_output_in_the_oscillator`) | covered on the Mac (`SB_TEST_NEON`, `-ffp-contract=off`); the AArch64 Linux object code and the XL are not checked |
| `osc/wt_osc.h` renderPlain (steady, general) | `renderPlainReference`, the scalar tail | `test_wt_osc_savings`, `test_wt_osc_opt` | covered |
| `osc/wt_osc.h` renderSimple (`kSavingOscSimple`) | `renderPlainReference` (`setReference(true)`), scalar tail | `test_wt_osc_savings` (`simple_path_matches_reference`), `test_voice` | covered in `-ffp-contract=off` build (`test_wt_osc_savings.cpp.o`: `0` fused/estimate ops); in the recorded `synthyboy_core` Apple Clang `-O3` sample (`voice.cpp.o`), `renderSimpleLanes` has `0` fused ops and the scalar `renderSimple<short>` tail has `19` scalar `fmadd` ops (`0` estimates); ARMv7/AArch64 GCC cross build not run here |
| `osc/wt_osc.h` hermite4, ffloor4, sinCycles4, warpPhase4, readGroup4, warpedGroup4, fmGroup4 | `sampleAt`, `warpPhase`, `ffloor`, `fastmath::sinCycles` | `test_warp_lanes` (+ dense sweep of the whole domain, new), `test_wt_osc_savings` | covered **in a `-ffp-contract=off` build**; **divergence in the AArch64 build without the target flag** (below) |
| `osc/morph.cpp` inverseFft, twiddleRange, interleaved store | `scalarTransform` | `test_morph_transform` | covered |
| `osc/lib_osc.cpp` mixLane | scalar loop | `test_mix_lanes`, `test_simd_lanes` | covered |
| `voice/voice.cpp` firstScaled, firstAdd, mixLane lambda, `simd::` calls | the scalar branch of each | none direct (only end to end) | **uncovered directly** (functions in an anonymous namespace / lambdas) |
| `synth_engine.cpp` `simd::mulRamp` | `mulRampScalar` | `test_voice_count_gain` | covered |
| `voice/classic_filters.h` svfPairLoopDigitalNeon, formant lanes | `svfPairLoopScalar`, `scalarLoops` | `test_warp_lanes` | covered |
| `filters-extra/src/filter_lanes.h` NeonLanes, `voice/filter_unit.h` | ScalarLanes, `scalarOnly` | `core/filters-extra/tests/test_filter_pair.cpp` (label slow), `test_filter_unit_lanes` (both ARM) | covered |
| `fx/fx_effects.h` Chorus (refreshFour, readGroup, bandGroup, ffloorFour, sinCyclesFour) | `Chorus::scalarLoops` | `test_chorus_lanes` (in `test_filter_unit_lanes`) | covered in a `-ffp-contract=off` build; see the shipped-code section |
| `sample-osc/src/sample_voice.cpp` interpN, plain read, loop crossfade | `setVectorKernels (false)` | `test_sample_vector_kernels` (both ARM) | covered |
| `granular/src/granular.cpp` grain kernel, clampFinite | `setVectorKernels (false)`, `clampFinite (.., false)` | `core/granular/tests/test_granular.cpp` | covered on AArch64 (qemu: 16 of 16); ARMv7 (qemu): 15 of 16, the output stage case (clampFinite) fails in the default mode, NEON flush; **open finding**: clampFinite zeroes a subnormal sample in flush-to-zero mode, the scalar clamp keeps it (measured, both ARM forms) |
| `spectral/src/kernels.cpp` (all kernels) | the scalar form of each (`neon = false`) | `core/spectral/tests/test_spectral.cpp` (random data), `test_spectral_lanes` (special values, both modes, both ARM) | covered |

`findPeaksVector ()` is false on 32 bit ARM (the scalar loop is faster there), so the Key 61 never runs that vector form; it is tested because the build has it.

The `clampTo` loop rounds the sample count down to complete NEON groups. Its tail handles at most three samples with the same NEON min/max operations, preserving the vector path's handling of subnormals.

## The shipped object code

The GCC 13.3 findings below describe the measured build without the global contraction flag. They do not establish parity or divergence in a current binary.

Read the object code with `objdump -d` of every object file of the audio libraries of a Release cross build: list, per function, fused multiply-add (`fmadd fmsub fnmadd fnmsub fmla fmls`; `vfma vfms vfnma vfnms`) and reciprocal / reciprocal square root estimates (`frecpe frecps frecpx frsqrte frsqrts`; `vrecpe vrecps vrsqrte vrsqrts`); `vmla.f32` is counted separately (not fused: the product is rounded first). `measured: GCC 13.3 cross compilers, Release, 75 object files per architecture`.

- **ARMv7 (Key 61, `-march=armv7-a -mfpu=neon`): 0 fused instructions, 0 estimates in all 75 objects; 394 functions use the non fused `vmla.f32` / `vmls.f32`.** The VFPv3 / NEON of that target has no fused operation and the sources have no estimate intrinsics. The check passes (`--arch arm32`, exit 0). Note that `-mfpu=neon-vfpv4` (or any VFPv4 / `-march=armv8-a` AArch32 build) would fuse: the toolchain file pins the FPU.
- **AArch64 (XL): fused operations in the scalar helpers that are defined before the first include of `dsp/simd.h`.** The pragma of `simd.h` works from the point of inclusion on; `voice.cpp` includes `voice.h` -> `lib_osc.h` -> `warp_adaa.h` -> `warp.h` first, so `warpPhase`, `warpSample`, `warpadaa::step / stepTanh` and `fastmath::sinCycles` are compiled contracted (`voice.cpp.o`: 25 x fmadd + 11 x fmsub in `warpPhase`), while `WtOsc::warpPhase4` (`wt_osc.h`, after the pragma) is not. `WtOsc::render` calls the out-of-line `warpPhase` for the samples that do not take the lane form (the odd last samples at 2x, warps without a lane form) and `warpPhase4` for the others. `measured:` the out-of-line `warpPhase` against `warpPhase4`, 800 000 lanes each (qemu-user AArch64, release flags): the phase differs in 22 367 (Sync), 182 123 (Bend), 169 479 (Formant), 68 024, 55 810, 80 598 lanes, the Formant window in 844 at tier low. One unit in the last place of a phase (6e-8 cycle), inaudible, but the NEON form and the scalar form of the same oscillator were **not** bit identical in that XL-targeted build, and no test sees it because every lane test is built with `-ffp-contract=off`.
- **Engine level, exploratory (not a clean oracle):** the same ten factory presets (`sync_saw_raw_bass bend_formant_growl formant_pop_pluck stutter_grain_kit spectral_vowel_freeze fm_digital_lead twin_warp_lead chorused_saw_solo bell_fm_ripple_lead screaming_sync_lead`, `--float32 --hash --hold 0.4`) rendered by the NEON build and by an `-DSB_NO_NEON` (scalar) build of AArch64 under qemu-user, release flags. Tier high: 6 of 10 hashes differ (all four warp presets, `bell_fm_ripple_lead`, `stutter_grain_kit`); tier low: 8 of 10 (the low tier also changes the Digital pair loop on purpose: the scalar build takes reciprocals there, `classic_filters.h`). `spectral_vowel_freeze` and `formant_pop_pluck` are equal at both tiers. The warp presets are what the contracted `warpPhase` predicts; the differences of `bell_fm_ripple_lead` and `stutter_grain_kit` were **not** bisected (HYPOTHESIS: the same contraction in another scalar helper; the granular and sample kernels themselves are equal vector against scalar in their own tests). `measured: qemu-user, no device`
- For a current ARM64 build check disassembly for fused operations outside scalar control-rate code before drawing conclusions about parity.

- **Native AArch64 comparisons.** [m-077](../measurements/README.md#m-077) covers all 2^32 float bit patterns in `synthyboy_test_neon_cmp` on MPC XL. This checks comparisons, not complete renders.
