# SynthyBoy - param-audit: the parameter effect audit. Added by the top level CMakeLists.txt when SYNTHYBOY_BUILD_TESTS and
# the tests are part of the build (the engine is the engine under test).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

add_library(synthyboy_param_audit_lib STATIC rig.cpp metrics.cpp contexts.cpp)
target_link_libraries(synthyboy_param_audit_lib PUBLIC synthyboy_core)
target_include_directories(synthyboy_param_audit_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(synthyboy_param_audit_lib PROPERTIES CXX_EXTENSIONS OFF)

add_executable(synthyboy_param_audit param_audit.cpp)
target_link_libraries(synthyboy_param_audit PRIVATE synthyboy_param_audit_lib)
set_target_properties(synthyboy_param_audit PROPERTIES CXX_EXTENSIONS OFF)

# The knobs of the pages without effect: the page models of the shell against the engine (built on request).
add_executable(synthyboy_knob_audit EXCLUDE_FROM_ALL knob_audit.cpp)
target_include_directories(synthyboy_knob_audit PRIVATE "${PROJECT_SOURCE_DIR}/shell-mpc" "${PROJECT_SOURCE_DIR}/core/engine")
target_link_libraries(synthyboy_knob_audit PRIVATE synthyboy_param_audit_lib Threads::Threads)
target_compile_definitions(synthyboy_knob_audit PRIVATE SYNTHYBOY_REPO_ROOT="${PROJECT_SOURCE_DIR}")
set_target_properties(synthyboy_knob_audit PROPERTIES CXX_EXTENSIONS OFF)

foreach(target synthyboy_param_audit_lib synthyboy_param_audit synthyboy_knob_audit)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endforeach()

# Stage 2: the semantic checks (own test runner of core/tests). Label `slow`: every test sweeps whole ranges (hundreds of renders).
synthyboy_add_test(synthyboy_test_param_semantics test_param_semantics.cpp LINK synthyboy_param_audit_lib)
target_include_directories(synthyboy_test_param_semantics PRIVATE "${PROJECT_SOURCE_DIR}/core/engine")
set_tests_properties(synthyboy_test_param_semantics PROPERTIES LABELS "slow;audit" TIMEOUT 1800)


# Stage 1: the scan of every key (quick density). The exit code is the verdict: a key that is DEAD and not exempt (contexts.cpp, exemptionReason) fails the test.
# Four shards, each with every fourth key: a key has its own engine, so its result does not depend on the shard.
foreach(shard RANGE 0 3)
    add_test(NAME synthyboy_param_audit_scan_${shard} COMMAND synthyboy_param_audit --quick --shard ${shard}/4 --out "${CMAKE_CURRENT_BINARY_DIR}/scan")
    set_tests_properties(synthyboy_param_audit_scan_${shard} PROPERTIES LABELS "slow;audit" TIMEOUT 3600)
endforeach()
