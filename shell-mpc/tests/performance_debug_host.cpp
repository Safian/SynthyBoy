// SynthyBoy - offline developer timing counter checks.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "performance_debug.h"
#include <cstdio>
using synthyboy_mpc::PerformanceDebug;
int main()
{
    int fail=0;
    auto check=[&](bool b,const char* n){std::printf("%s %s\n",b?"PASS":"FAIL",n);fail+=!b;};
    PerformanceDebug a;
    check(!a.enabled(),"disabled by default");
    PerformanceDebug::enable(true);
    check(a.enabled(),"explicit enabling");
    a.setContentBytes(2048);
    a.recordSection(0,0.125);
    a.recordOsc(0,0.75);
    a.record(500000,48,48000,2);
    a.record(1200000,48,48000,3);
    a.record(10000000,0,48000,0);
    {
        PerformanceDebug b;b.record(250000,48,48000,1);
        auto s=PerformanceDebug::report([](int)noexcept{return "osc";});
        check(s.find("blocks=2 deadline_overruns=1 last_permille=1200 peak_permille=1200 active_voices=3 content_estimate_kib=2")!=std::string::npos,"per-instance deadline counters");
        check(s.find("perf_osc_0_0: render_us=750")!=std::string::npos,"oscillator snapshot");
        check(s.find("perf_section_0_0: us=125 name=osc")!=std::string::npos,"section timing snapshot");
        check(s.find("blocks=1 deadline_overruns=0 last_permille=250 peak_permille=250 active_voices=1")!=std::string::npos,"independent instance");
    }
    check(PerformanceDebug::report().find("perf_instance_1:")==std::string::npos,"destroy removes instance");
    PerformanceDebug::enable(false);
    check(!a.enabled()&&PerformanceDebug::report()=="perf_debug_enabled: 0\n","disable hides counters");
    return fail?1:0;
}
