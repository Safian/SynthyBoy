# Vector (NEON) paths of the engine: scalar reference, bit-identity test, status

NEON lanes aim to reproduce scalar operations in order with separate multiplication and addition, true division (`WtOsc::div4` on 32 bit ARM: a reciprocal estimate with two Newton steps) and [bitwise comparisons](arm-denormals.md). The inventory identifies exceptions. Native and QEMU results establish correctness only. Cross builds use `-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/<arch>.cmake` and `CMAKE_CROSSCOMPILING_EMULATOR=qemu-<arch>;-L;<sysroot>`.

## Multiply and add

`dsp/neon_mla.h` holds `a + b c` and `a - b c`. On 32 bit ARM they are `vmla` / `vmls`: two roundings, the bits of the two operations, at the price of the multiply. On AArch64 they stay two operations, since the only form there is fused. The Cortex-A17 runs a q operation as two d operations, so a wider register saves nothing by itself [m-1185](../measurements/README.md#m-1185): remove operations or keep independent chains side by side for the latency.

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
| `include/synthyboy/output_stage.h`, `shell-mpc/output_peak.h` | `scalarOnly` loop | `shell-mpc/tests/output_stage_lanes_host.cpp` through `shell-mpc/tests/run_output_stage_test.sh` (not in ctest) | covered (script) on AArch64; on ARMv7 only with `FPSCR.FZ` set: the test has no flush-to-zero case of its own there and its default-mode cases fail on 32 bit ARM by design (NEON flush) |
| `osc/classic_wt_output.h` readOctaveRun, halfbandRun | `readOctaveTable`, `halfbandSample` | `test_single_carrier` (built with `SB_TEST_NEON=1`) | covered within a tolerance: the read kernel is a table of 128 phases with a line between them |
| `osc/wt_osc.h` dot32 / dot32Run (decimators) | explicit partial sums | none | covered |
| `osc/wt_osc.h` pre19Run / post64Run (the two stages of the exact 4x decimator transposed, AArch64 only) | `pre19` / `post64` (the sequential sums per output; `setDecimatorRuns (false)` in the oscillator) | none | covered on the Mac (`SB_TEST_NEON`, `-ffp-contract=off`) |
| `osc/wt_osc.h` renderPlain (steady, general) | `renderPlainReference`, the scalar tail | `test_wt_osc_opt` | covered |
| `osc/wt_osc.h` renderSimple (`kSavingOscSimple`) | `renderPlainReference` (`setReference(true)`), scalar tail | `test_voice` | covered in a `-ffp-contract=off` build |
| `osc/wt_osc.h` hermite4, ffloor4, sinCycles4, warpPhase4, readGroup4, warpedGroup4 | `sampleAt`, `warpPhase`, `ffloor`, `fastmath::sinCycles` | `test_warp_lanes` (+ dense sweep of the whole domain) | covered in a `-ffp-contract=off` build |
| `osc/morph.cpp` inverseFft, twiddleRange, interleaved store | `scalarTransform` | `test_morph_transform` | covered |
| `osc/lib_osc.cpp` mixLane | scalar loop | `test_mix_lanes`, `test_simd_lanes` | covered |
| `voice/voice.cpp` firstScaled, firstAdd, mixLane lambda, `simd::` calls | the scalar branch of each | none direct (only end to end) | **uncovered directly** (functions in an anonymous namespace / lambdas) |
| `synth_engine.cpp` `simd::mulRamp` | `mulRampScalar` | `test_voice_count_gain` | covered |
| `voice/classic_filters.h` svfPairLoopDigitalNeon, formant lanes | `svfPairLoopScalar`, `scalarLoops` | `test_warp_lanes` | covered |
| `filters-extra/src/filter_lanes.h` NeonLanes, `voice/filter_unit.h` | ScalarLanes, `scalarOnly` | `test_filter_unit_lanes` (both ARM) | covered |
| `fx/fx_effects.h` Chorus readGroup | the `#else` scalar branch (compile time) | none direct | **uncovered directly** |
| `sample-osc/src/sample_voice.cpp` interpN, plain read, loop crossfade | `setVectorKernels (false)` | `test_sample_vector_kernels` (both ARM) | covered |
| `granular/src/granular.cpp` grain kernel, clampFinite | `setVectorKernels (false)`, `clampFinite (.., false)` | `core/granular/tests/test_granular.cpp` | covered on AArch64; on ARMv7 the output stage case (clampFinite) fails in the default mode, NEON flush; **open finding**: clampFinite zeroes a subnormal sample in flush-to-zero mode, the scalar clamp keeps it (both ARM forms) |
| `spectral/src/kernels.cpp` (all kernels) | the scalar form of each (`neon = false`) | `core/spectral/tests/test_spectral.cpp` (random data), `test_spectral_lanes` (special values, both modes, both ARM) | covered |

`findPeaksVector ()` is false on 32 bit ARM (the scalar loop is faster there), so the Key 61 never runs that vector form; it is tested because the build has it.

The `clampTo` loop rounds the sample count down to complete NEON groups. Its tail handles at most three samples with the same NEON min/max operations, preserving the vector path's handling of subnormals.

## The shipped object code

Read the object code with `objdump -d` of every object file of the audio libraries of a Release cross build. List, per function, fused multiply-add (`fmadd fmsub fnmadd fnmsub fmla fmls`; `vfma vfms vfnma vfnms`) and reciprocal or reciprocal square root estimates (`frecpe frecps frecpx frsqrte frsqrts`; `vrecpe vrecps vrsqrte vrsqrts`). Count `vmla.f32` separately: it is not fused, the product is rounded first. Check for fused operations outside scalar control-rate code before drawing conclusions about parity. The ARMv7 toolchain file pins an FPU without fused operations (`-mfpu=neon`); `-mfpu=neon-vfpv4` or an `-march=armv8-a` AArch32 build would fuse.

[m-077](../measurements/README.md#m-077) covers all 2^32 float bit patterns in `synthyboy_test_neon_cmp` natively on MPC XL. This checks comparisons, not complete renders.
