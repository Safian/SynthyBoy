// SynthyBoy - core tests: main().
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Case selection: `test <substring>` runs the cases whose name contains the substring (the first argument, as always); `--only <substring>` (repeatable) runs the cases that contain any of the
// substrings; `--skip <substring>` (repeatable) leaves out the cases that contain one. CTest uses --skip / --only to run the cases with a wall clock or CPU time bound (label `timing`, RUN_SERIAL)
// in an entry of their own and the other cases of the same executable in parallel with everything else (core/tests/CMakeLists.txt, synthyboy_add_test ... TIMING_CASES).

#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <vector>

#include "test_runner.h"

int main (int argc, char** argv)
{
    auto& s = sbtest::state();
    int run = 0;
    int failedCases = 0;
    std::vector<const char*> only, skip;
    const char* filter = nullptr;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--only") == 0 && i + 1 < argc)
            only.push_back (argv[++i]);
        else if (std::strcmp (argv[i], "--skip") == 0 && i + 1 < argc)
            skip.push_back (argv[++i]);
        else if (i == 1)
            filter = argv[i];
    }
    sbtest::runStartups();
    const auto t0 = std::chrono::steady_clock::now();

    for (auto* c = s.head; c != nullptr; c = c->next)
    {
        if (filter != nullptr && std::strstr (c->name, filter) == nullptr)
            continue;
        bool listed = only.empty();
        for (const char* o : only)
            listed = listed || std::strstr (c->name, o) != nullptr;
        bool skipped = false;
        for (const char* k : skip)
            skipped = skipped || std::strstr (c->name, k) != nullptr;
        if (! listed || skipped)
            continue;

        const long before = s.failures;
        const auto caseStart = std::chrono::steady_clock::now();
        std::printf ("[ RUN  ] %s\n", c->name);
        std::fflush (stdout);
        try
        {
            c->fn();
        }
        catch (const std::exception& e)
        {
            // reported as a failure of the case: an exception out of main() is only an opaque abort (0xc0000409 on Windows) and drops the buffered output
            ++s.failures;
            std::printf ("    EXCEPTION in %s: %s\n", c->name, e.what());
        }
        catch (...)
        {
            ++s.failures;
            std::printf ("    EXCEPTION in %s: unknown\n", c->name);
        }
        ++run;
        const double caseSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - caseStart).count();
        if (s.failures != before)
        {
            ++failedCases;
            std::printf ("[ FAIL ] %s (%.2f s)\n", c->name, caseSeconds);
        }
        else
        {
            std::printf ("[  OK  ] %s (%.2f s)\n", c->name, caseSeconds);
        }
        std::fflush (stdout); // a crash of a later case (or of the process exit) must not take the output of this one with it (stdout is a pipe under ctest)
    }

    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("%d test case(s), %ld check(s), %d failed case(s), %.2f s\n", run, s.checks, failedCases, seconds);
    if (s.quickReductions != 0)
        std::printf ("quick run: %d heavy case part(s) reduced or skipped, %ld check(s) not run; SB_TEST_FULL=1 runs them all\n", s.quickReductions, s.quickSkippedChecks);
    std::fflush (stdout);
    sbtest::runShutdowns (s.startups);
    return (failedCases != 0 || run == 0) ? 1 : 0;
}
