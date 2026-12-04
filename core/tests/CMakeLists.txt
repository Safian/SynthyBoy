# SynthyBoy - core tests (own runner, registered with CTest).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

find_package(Threads REQUIRED)

add_library(synthyboy_test_main OBJECT "${PROJECT_SOURCE_DIR}/core/tests/test_main.cpp")
target_include_directories(synthyboy_test_main PRIVATE "${PROJECT_SOURCE_DIR}/core/tests")
set_target_properties(synthyboy_test_main PROPERTIES CXX_EXTENSIONS OFF)
target_compile_features(synthyboy_test_main PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(synthyboy_test_main PRIVATE /W4)
else()
    target_compile_options(synthyboy_test_main PRIVATE -Wall -Wextra -Wpedantic)
endif()

# synthyboy_register_test (name [TIMING_CASES case...]) and the timing split: core/tests/register_test.cmake (included by core/CMakeLists.txt before the packages, which register tests too).

# Helper to register a test target with CTest:
#   synthyboy_add_test(name sources... [LINK libs...] [TIMING_CASES case...])
function(synthyboy_add_test name)
    cmake_parse_arguments(ARG "" "" "LINK;TIMING_CASES" ${ARGN})
    add_executable(${name} ${ARG_UNPARSED_ARGUMENTS} $<TARGET_OBJECTS:synthyboy_test_main>)
    target_link_libraries(${name} PRIVATE synthyboy_core Threads::Threads ${ARG_LINK})
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/core/src" "${PROJECT_SOURCE_DIR}/core/tests")
    set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    synthyboy_register_test(${name} TIMING_CASES ${ARG_TIMING_CASES})
endfunction()

# Quick / full split (docs/dsp-knowledge/testing.md, "Test suite timing and the quick set"):
#   ctest -LE slow   the quick development set (a test that takes more than about 5 s alone carries the label `slow`)
#   ctest            everything
# A binary with a few heavy cases runs them reduced (or not at all) unless SB_TEST_FULL=1 is in its environment, and says so with "[ SKIP-QUICK ]" lines (test_runner.h, sbtest::quickScaled
# and sbtest::skipInQuick). synthyboy_add_full_run (name) registers the entry "<name>_full" that runs the same executable with SB_TEST_FULL=1 under the label `slow`: the full coverage
# stays one `ctest` away.
function(synthyboy_add_full_run name)
    get_property(only_args GLOBAL PROPERTY SYNTHYBOY_TIMING_ONLY_${name})
    get_property(skip_args GLOBAL PROPERTY SYNTHYBOY_TIMING_SKIP_${name})
    add_test(NAME ${name}_full COMMAND ${name} ${skip_args})
    set_tests_properties(${name}_full PROPERTIES ENVIRONMENT "SB_TEST_FULL=1" LABELS "slow;full" TIMEOUT 1800)
    if(only_args)   # the timing cases of the executable stay in an entry of their own here too
        add_test(NAME ${name}_full_timing COMMAND ${name} ${only_args})
        set_tests_properties(${name}_full_timing PROPERTIES ENVIRONMENT "SB_TEST_FULL=1" LABELS "slow;full;timing" RUN_SERIAL TRUE TIMEOUT 1800)
    endif()
endfunction()

synthyboy_add_test(synthyboy_test_params     test_params.cpp)
synthyboy_add_test(synthyboy_test_state      test_state.cpp)
synthyboy_add_test(synthyboy_test_param_engine_keys test_param_engine_keys.cpp)
synthyboy_add_test(synthyboy_test_caps       test_engine_caps.cpp)
synthyboy_add_test(synthyboy_test_state_content test_state_content.cpp)
synthyboy_add_test(synthyboy_test_state_v4   test_state_v4.cpp)
synthyboy_add_test(synthyboy_test_macro_names test_macro_names.cpp)
target_compile_definitions(synthyboy_test_macro_names PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
synthyboy_add_test(synthyboy_test_lfo_grid   test_lfo_grid.cpp)
synthyboy_add_test(synthyboy_test_fxextra_keys test_fxextra_keys.cpp)
synthyboy_add_test(synthyboy_test_fxinstance_keys test_fxinstance_keys.cpp)
synthyboy_add_test(synthyboy_test_fxrack test_fxrack.cpp)
synthyboy_add_test(synthyboy_test_events     test_events.cpp)
synthyboy_add_test(synthyboy_test_shell_features test_shell_features.cpp)
synthyboy_add_test(synthyboy_test_preferences test_preferences.cpp)
synthyboy_add_test(synthyboy_test_preset     test_preset.cpp)
synthyboy_add_test(synthyboy_test_engine     test_engine.cpp)
synthyboy_add_test(synthyboy_test_own_engine test_own_engine.cpp)
synthyboy_add_full_run(synthyboy_test_own_engine)
target_include_directories(synthyboy_test_own_engine PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/tools/own-oracle")
synthyboy_add_test(synthyboy_test_own_param_snapshot test_own_param_snapshot.cpp)   # the block snapshot follows only the changed parameters: bit identical to the full rebuild
synthyboy_add_full_run(synthyboy_test_own_param_snapshot)
target_include_directories(synthyboy_test_own_param_snapshot PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
target_compile_definitions(synthyboy_test_own_param_snapshot PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
synthyboy_add_test(synthyboy_test_own_content_announce test_own_content_announce.cpp)   # the hand over of the content set to the audio thread: bounded, wait free, never freed under the reader (replaces global operator new/delete)
synthyboy_add_full_run(synthyboy_test_own_content_announce)
target_include_directories(synthyboy_test_own_content_announce PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_latency_plan test_own_latency_plan.cpp)   # the latency plan of the racks is derived only when a rack's reported latency moved: bit identical to deriving it every period
target_include_directories(synthyboy_test_own_latency_plan PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_process_buffers test_own_process_buffers.cpp)   # process () overwrites the whole output and reads none of it
synthyboy_add_test(synthyboy_test_own_voice test_own_voice.cpp)
target_include_directories(synthyboy_test_own_voice PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/tools/own-oracle")
synthyboy_add_test(synthyboy_test_own_fx test_own_fx.cpp)
synthyboy_add_full_run(synthyboy_test_own_fx)
target_include_directories(synthyboy_test_own_fx PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/tools/own-oracle")
synthyboy_add_test(synthyboy_test_own_osc_options test_own_osc_options.cpp)
synthyboy_add_test(synthyboy_test_own_content_opt test_own_content_opt.cpp)   # the CPU optimisations of the library oscillators change no output sample
target_include_directories(synthyboy_test_own_content_opt PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_lib_quantize_levels test_own_lib_quantize_levels.cpp)   # the Quantize level count of the library oscillators made once per call: the same bits as once per sample
target_include_directories(synthyboy_test_own_lib_quantize_levels PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_compressor_opt test_own_compressor_opt.cpp)   # the CPU optimisation of the Compressor limiter changes no output sample
target_include_directories(synthyboy_test_own_compressor_opt PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
target_compile_options(synthyboy_test_own_compressor_opt PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-ffp-contract=off>)
synthyboy_add_test(synthyboy_test_own_fastmath_edges test_own_fastmath_edges.cpp)   # edge inputs and accuracy of fastmath log2 / exp2 / pow / exp / pow10 against libm in double
target_include_directories(synthyboy_test_own_fastmath_edges PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
target_compile_options(synthyboy_test_own_fastmath_edges PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-ffp-contract=off>)
# The tests of the effect optimisation (archived-doc): every core/tests/test_fxopt_<name>.cpp is the executable synthyboy_test_fxopt_<name> (a new task adds no line here).
file(GLOB SYNTHYBOY_FXOPT_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_fxopt_*.cpp")
foreach(fxopt_src ${SYNTHYBOY_FXOPT_TEST_SOURCES})
    get_filename_component(fxopt_name "${fxopt_src}" NAME_WE)
    synthyboy_add_test(synthyboy_${fxopt_name} "${fxopt_src}")
    target_include_directories(synthyboy_${fxopt_name} PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/core/fx-extra-b" "${PROJECT_SOURCE_DIR}/core/tests")
endforeach()
foreach(fxopt_no_fma synthyboy_test_fxopt_cpu_eq synthyboy_test_fxopt_cpu_xl synthyboy_test_fxopt_hyper synthyboy_test_fxopt_hyper_ref synthyboy_test_fxopt_reverb_ref synthyboy_test_fxopt_reverb_vintage)
    target_compile_options(${fxopt_no_fma} PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-ffp-contract=off>)
endforeach()
synthyboy_add_test(synthyboy_test_preset_render_output test_preset_render_output.cpp LINK synthyboy_fx_extra_b)   # the files of synthyboy_preset_render --float32 / --hash
target_include_directories(synthyboy_test_preset_render_output PRIVATE "${PROJECT_SOURCE_DIR}/tools/preset-render" "${PROJECT_SOURCE_DIR}/core/fx-extra-b")
synthyboy_add_test(synthyboy_test_own_helper_thread test_own_helper_thread.cpp)   # the wake-up flag and the helper threads of the engine
target_include_directories(synthyboy_test_own_helper_thread PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_fx_worker_race test_own_fx_worker_race.cpp)   # the FX builder thread against the audio thread (meaningful only under ThreadSanitizer, which no script or CI job runs for it: TODO.md T-241; the slot's module is owned by the audio thread)
synthyboy_add_test(synthyboy_test_own_libkeys_warm test_own_libkeys_warm.cpp)   # libKeys () is built in prepare (), not on the audio thread (a process of its own: built once per process)
target_include_directories(synthyboy_test_own_libkeys_warm PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_osc_types test_own_osc_types.cpp TIMING_CASES own_lazy_engine_open_close_repeat)   # `ms < 500` on the open / close of an engine
synthyboy_add_full_run(synthyboy_test_own_osc_types)
target_include_directories(synthyboy_test_own_osc_types PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_memory test_own_memory_footprint.cpp)   # the heap bytes, allocation count and prepare time of OwnEngine::prepare (replaces global operator new/delete)
target_include_directories(synthyboy_test_own_memory PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_unison_cap test_own_unison_cap.cpp)
target_include_directories(synthyboy_test_own_unison_cap PRIVATE "${PROJECT_SOURCE_DIR}/bench")
synthyboy_add_test(synthyboy_test_own_sub_table test_own_sub_table.cpp)
target_include_directories(synthyboy_test_own_sub_table PRIVATE "${PROJECT_SOURCE_DIR}/bench")
synthyboy_add_test(synthyboy_test_own_filter_response test_own_filter_response.cpp)
synthyboy_add_test(synthyboy_test_own_filter_response_rates test_own_filter_response_rates.cpp TIMING_CASES own_filter_response_every_model_at_96000_is_finite_and_fast)   # CPU time ratio kMaxFftRatio
synthyboy_add_full_run(synthyboy_test_own_filter_response_rates)
synthyboy_add_test(synthyboy_test_own_filter_response_review test_own_filter_response_review.cpp)
synthyboy_add_test(synthyboy_test_own_displays test_own_displays.cpp)
synthyboy_add_test(synthyboy_test_own_osc_displays test_own_osc_displays.cpp)
target_include_directories(synthyboy_test_own_osc_displays PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_pad_pressure test_own_pad_pressure.cpp)
target_include_directories(synthyboy_test_own_pad_pressure PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
target_compile_definitions(synthyboy_test_own_pad_pressure PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# The four lane form of the warped oscillator samples against the scalar functions: a translation unit of its own with the NEON forms switched on (also on Apple's
# arm64, where the engine runs the scalar code) and without fused multiply-add, as the ARM builds that use the form are compiled. It links nothing of the engine.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_warp_lanes test_own_warp_lanes.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_warp_lanes PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_own_warp_lanes PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_warp_lanes PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_warp_lanes PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_warp_lanes PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_warp_lanes COMMAND synthyboy_test_own_warp_lanes)
    synthyboy_add_full_run(synthyboy_test_own_warp_lanes)   # the dense sweep of ffloor4 / sinCycles4 over their whole domain with SB_TEST_FULL=1 (label slow)
    # The integer NEON compares (dsp/neon_cmp.h) against the float compares on every bit pattern, and the simd.h loops built on them (NEON forms on, no fused
    # multiply-add); header only, links nothing of the engine.
    add_executable(synthyboy_test_neon_cmp test_neon_cmp.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_neon_cmp PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_neon_cmp PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_neon_cmp PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_neon_cmp PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_neon_cmp PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_neon_cmp COMMAND synthyboy_test_neon_cmp)
    synthyboy_add_full_run(synthyboy_test_neon_cmp)
    # The NEON block peak (dsp/peak.h: strip, bus, master and effect chain peaks) against the scalar loops it replaced, on every special value, default and flush-to-zero float mode; header only.
    add_executable(synthyboy_test_own_peak test_own_peak.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_peak PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_own_peak PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_peak PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_peak PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_peak PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_peak COMMAND synthyboy_test_own_peak)
    # The engine's master stage (dsp/master_stage.h) in its hoisted scalar and NEON forms against the per sample loop it replaced; header only.
    add_executable(synthyboy_test_own_master_stage test_own_master_stage.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_master_stage PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_own_master_stage PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_master_stage PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_master_stage PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_master_stage PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_master_stage COMMAND synthyboy_test_own_master_stage)
    # The voice filter (FilterUnit) and the chorus with their vector forms against their scalar loops (the --scalar-filters switch): the filters-extra sources compiled
    # into the test with the pair kernels and the NEON loops on, without fused multiply-add.
    add_executable(synthyboy_test_own_filter_unit_lanes test_own_filter_unit_lanes.cpp test_own_chorus_lanes.cpp "${PROJECT_SOURCE_DIR}/core/filters-extra/src/filter.cpp"
        "${PROJECT_SOURCE_DIR}/core/filters-extra/src/filter_types.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_filter_unit_lanes PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own"
        "${PROJECT_SOURCE_DIR}/core/filters-extra/include" "${PROJECT_SOURCE_DIR}/core/filters-extra/src")
    target_compile_features(synthyboy_test_own_filter_unit_lanes PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_filter_unit_lanes PRIVATE SB_TEST_NEON=1 SYNTHYBOY_FILTER_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_filter_unit_lanes PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_filter_unit_lanes PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_filter_unit_lanes COMMAND synthyboy_test_own_filter_unit_lanes)
endif()
# The integer NEON compares of the wavetable oscillator and of the spectral kernels (dsp/neon_cmp.h: ltZero, belowTruncation, nonNegNormalOrZero, gtNonNeg, geNonNeg) against the float compares they
# replaced, on every bit pattern (SB_TEST_FULL=1: all 2^32; the entry `..._full` has the label slow). 32 bit ARM too (qemu-user in the cross builds): the integer forms exist for its sake.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_neon_compare_sites test_own_neon_compare_sites.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_neon_compare_sites PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_own_neon_compare_sites PRIVATE cxx_std_17)
    target_compile_options(synthyboy_test_own_neon_compare_sites PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_neon_compare_sites PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_neon_compare_sites COMMAND synthyboy_test_own_neon_compare_sites)
    synthyboy_add_full_run(synthyboy_test_own_neon_compare_sites)
endif()
# The NEON forms of the spectral kernels against their scalar forms on special values (zeros of both signs, subnormals, the neighbours of the constants of the compares, infinities, NaNs, every
# lane position), default and flush-to-zero float mode; kernels.cpp compiled into the test, no library.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_spectral_lanes test_own_spectral_lanes.cpp "${PROJECT_SOURCE_DIR}/core/spectral/src/kernels.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_spectral_lanes PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/spectral/include" "${PROJECT_SOURCE_DIR}/core/sample-osc/include")
    target_compile_features(synthyboy_test_own_spectral_lanes PRIVATE cxx_std_17)
    target_compile_options(synthyboy_test_own_spectral_lanes PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_spectral_lanes PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_spectral_lanes COMMAND synthyboy_test_own_spectral_lanes)
endif()
# The NEON loops of dsp/simd.h (the routing, the ramps, the clamp, the runaway test) against the scalar loops they stand for, on special values and every length; header only.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_simd_lanes test_own_simd_lanes.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_simd_lanes PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_own_simd_lanes PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_simd_lanes PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_simd_lanes PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_simd_lanes PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_simd_lanes COMMAND synthyboy_test_own_simd_lanes)
endif()
# The vector form of the sample oscillator block kernel (SampleVoice::setVectorKernels) against its scalar form, every tier, loop mode and pitch. Links the sample oscillator library only.
add_executable(synthyboy_test_own_sample_vector_kernels test_own_sample_vector_kernels.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
target_include_directories(synthyboy_test_own_sample_vector_kernels PRIVATE "${PROJECT_SOURCE_DIR}/core/tests")
target_link_libraries(synthyboy_test_own_sample_vector_kernels PRIVATE synthyboy_sampleosc Threads::Threads)
set_target_properties(synthyboy_test_own_sample_vector_kernels PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(synthyboy_test_own_sample_vector_kernels PRIVATE $<IF:$<BOOL:${MSVC}>,/W4,-Wall -Wextra -Wpedantic -ffp-contract=off>)
add_test(NAME synthyboy_test_own_sample_vector_kernels COMMAND synthyboy_test_own_sample_vector_kernels)
# The lane mix of the library players (LibOsc::mixLane: simd::rampLerp + simd::mulAddTo) against the scalar loop, with the NEON forms on (also on Apple's arm64) and without fused multiply-add.
# 64 bit ARM only: it compares NaN payloads and subnormals in the default float mode, which the NEON of 32 bit ARM does not keep (default NaN, flush); simd_lanes covers 32 bit ARM.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_mix_lanes test_own_mix_lanes.cpp $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_mix_lanes PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own")
    target_compile_features(synthyboy_test_own_mix_lanes PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_mix_lanes PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_mix_lanes PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_mix_lanes PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_mix_lanes COMMAND synthyboy_test_own_mix_lanes)
endif()
# The NEON inverse transform of the spectral morph cycle against its scalar loops: morph.cpp and the wavetable it needs compiled into the test with the NEON form on (also on Apple's arm64) and
# without fused multiply-add; it links nothing else of the engine.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_morph_transform test_own_morph_transform.cpp "${PROJECT_SOURCE_DIR}/core/engine-own/osc/morph.cpp"
        "${PROJECT_SOURCE_DIR}/core/engine-own/osc/wavetable_bank.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_morph_transform PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own"
        "${PROJECT_SOURCE_DIR}/core/src")
    target_compile_features(synthyboy_test_own_morph_transform PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_morph_transform PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_morph_transform PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_morph_transform PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_morph_transform COMMAND synthyboy_test_own_morph_transform)
endif()
# The optimised wavetable oscillator (CPU-REVIEW-OSC.md (deleted, git show 1f606ba0b^:docs/release/CPU-REVIEW-OSC.md)) against the code it replaced (WtOsc::setReference), bit for bit on random patches; the NEON forms on, no fused multiply-add.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    add_executable(synthyboy_test_own_wt_osc_opt test_own_wt_osc_opt.cpp "${PROJECT_SOURCE_DIR}/core/engine-own/osc/morph.cpp"
        "${PROJECT_SOURCE_DIR}/core/engine-own/osc/wavetable_bank.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
    target_include_directories(synthyboy_test_own_wt_osc_opt PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own"
        "${PROJECT_SOURCE_DIR}/core/src")
    target_compile_features(synthyboy_test_own_wt_osc_opt PRIVATE cxx_std_17)
    target_compile_definitions(synthyboy_test_own_wt_osc_opt PRIVATE SB_TEST_NEON=1)
    target_compile_options(synthyboy_test_own_wt_osc_opt PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    target_link_libraries(synthyboy_test_own_wt_osc_opt PRIVATE Threads::Threads)
    add_test(NAME synthyboy_test_own_wt_osc_opt COMMAND synthyboy_test_own_wt_osc_opt)
endif()
# The second round of oscillator savings (CPU-REVIEW-OSC.md (deleted, git show 1f606ba0b^:docs/release/CPU-REVIEW-OSC.md)) against the code paths they replaced: bit for bit where the saving is bit identical, within a stated bound
# where it is not; the NEON forms on (also on Apple's arm64) and no fused multiply-add; the morph and wavetable sources only.
add_executable(synthyboy_test_own_wt_osc_savings test_own_wt_osc_savings.cpp "${PROJECT_SOURCE_DIR}/core/engine-own/osc/morph.cpp"
    "${PROJECT_SOURCE_DIR}/core/engine-own/osc/wavetable_bank.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
target_include_directories(synthyboy_test_own_wt_osc_savings PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own"
    "${PROJECT_SOURCE_DIR}/core/src")
target_compile_features(synthyboy_test_own_wt_osc_savings PRIVATE cxx_std_17)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    target_compile_definitions(synthyboy_test_own_wt_osc_savings PRIVATE SB_TEST_NEON=1)
endif()
target_compile_options(synthyboy_test_own_wt_osc_savings PRIVATE $<IF:$<BOOL:${MSVC}>,/W4,-Wall -Wextra -Wpedantic -ffp-contract=off>)
target_link_libraries(synthyboy_test_own_wt_osc_savings PRIVATE Threads::Threads)
add_test(NAME synthyboy_test_own_wt_osc_savings COMMAND synthyboy_test_own_wt_osc_savings)
# Adaptive keyframes, int16 mip storage, O(1) locate, multi-segment step crossfade and on-demand spectrum tests; portable, links morph and wavetable sources.
add_executable(synthyboy_test_own_wavetable_storage test_own_wavetable_storage.cpp "${PROJECT_SOURCE_DIR}/core/engine-own/osc/morph.cpp"
    "${PROJECT_SOURCE_DIR}/core/engine-own/osc/wavetable_bank.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
target_include_directories(synthyboy_test_own_wavetable_storage PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own"
    "${PROJECT_SOURCE_DIR}/core/src")
target_compile_features(synthyboy_test_own_wavetable_storage PRIVATE cxx_std_17)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64|arm|armv7.*)$" AND NOT MSVC)
    target_compile_definitions(synthyboy_test_own_wavetable_storage PRIVATE SB_TEST_NEON=1)
endif()
target_compile_options(synthyboy_test_own_wavetable_storage PRIVATE $<IF:$<BOOL:${MSVC}>,/W4,-Wall -Wextra -Wpedantic -ffp-contract=off>)
target_link_libraries(synthyboy_test_own_wavetable_storage PRIVATE Threads::Threads)
add_test(NAME synthyboy_test_own_wavetable_storage COMMAND synthyboy_test_own_wavetable_storage)
synthyboy_add_test(synthyboy_test_own_wavetable_registry test_own_wavetable_registry.cpp)
target_include_directories(synthyboy_test_own_wavetable_registry PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_wavetable_switch_fade test_own_wavetable_switch_fade.cpp)
target_include_directories(synthyboy_test_own_wavetable_switch_fade PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
# The Add Harmonics warp of the spectral oscillator with multiplications for the second and fourth harmonic against the loop with divisions (bit identical; the old loop is a test hook of spectral.cpp).
synthyboy_add_test(synthyboy_test_spectral_add_harmonics test_spectral_add_harmonics.cpp LINK synthyboy_spectral)
target_compile_options(synthyboy_test_spectral_add_harmonics PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-ffp-contract=off>)
# The shared decimation of the oversampled oscillator path against the decimator per unison voice (bounded float difference); portable, links only the morph and wavetable sources.
add_executable(synthyboy_test_own_wt_osc_shared_decim test_own_wt_osc_shared_decim.cpp "${PROJECT_SOURCE_DIR}/core/engine-own/osc/morph.cpp"
    "${PROJECT_SOURCE_DIR}/core/engine-own/osc/wavetable_bank.cpp" $<TARGET_OBJECTS:synthyboy_test_main>)
target_include_directories(synthyboy_test_own_wt_osc_shared_decim PRIVATE "${PROJECT_SOURCE_DIR}/core/tests" "${PROJECT_SOURCE_DIR}/core/include" "${PROJECT_SOURCE_DIR}/core/engine-own"
    "${PROJECT_SOURCE_DIR}/core/src")
target_compile_features(synthyboy_test_own_wt_osc_shared_decim PRIVATE cxx_std_17)
target_compile_options(synthyboy_test_own_wt_osc_shared_decim PRIVATE $<IF:$<BOOL:${MSVC}>,/W4,-Wall -Wextra -Wpedantic -ffp-contract=off>)
target_link_libraries(synthyboy_test_own_wt_osc_shared_decim PRIVATE Threads::Threads)
add_test(NAME synthyboy_test_own_wt_osc_shared_decim COMMAND synthyboy_test_own_wt_osc_shared_decim)
# A legato note takes the envelope scaling of its voice control step also while nothing of the voice is modulated (CPU-REVIEW-VOICE-MOD.md (deleted, git show 1f606ba0b^:docs/release/CPU-REVIEW-VOICE-MOD.md) V1 side note).
synthyboy_add_test(synthyboy_test_own_voice_legato_env test_own_voice_legato_env.cpp)
target_include_directories(synthyboy_test_own_voice_legato_env PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_voice_opt test_own_voice_opt.cpp)   # the CPU optimisations of the voice control and the matrix change no sample and no display value
synthyboy_add_full_run(synthyboy_test_own_voice_opt)
target_include_directories(synthyboy_test_own_voice_opt PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
target_compile_definitions(synthyboy_test_own_voice_opt PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# (the kept copy of modulatedValue (ref/mod_value_before.h) is compared bit for bit with the one of the core, which is built without contraction)
target_compile_options(synthyboy_test_own_voice_opt PRIVATE $<$<NOT:$<BOOL:${MSVC}>>:-ffp-contract=off>)
synthyboy_add_test(synthyboy_test_own_fx_mute test_own_fx_mute.cpp)   # an effect whose mix is exactly 0 is not processed (economy group Control)
target_include_directories(synthyboy_test_own_fx_mute PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_fx_makeup test_own_fx_makeup.cpp)   # the tier level makeup of the bypassed effects
target_include_directories(synthyboy_test_own_fx_makeup PRIVATE "${PROJECT_SOURCE_DIR}/bench")
synthyboy_add_test(synthyboy_test_own_fx_budget test_own_fx_budget.cpp)   # the FX cost budget of a tier (Quality::fxBudgetPct)
target_include_directories(synthyboy_test_own_fx_budget PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
# The output stage of the shells (core/include/synthyboy/output_stage.h) on every factory preset, chord and single note, Key 61 and XL profiles, at several make-up gains:
# never above the ceiling, finite, no safety clip, no loudness inversion; prints the gain reduction per category. Needs the factory content packs as a store (links by pack id).
set(SYNTHYBOY_OUTPUT_STAGE_STORE "${CMAKE_CURRENT_BINARY_DIR}/output-stage-content-store")
file(MAKE_DIRECTORY "${SYNTHYBOY_OUTPUT_STAGE_STORE}")
file(CREATE_LINK "${PROJECT_SOURCE_DIR}/content/factory-wavetables" "${SYNTHYBOY_OUTPUT_STAGE_STORE}/com.safian.synthyboy.factory-wavetables" SYMBOLIC COPY_ON_ERROR)
file(CREATE_LINK "${PROJECT_SOURCE_DIR}/content/factory-samples" "${SYNTHYBOY_OUTPUT_STAGE_STORE}/com.safian.synthyboy.factory-samples" SYMBOLIC COPY_ON_ERROR)
synthyboy_add_test(synthyboy_test_output_stage_presets test_output_stage_presets.cpp)
target_include_directories(synthyboy_test_output_stage_presets PRIVATE "${PROJECT_SOURCE_DIR}/shell-mpc")
target_compile_definitions(synthyboy_test_output_stage_presets PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SYNTHYBOY_TEST_CONTENT_STORE="${SYNTHYBOY_OUTPUT_STAGE_STORE}")
set_tests_properties(synthyboy_test_output_stage_presets PROPERTIES LABELS slow TIMEOUT 1800)
synthyboy_add_test(synthyboy_test_output_stage test_output_stage.cpp)
# The voice-count gain of the own engine (docs/dsp-knowledge/voice-control.md; the specification: git show 92a7901cf^:docs/release/VOICE-COUNT-GAIN-SPEC.md): acceptance tests on every factory preset.
synthyboy_add_test(synthyboy_test_own_voice_count_gain test_own_voice_count_gain.cpp)
target_include_directories(synthyboy_test_own_voice_count_gain PRIVATE "${PROJECT_SOURCE_DIR}/shell-mpc" "${PROJECT_SOURCE_DIR}/core/engine-own")
target_compile_definitions(synthyboy_test_own_voice_count_gain PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SYNTHYBOY_TEST_CONTENT_STORE="${SYNTHYBOY_OUTPUT_STAGE_STORE}")
set_tests_properties(synthyboy_test_own_voice_count_gain PROPERTIES LABELS slow TIMEOUT 1800)
synthyboy_add_test(synthyboy_test_own_profile test_own_profile.cpp)   # the economy groups of a quality (the device profiles of shell-mpc/device_profile.h)
target_include_directories(synthyboy_test_own_profile PRIVATE "${PROJECT_SOURCE_DIR}/bench")
synthyboy_add_test(synthyboy_test_rt         test_rt_alloc.cpp)   # replaces global operator new/delete
synthyboy_add_test(synthyboy_test_threads    test_threads.cpp)    # meaningful only under ThreadSanitizer; no script and no CI job builds the core tests with a sanitizer (by hand: docs/dsp-knowledge/testing.md, TODO.md T-241)

# Tests whose pass / fail depends on a CPU time or wall clock bound carry the label `timing` and RUN_SERIAL: ctest does not run them next to another test, so `ctest -j N` cannot make them
# flaky (every other test runs in parallel). No limit is loosened. `ctest -L timing` runs just these; `ctest -LE timing` is the part that is parallel safe by construction.
# A binary with a bound in a few cases only is split (synthyboy_register_test ... TIMING_CASES): its <name>_timing entry is serial, the other cases run in parallel:
#   own_osc_types (own_lazy_engine_open_close_repeat), own_filter_response_rates (own_filter_response_every_model_at_96000_is_finite_and_fast); in their own CMake files:
#   fx_extra_b (conv_realfft_speed, conv_live_matches_direct_and_beats_reference_speed), formula (formula_fuzz_1000_strings), vital_import (vi_real_presets_if_present).
# Whole binaries serialised because every case measures time or the harness is not used: (the bounds)
#   own_filter_response     one response compute under 5 ms (thread CPU time, best of 5)
#   own_osc_displays        one display compute under 5 ms (thread CPU time, best of 10)
#   own_helper_thread       a helper thread joins within 2 s of the wake-up (wall clock)
#   fxopt_hyper, fxopt_reverb_vintage   CPU time ratios of the live effect against the reference (limits 0.70 / 0.85 and 0.85)
foreach(timing_test synthyboy_test_own_filter_response synthyboy_test_own_osc_displays synthyboy_test_own_helper_thread synthyboy_test_fxopt_hyper synthyboy_test_fxopt_reverb_vintage)
    if(TEST ${timing_test})
        set_tests_properties(${timing_test} PROPERTIES RUN_SERIAL TRUE)
        set_property(TEST ${timing_test} APPEND PROPERTY LABELS timing)
    endif()
endforeach()

# Fuzz smoke (garbage / mutated documents into every parser, fixed seeds, bounded; most useful under ASan + UBSan, which no script or CI job runs for the core tests: docs/dsp-knowledge/testing.md, TODO.md T-241). Seeds: the factory presets
# and the modern wavetable synth fixtures of the importer's tests. SYNTHYBOY_FUZZ_SCALE=N in the environment multiplies the iterations.
synthyboy_add_test(synthyboy_fuzz_smoke fuzz_smoke.cpp "${PROJECT_SOURCE_DIR}/core/vital-import/tests/fixtures.cpp"
    LINK synthyboy_fx_extra_b synthyboy_sampleosc)
target_include_directories(synthyboy_fuzz_smoke PRIVATE "${PROJECT_SOURCE_DIR}/core/vital-import" "${PROJECT_SOURCE_DIR}/core/vital-import/tests"
    "${PROJECT_SOURCE_DIR}/core/fx-extra-b")
target_compile_definitions(synthyboy_fuzz_smoke PRIVATE SYNTHYBOY_FUZZ_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# The user content library of the shells (WP-01): store, references, Missing Files logic, library, modern wavetable synth import inside the plugin (synthetic fixtures)
synthyboy_add_test(synthyboy_test_wavetable_file test_wavetable_file.cpp)
target_compile_definitions(synthyboy_test_wavetable_file PRIVATE SYNTHYBOY_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}" SYNTHYBOY_TEST_CONTENT_STORE="${SYNTHYBOY_OUTPUT_STAGE_STORE}")
synthyboy_add_test(synthyboy_test_wavetable_catalogue test_wavetable_catalogue.cpp)
synthyboy_add_test(synthyboy_test_user_content test_user_content.cpp "${PROJECT_SOURCE_DIR}/core/vital-import/tests/fixtures.cpp")
target_include_directories(synthyboy_test_user_content PRIVATE "${PROJECT_SOURCE_DIR}/core/vital-import" "${PROJECT_SOURCE_DIR}/core/vital-import/tests")
# GROUPD (WP-14 / 15 / 16): sample -> wavetable, frame <-> LFO shape, WAV of a render, the offline render driver on the own engine
synthyboy_add_test(synthyboy_test_wave_convert test_wave_convert.cpp)
synthyboy_add_test(synthyboy_test_own_ladder_range test_own_ladder_range.cpp)
target_include_directories(synthyboy_test_own_ladder_range PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_morph_range test_own_morph_range.cpp)
target_include_directories(synthyboy_test_own_morph_range PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_comb_pitch test_own_comb_pitch.cpp)
target_include_directories(synthyboy_test_own_comb_pitch PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
synthyboy_add_test(synthyboy_test_own_engine_fixes test_own_engine_fixes.cpp)
synthyboy_add_test(synthyboy_test_own_filter_styles test_own_filter_styles.cpp)
target_include_directories(synthyboy_test_own_filter_styles PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/core/filters-extra/include")
synthyboy_add_test(synthyboy_test_own_diode_probe test_own_diode_probe.cpp)
target_include_directories(synthyboy_test_own_diode_probe PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/core/filters-extra/include")
synthyboy_add_test(synthyboy_test_own_filter_savings test_own_filter_savings.cpp)   # the CPU savings of the classic voice filters against the code they replaced (bit for bit, or within a stated bound)
synthyboy_add_full_run(synthyboy_test_own_filter_savings)
target_include_directories(synthyboy_test_own_filter_savings PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own" "${PROJECT_SOURCE_DIR}/core/filters-extra/include")
target_compile_options(synthyboy_test_own_filter_savings PRIVATE -ffp-contract=off)
synthyboy_add_test(synthyboy_test_own_keys_claimed test_own_keys_claimed.cpp)
synthyboy_add_test(synthyboy_test_own_note_storm test_own_note_storm.cpp)
synthyboy_add_test(synthyboy_test_own_content_policy test_own_content_policy.cpp)
synthyboy_add_test(synthyboy_test_own_convolve_bypass test_own_convolve_bypass.cpp)
target_include_directories(synthyboy_test_own_convolve_bypass PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")   # Convolve is bypassed at tier low (quality.h) also with an impulse loaded
# The aliasing tests of archived-doc every core/tests/test_own_alias_<name>.cpp is registered as synthyboy_test_own_alias_<name> (a new task adds no line here).
file(GLOB SYNTHYBOY_ALIAS_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_own_alias_*.cpp")
foreach(alias_src ${SYNTHYBOY_ALIAS_TEST_SOURCES})
    get_filename_component(alias_name "${alias_src}" NAME_WE)
    string(REGEX REPLACE "^test_own_alias_" "" alias_short "${alias_name}")
    synthyboy_add_test(synthyboy_test_own_alias_${alias_short} "${alias_src}")
    target_include_directories(synthyboy_test_own_alias_${alias_short} PRIVATE "${PROJECT_SOURCE_DIR}/core/engine-own")
endforeach()

# tests of the measurement helpers (bench/perf/*.h): every core/tests/perf/test_perf_*.cpp is one test executable named synthyboy_<file name>
file(GLOB SYNTHYBOY_PERF_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/perf/test_perf_*.cpp")
foreach(src ${SYNTHYBOY_PERF_TESTS})
    get_filename_component(perf_test_name ${src} NAME_WE)
    synthyboy_add_test(synthyboy_${perf_test_name} ${src})
    target_include_directories(synthyboy_${perf_test_name} PRIVATE "${PROJECT_SOURCE_DIR}/bench")
endforeach()

# More than about 5 s alone (measured, docs/dsp-knowledge/testing.md): not part of the quick set (`ctest -LE slow`). The tests that already carry the label are set where they are
# defined (output_stage_presets, own_voice_count_gain above; the audit and preset_sanity tests in their own directories); the binaries with an SB_TEST_FULL switch stay in the quick set.
foreach(slow_test synthyboy_test_own_lib_quantize_levels synthyboy_test_rt synthyboy_test_own_note_storm synthyboy_test_own_filter_response
                  synthyboy_test_fxopt_reverb_vintage)
    if(TEST ${slow_test})
        set_property(TEST ${slow_test} APPEND PROPERTY LABELS slow)
    endif()
endforeach()

# Fail on develop today, in a serial run too (found by the T-240 phase 2 run of the quick set, 2026-12-04, Apple arm64; TODO.md T-274): label known_failing, out of the quick set until fixed.
foreach(failing_test synthyboy_test_own_profile synthyboy_test_wavetable_file synthyboy_test_own_convolve_bypass synthyboy_test_own_helper_thread)
    if(TEST ${failing_test})
        set_property(TEST ${failing_test} APPEND PROPERTY LABELS known_failing)
    endif()
endforeach()
