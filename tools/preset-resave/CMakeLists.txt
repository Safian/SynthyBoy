# SynthyBoy - preset-resave: rewrites the .sbpreset files of a directory through the core's own writer (see preset_resave.cpp). Added by the top level
# CMakeLists.txt when SYNTHYBOY_BUILD_TESTS is ON. Not a test: a maintenance tool for the committed presets.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_executable(synthyboy_preset_resave preset_resave.cpp)
target_link_libraries(synthyboy_preset_resave PRIVATE synthyboy_core)
set_target_properties(synthyboy_preset_resave PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(synthyboy_preset_resave PRIVATE -Wall -Wextra -Wpedantic)
