# SynthyBoy - tests of the Python scripts (release packaging, skin, presets, docs). Added by the
# top level CMakeLists.txt when SYNTHYBOY_BUILD_TESTS is ON.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    # One ctest entry per test file, synthyboy_py_<file name without test_ and .py>: the files run in parallel (`ctest -j N`) and a failure names its file. The glob is
    # re-evaluated on every configure (CONFIGURE_DEPENDS), so a new scripts/tests/test_*.py is picked up without a line here. Each entry is the same discovery as before
    # (`unittest discover -s <dir> -p <file>`), so the imports of the files resolve exactly as in a run of the whole directory. Every file works in its own temporary
    # directory (tempfile) or only reads the repository; none needs a device (docs/dsp-knowledge/test-inventory.md).
    file(GLOB SYNTHYBOY_PY_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_*.py")
    foreach(py_test ${SYNTHYBOY_PY_TESTS})
        get_filename_component(py_file "${py_test}" NAME)
        get_filename_component(py_stem "${py_test}" NAME_WE)
        string(REGEX REPLACE "^test_" "" py_short "${py_stem}")
        add_test(NAME synthyboy_py_${py_short}
                 COMMAND "${Python3_EXECUTABLE}" -I -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}" -p "${py_file}" -v)
        # a file that takes more than about 5 s alone (measured) is label `slow` (`ctest -LE slow` is the quick set, docs/dsp-knowledge/testing.md)
        if(py_short IN_LIST SYNTHYBOY_PY_SLOW_TESTS)
            set_property(TEST synthyboy_py_${py_short} APPEND PROPERTY LABELS slow)
        endif()
    endforeach()
endif()
