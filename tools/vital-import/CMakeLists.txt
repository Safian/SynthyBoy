# SynthyBoy - workstation-only Vital parity adapter.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_executable(synthyboy_vital_import vital_import_cli.cpp vital_import.cpp
    vital_map.cpp vital_content.cpp json_reader.cpp builtin_ref.cpp wavetable_render.cpp)
target_link_libraries(synthyboy_vital_import PRIVATE synthyboy_core)
target_include_directories(synthyboy_vital_import PRIVATE "${PROJECT_SOURCE_DIR}/core/src")
