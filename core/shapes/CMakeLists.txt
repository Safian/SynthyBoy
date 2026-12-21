# SynthyBoy - core/shapes: free-form shape evaluator.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(synthyboy_shapes STATIC
    src/shape.cpp)

target_include_directories(synthyboy_shapes
    PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

target_compile_features(synthyboy_shapes PUBLIC cxx_std_17)
set_target_properties(synthyboy_shapes PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF)

synthyboy_apply_cxx_flags(synthyboy_shapes)
target_compile_options(synthyboy_shapes PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)

if(SYNTHYBOY_BUILD_TESTS)
    add_subdirectory(tests)
endif()
