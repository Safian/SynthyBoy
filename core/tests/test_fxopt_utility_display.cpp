// SynthyBoy - core tests: Utility high/low-pass display compared with native DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <complex>
#include <vector>
#include "synthyboy/fx/utility.h"
#include "test_runner.h"
#include "../../shell-mpc/ui/fx_displays/utility.h"

namespace disp = synthyboy_mpc::ui::fxdisp;

namespace
{
double magnitude (const std::vector<float>& impulse, float hz, float sampleRate)
{
    const auto step = std::polar (1.0, -6.283185307179586 * hz / sampleRate);
    auto z = std::complex<double> (1.0), response = std::complex<double> ();
    for (float sample : impulse)
    {
        response += static_cast<double> (sample) * z;
        z *= step;
    }
    return std::abs (response);
}
}

TEST (utility_display_matches_native_digital_filters_and_mix)
{
    for (float sr : { 44100.0f, 48000.0f })
        for (float hp : { 20.25f, 21.0f, 1500.0f })
            for (float lp : { 5000.0f, 19800.0f, 19995.0f })
                for (float mix : { 0.0f, 0.5f, 1.0f })
                {
                    disp::UtilityState s;
                    s.sampleRate = sr; s.hpfHz = hp; s.lpfHz = lp; s.mix = mix;
                    disp::UtilityFilterResponse model (s);
                    synthyboy::fx::Utility fx;
                    synthyboy::fx::Utility::Params p;
                    p.hpfEnabled = hp > 20.5f; p.hpfFreq = hp;
                    p.lpfEnabled = lp < 19990.0f; p.lpfFreq = lp;
                    p.mix = mix;
                    fx.setParams (p);
                    fx.prepare (sr, 512);
                    std::vector<float> l (32768), r (32768);
                    l[0] = r[0] = 1.0f;
                    for (int i = 0; i < 32768; i += 512)
                        fx.process (l.data() + i, r.data() + i, 512);
                    for (float hz : { 20.0f, 75.0f, 500.0f, 1500.0f, 5500.0f, 10000.0f, 20000.0f })
                        CHECK (std::abs (magnitude (l, hz, sr) - model.magnitude (hz)) < 0.01);
                }
}
