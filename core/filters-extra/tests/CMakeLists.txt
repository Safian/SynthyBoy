# SynthyBoy - core/filters-extra tests.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

if(COMMAND synthyboy_add_test)
    synthyboy_add_test(synthyboy_test_filters_extra test_filters_extra.cpp test_pole_zero.cpp test_space_filter.cpp LINK synthyboy_filters_extra)
    target_include_directories(synthyboy_test_filters_extra PRIVATE "${PROJECT_SOURCE_DIR}/core/filters-extra/include")
else()
    find_package(Threads REQUIRED)
    add_executable(synthyboy_test_filters_extra
        test_filters_extra.cpp
        test_pole_zero.cpp
        test_space_filter.cpp
        "${PROJECT_SOURCE_DIR}/core/tests/test_main.cpp")
    target_link_libraries(synthyboy_test_filters_extra PRIVATE synthyboy_filters_extra synthyboy_core Threads::Threads)
    target_include_directories(synthyboy_test_filters_extra PRIVATE
        "${PROJECT_SOURCE_DIR}/core/tests"
        "${PROJECT_SOURCE_DIR}/core/filters-extra/include")
    set_target_properties(synthyboy_test_filters_extra PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_options(synthyboy_test_filters_extra PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME synthyboy_test_filters_extra COMMAND synthyboy_test_filters_extra)
    # label `slow` (more than about 5 s alone: `ctest -LE slow` is the quick set, docs/dsp-knowledge/testing.md)
    set_tests_properties(synthyboy_test_filters_extra PROPERTIES LABELS slow)
endif()
