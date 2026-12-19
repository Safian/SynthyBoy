# SynthyBoy - tests of the Python scripts (release packaging, skin, presets, docs). Added by the
# top level CMakeLists.txt when SYNTHYBOY_BUILD_TESTS is ON.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    # One ctest entry per test file, synthyboy_py_<file name without test_ and .py>: the files run in parallel (`ctest -j N`) and a failure names its file. The glob is
    # re-evaluated on every configure (CONFIGURE_DEPENDS), so a new scripts/tests/test_*.py is picked up without a line here. Each entry is the same discovery as before
    # (`unittest discover -s <dir> -p <file>`). Every file works in its own temporary
    # directory (tempfile) or only reads the repository; none needs a device.
    # More than about 5 s alone (measured on the Mac): label `slow` (`ctest -LE slow` is the quick set, docs/dsp-knowledge/testing.md).
    set(SYNTHYBOY_PY_SLOW_TESTS skin_sync skin_archives_match_generator skin_package_validation native_component_isolation package_mpc_release mpc_developer_install skin_studio_package skin_studio_palette studio_skin_variant)
    file(GLOB SYNTHYBOY_PY_TESTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_*.py" "${PROJECT_SOURCE_DIR}/util/skine_editor/tests/test_*.py")
    foreach(py_test ${SYNTHYBOY_PY_TESTS})
        get_filename_component(py_file "${py_test}" NAME)
        get_filename_component(py_stem "${py_test}" NAME_WE)
        string(REGEX REPLACE "^test_" "" py_short "${py_stem}")
        # run_py_test.py: the same discovery, the repository root on sys.path; exit 77 (shown as "Not Run") when only Pillow / numpy / pypdf are missing in this Python
        add_test(NAME synthyboy_py_${py_short}
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run_py_test.py" "${py_test}")
        set_tests_properties(synthyboy_py_${py_short} PROPERTIES SKIP_RETURN_CODE 77)
        if(py_short IN_LIST SYNTHYBOY_PY_SLOW_TESTS)
            set_property(TEST synthyboy_py_${py_short} APPEND PROPERTY LABELS slow)
        endif()
    endforeach()
endif()

# The Python tests that live next to the code they test, one ctest entry per file, the same names (synthyboy_py_<name>): they run in their own directory (they import
# their siblings), no device.
if(Python3_Interpreter_FOUND)
    file(GLOB SYNTHYBOY_PY_XL_UI_TESTS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/scripts/xl-ui-test/test_*.py")
    foreach(py_test ${SYNTHYBOY_PY_XL_UI_TESTS})
        get_filename_component(py_file "${py_test}" NAME)
        get_filename_component(py_stem "${py_test}" NAME_WE)
        string(REGEX REPLACE "^test_" "" py_short "${py_stem}")
        add_test(NAME synthyboy_py_xl_ui_${py_short}
                 COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s . -p "${py_file}"
                 WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/scripts/xl-ui-test")
    endforeach()
    if(EXISTS "${PROJECT_SOURCE_DIR}/.agents/skills/mpc-open-screen/test_mpc_screen.py")
        add_test(NAME synthyboy_py_mpc_open_screen
                 COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s . -p test_mpc_screen.py
                 WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/.agents/skills/mpc-open-screen")
    endif()
    add_test(NAME synthyboy_factory_pack_verifies
             COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/verify-content-pack.py"
                     "${PROJECT_SOURCE_DIR}/content/presets")
    foreach(pack factory-wavetables factory-samples)
        add_test(NAME synthyboy_${pack}_verifies
                 COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/verify-content-pack.py"
                         "${PROJECT_SOURCE_DIR}/content/${pack}")
    endforeach()
    add_test(NAME synthyboy_mpc_browser_presets
             COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/check-xpl-set.py"
                     "${PROJECT_SOURCE_DIR}/content")
endif()
