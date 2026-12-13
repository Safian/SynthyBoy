# SynthyBoy - core tests: how the ctest entries of a test executable are registered. Included by core/CMakeLists.txt before the packages (formula, ...) and core/tests.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

# Registers the ctest entries of the test executable <name>:
#   synthyboy_register_test(name [TIMING_CASES case...])
# Without TIMING_CASES: one entry <name>. With it: the cases whose name contains one of the strings carry a wall clock or CPU time bound, so they run in an entry of their own,
# <name>_timing (label `timing`, RUN_SERIAL: ctest runs it with nothing else running), and the entry <name> runs every other case of the executable in parallel with the rest
# (test_main.cpp: --only / --skip). A case with no such bound never gets RUN_SERIAL: a whole binary is serialised only when the harness cannot split it (see the list below).
function(synthyboy_register_test name)
    cmake_parse_arguments(ARG "" "" "TIMING_CASES" ${ARGN})
    set(only_args "")
    set(skip_args "")
    foreach(case ${ARG_TIMING_CASES})
        list(APPEND only_args --only ${case})
        list(APPEND skip_args --skip ${case})
    endforeach()
    add_test(NAME ${name} COMMAND ${name} ${skip_args})
    if(ARG_TIMING_CASES)
        add_test(NAME ${name}_timing COMMAND ${name} ${only_args})
        set_tests_properties(${name}_timing PROPERTIES RUN_SERIAL TRUE LABELS timing)
        set_property(GLOBAL PROPERTY SYNTHYBOY_TIMING_ONLY_${name} "${only_args}")
        set_property(GLOBAL PROPERTY SYNTHYBOY_TIMING_SKIP_${name} "${skip_args}")
    endif()
endfunction()
