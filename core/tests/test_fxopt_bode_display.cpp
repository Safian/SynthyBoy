// SynthyBoy - core tests: Bode display direct sidebands, compared with native DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <vector>
#include "bode.h"
#include "test_runner.h"
#include "../../shell-mpc/ui/fx_displays/bode.h"

namespace disp = synthyboy_mpc::ui::fxdisp;

namespace
{
float amplitude (const std::vector<float>& x, int freq)
{
    double re = 0.0, im = 0.0;
    for (int i = 4800; i < 9600; ++i)
    {
        const double phase = 6.283185307179586 * i * freq / 48000.0;
        re += x[i] * std::cos (phase);
        im += x[i] * std::sin (phase);
    }
    return static_cast<float> (2.0 * std::hypot (re, im) / 4800.0);
}
}

TEST (bode_display_direction_zero_spreads_both_direct_sidebands)
{
    for (float dir : { -1.0f, 0.0f, 1.0f })
        for (float width : { 0.0f, 1.0f })
        {
            disp::BodeState s;
            s.shift = 0.5f; s.rangeHz = 400.0f; s.dir = dir; s.width = width;
            s.mix = 0.8f; s.feedback = 0.0f; s.balance = -1.0f;
            const auto response = disp::bodeSidebands (s);
            CHECK_EQ (response.hz, 200.0f);
            synthyboy::fx::Bode fx;
            fx.prepare (48000, 512);
            fx.params.shift = s.shift; fx.params.range = s.rangeHz;
            fx.params.dir = dir; fx.params.width = width;
            fx.params.mix = s.mix; fx.params.feedback = 0.0f; fx.params.balance = s.balance;
            std::vector<float> l (9600), r (9600);
            for (int i = 0; i < 9600; ++i)
                l[i] = r[i] = std::sin (6.283185307179586 * i * 2000.0 / 48000.0);
            fx.process (l.data(), r.data(), 9600);
            CHECK (std::abs (amplitude (l, 2200) - response.upper[0]) < 0.01f);
            CHECK (std::abs (amplitude (r, 2200) - response.upper[1]) < 0.01f);
            CHECK (std::abs (amplitude (l, 1800) - response.lower[0]) < 0.01f);
            CHECK (std::abs (amplitude (r, 1800) - response.lower[1]) < 0.01f);
        }
}
