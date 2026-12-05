# SynthyBoy - paramdump: writes the whole parameter table as JSON (docs/params.json). Added by the top level CMakeLists.txt
# when SYNTHYBOY_BUILD_TESTS is ON, so it is built whenever the tests are.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_executable(synthyboy_paramdump paramdump.cpp)
target_link_libraries(synthyboy_paramdump PRIVATE synthyboy_core)
target_include_directories(synthyboy_paramdump PRIVATE "${PROJECT_SOURCE_DIR}/core/src") # number.h: the exact float formatting
set_target_properties(synthyboy_paramdump PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(synthyboy_paramdump PRIVATE /W4)
else()
    target_compile_options(synthyboy_paramdump PRIVATE -Wall -Wextra -Wpedantic)
endif()

# A smoke test: the dump runs and starts like the document the documentation expects.
add_test(NAME synthyboy_paramdump COMMAND synthyboy_paramdump)
set_tests_properties(synthyboy_paramdump PROPERTIES PASS_REGULAR_EXPRESSION "^\\{\"format\":\"synthyboy-params\"")

# The gate: docs/params.json is the dump of today's table, byte for byte.
add_test(NAME synthyboy_params_json_up_to_date
         COMMAND "${CMAKE_COMMAND}" "-DDUMP=$<TARGET_FILE:synthyboy_paramdump>" "-DDOC=${PROJECT_SOURCE_DIR}/docs/params.json"
                 "-DTMP=${CMAKE_CURRENT_BINARY_DIR}/params.json.check" -P "${CMAKE_CURRENT_SOURCE_DIR}/check_params_json.cmake")

