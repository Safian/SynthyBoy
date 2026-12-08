# SynthyBoy - Serum 2 preset importer (.SerumPreset and the other Serum 2 file types -> ParamValues + content + report), compiled into synthyboy_core.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# The parser consumes bytes; the filesystem adapter resolves and stores referenced content.

set(SB_SERUM_IMPORT_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
target_sources(synthyboy_core PRIVATE
    "${SB_SERUM_IMPORT_DIR}/zstd_decode.cpp"
    "${SB_SERUM_IMPORT_DIR}/cbor_reader.cpp"
    "${SB_SERUM_IMPORT_DIR}/audio_decode.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_container.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_midi.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_map.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_import.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_voice.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_content.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_fx.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_api.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_helpers.cpp"
    "${SB_SERUM_IMPORT_DIR}/serum_plugin_import.cpp")
target_include_directories(synthyboy_core PRIVATE "${SB_SERUM_IMPORT_DIR}" "${PROJECT_SOURCE_DIR}/core/src")

if(SYNTHYBOY_BUILD_TESTS)
    find_package(Threads REQUIRED)
    synthyboy_add_test(synthyboy_test_serum_container tests/test_serum_container.cpp)
    target_include_directories(synthyboy_test_serum_container PRIVATE "${SB_SERUM_IMPORT_DIR}" "${PROJECT_SOURCE_DIR}/core/src")
    target_compile_definitions(synthyboy_test_serum_container PRIVATE
        SB_SERUM_PRESETS_DIR="${PROJECT_SOURCE_DIR}/tests/serum-presets"
        SB_SERUM_PRESETS_MAIN="${PROJECT_SOURCE_DIR}/../../../tests/serum-presets")
    # the importer: hand-built fixtures, robustness, and a gated run over tests/serum-presets
    synthyboy_add_test(synthyboy_test_serum_import tests/test_serum_import.cpp)
    target_include_directories(synthyboy_test_serum_import PRIVATE "${SB_SERUM_IMPORT_DIR}" "${PROJECT_SOURCE_DIR}/core/src")
    target_compile_definitions(synthyboy_test_serum_import PRIVATE
        SB_SERUM_PRESETS_DIR="${PROJECT_SOURCE_DIR}/tests/serum-presets"
        SB_SERUM_PRESETS_MAIN="${PROJECT_SOURCE_DIR}/../../../tests/serum-presets")
    synthyboy_add_test(synthyboy_test_serum_import_fx tests/test_serum_import_fx.cpp)
    target_include_directories(synthyboy_test_serum_import_fx PRIVATE "${SB_SERUM_IMPORT_DIR}" "${PROJECT_SOURCE_DIR}/core/src")
endif()
