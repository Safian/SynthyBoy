# SynthyBoy - preset-render: renders the factory presets through an engine at every quality tier and checks them (finite, not silent,
# no clipping, bounded tail); prints the level spread and the velocity curve. Added by the top level CMakeLists.txt when
# SYNTHYBOY_BUILD_TESTS is ON.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_executable(synthyboy_preset_render preset_render.cpp)
target_link_libraries(synthyboy_preset_render PRIVATE synthyboy_core synthyboy_fx_extra_b)
target_include_directories(synthyboy_preset_render PRIVATE "${PROJECT_SOURCE_DIR}/core/fx-extra-b")
set_target_properties(synthyboy_preset_render PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(synthyboy_preset_render PRIVATE -Wall -Wextra -Wpedantic)

add_executable(synthyboy_ref_render ref_render.cpp)
target_link_libraries(synthyboy_ref_render PRIVATE synthyboy_core)
set_target_properties(synthyboy_ref_render PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(synthyboy_ref_render PRIVATE -Wall -Wextra -Wpedantic)

add_executable(synthyboy_fx_replay fx_replay.cpp)
target_link_libraries(synthyboy_fx_replay PRIVATE synthyboy_core synthyboy_fx_extra_b)
target_include_directories(synthyboy_fx_replay PRIVATE "${PROJECT_SOURCE_DIR}/core/engine" "${PROJECT_SOURCE_DIR}/core/fx-extra-b")
target_compile_options(synthyboy_fx_replay PRIVATE -Wall -Wextra -Wpedantic)

# level-probe: the levels of every factory preset after the shells' output stage, for the levelling against the stock MPC instruments (the levelling done by hand).
add_executable(synthyboy_level_probe level_probe.cpp)
target_link_libraries(synthyboy_level_probe PRIVATE synthyboy_core)
set_target_properties(synthyboy_level_probe PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(synthyboy_level_probe PRIVATE -Wall -Wextra -Wpedantic)

# The gate: every factory preset x 3 tiers passes the checks (the velocity sweep is off here, it is for the report).
# Label `slow` like the other audio quality gates.
# The gate runs on the OWN engine, the one every shell ships (one engine). Thresholds are unchanged.
# The files the presets of sound set batch 2 name (wavetables, samples, instruments, impulse responses: pack id + file) are read from a content store, <root>/<pack id>/<file>:
# links to the factory packs content/factory-* named by their ids (the shell reads them from Content/packs/<pack id>, scripts/build-mpc.sh). Without a store a sample, granular,
# spectral or multisample oscillator is silent and Convolve absent, and the gate would not check what those presets sound like.
set(SYNTHYBOY_CONTENT_STORE "${CMAKE_CURRENT_BINARY_DIR}/content-store")
file(MAKE_DIRECTORY "${SYNTHYBOY_CONTENT_STORE}")
file(CREATE_LINK "${PROJECT_SOURCE_DIR}/content/factory-wavetables" "${SYNTHYBOY_CONTENT_STORE}/com.safian.synthyboy.factory-wavetables" SYMBOLIC COPY_ON_ERROR)
file(CREATE_LINK "${PROJECT_SOURCE_DIR}/content/factory-samples" "${SYNTHYBOY_CONTENT_STORE}/com.safian.synthyboy.factory-samples" SYMBOLIC COPY_ON_ERROR)

# Low and high tiers are checked on the shared render pass in core/tests/test_output_stage_presets.cpp; preset_sanity checks the medium tier here.
add_test(NAME synthyboy_preset_sanity
         COMMAND synthyboy_preset_render --tier medium --presets "${PROJECT_SOURCE_DIR}/content/presets" --content-dir "${SYNTHYBOY_CONTENT_STORE}" --summary-only)
set_tests_properties(synthyboy_preset_sanity PROPERTIES LABELS slow TIMEOUT 1500)

# The velocity spread gate (measured m-090): the post stage peak of velocity 127 minus velocity 64 of every factory preset is at most 14 dB, and no chord peaks above -0.55 dBFS, on both device profiles.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME synthyboy_preset_velocity_spread
             COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/check-preset-vel-spread.py"
                     --probe "$<TARGET_FILE:synthyboy_level_probe>" --presets "${PROJECT_SOURCE_DIR}/content/presets" --content-dir "${SYNTHYBOY_CONTENT_STORE}")
    set_tests_properties(synthyboy_preset_velocity_spread PROPERTIES LABELS slow TIMEOUT 1500)
endif()

# Optional workstation-only A/B probe. The user supplies a JUCE checkout and the reference plug-in.
set(SYNTHYBOY_PROBE_JUCE "" CACHE PATH "Local JUCE checkout for the MIDI performance probe")
if(SYNTHYBOY_PROBE_JUCE AND NOT CMAKE_CROSSCOMPILING)
    add_subdirectory("${SYNTHYBOY_PROBE_JUCE}" "${CMAKE_CURRENT_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
    add_executable(synthyboy_performance_probe performance_probe.cpp)
    target_include_directories(synthyboy_performance_probe PRIVATE "${PROJECT_SOURCE_DIR}/core/serum-import/tests")
    target_compile_definitions(synthyboy_performance_probe PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(synthyboy_performance_probe PRIVATE synthyboy_core juce::juce_audio_processors)
endif()
