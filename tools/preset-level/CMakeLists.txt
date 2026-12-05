# SynthyBoy - preset-level: the levelling tool of the factory presets (see preset_level.cpp); preset_level.h is shared with core/tests/test_output_stage_presets.cpp.
# Added by the top level CMakeLists.txt when SYNTHYBOY_BUILD_TESTS is ON. Not a test: a maintenance tool, run by scripts/level-presets.py.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_executable(synthyboy_preset_level preset_level.cpp)
target_link_libraries(synthyboy_preset_level PRIVATE synthyboy_core)
set_target_properties(synthyboy_preset_level PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(synthyboy_preset_level PRIVATE -Wall -Wextra -Wpedantic)
