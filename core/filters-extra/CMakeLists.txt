# SynthyBoy - core/filters-extra: classic wavetable synth filter collection.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(synthyboy_filters_extra STATIC
    src/filter_types.cpp
    src/loop_filter.cpp
    src/pole_zero.cpp
    src/space_filter.cpp
    src/stage_filter.cpp
)

target_include_directories(synthyboy_filters_extra
    PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_features(synthyboy_filters_extra PUBLIC cxx_std_17)
set_target_properties(synthyboy_filters_extra PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF)

synthyboy_apply_cxx_flags(synthyboy_filters_extra)
target_compile_options(synthyboy_filters_extra PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)

target_link_libraries(synthyboy_core PUBLIC synthyboy_filters_extra)

if(SYNTHYBOY_BUILD_TESTS)
    add_subdirectory(tests)
endif()
