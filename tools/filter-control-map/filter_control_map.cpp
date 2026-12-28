// SynthyBoy - tool: which controls of a filter model and style change its sound.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Renders the same signal through every model and style with one control moved at a time, from several settings of the others, and compares the output (kHeard).
// Prints the controls without effect and checks them against filters::filterUses (core/filters-extra/include/synthyboy/filters/filter_types.h): exit code 1 on a difference.
//
//   c++ -std=c++17 -O2 -I core/include -I core/filters-extra/include -I core/engine tools/filter-control-map/filter_control_map.cpp core/filters-extra/src/*.cpp -o /tmp/filter-control-map && /tmp/filter-control-map
#include <cstdio>
#include <random>

#include "voice/filter_unit.h"

using namespace synthyboy;
using synth::FilterSettings;
using synth::FilterUnit;

namespace
{
constexpr int kBlock = 32, kSamples = 32 * 192;
constexpr float kHeard = 1.0e-5f;   // -100 dB: above the rounding of a gain that is taken back
float gIn[2][kSamples], gA[2][kSamples], gB[2][kSamples];

void render (const FilterSettings& s, float (&out)[2][kSamples])
{
    static auto unit = [] { auto u = std::make_unique<FilterUnit>(); u->prepare (48000.0); return u; }();
    static const filters::PoleZeroGraphs graphs;
    unit->draw (&graphs);
    unit->set (s);
    unit->reset();
    for (int at = 0; at < kSamples; at += kBlock)
    {
        unit->set (s);
        unit->process (gIn[0] + at, gIn[1] + at, out[0] + at, out[1] + at, kBlock);
    }
}

bool differs()
{
    float most = 0.0f;
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < kSamples; ++i)
            most = std::max (most, std::fabs (gA[side][i] - gB[side][i]));
    return most > kHeard;
}
void setDrive (FilterSettings& s, float knob) { s.driveKnob = knob; s.driveDb = 20.0f * knob; }
}

int main()
{
    std::mt19937 random (1);
    std::uniform_real_distribution<float> noise (-0.5f, 0.5f);
    for (int i = 0; i < kSamples; ++i)
        for (auto& side : gIn)
            side[i] = noise (random);
    static constexpr const char* kNames[] = { "CUTOFF", "RESO", "DRIVE", "MIX", "VAR", "BLEND", "CLEAN" };
    int differences = 0;
    for (int model = 0; model <= filters::kLastExtraModel; ++model)
        for (int style = 0; style < filters::filterModelStyleCount (model); ++style)
        {
            bool heard[7] = {};
            heard[0] = heard[1] = model == 21;   // the PZ SVF has them from its drawing; without one it is a wire
            for (float base : { 0.2f, 0.45f, 0.8f })
            {
                FilterSettings s;
                s.model = model;
                s.style = style;
                s.cutoffHz = 300.0f + 3000.0f * base;
                s.resonance = s.var = s.blend = base;
                s.mix = 0.5f;
                setDrive (s, base);
                render (s, gA);
                for (int c = 0; c < 7; ++c)
                {
                    FilterSettings t = s;
                    const float moved = base < 0.5f ? base + 0.4f : base - 0.4f;
                    switch (c)
                    {
                        case 0: t.cutoffHz *= 2.0f; break;
                        case 1: t.resonance = moved; break;
                        case 2: setDrive (t, moved); break;
                        case 3: t.mix = 0.9f; break;
                        case 4: t.var = moved; break;
                        case 5: t.blend = moved; break;
                        default: t.clean = true; break;
                    }
                    render (t, gB);
                    heard[c] = heard[c] || differs();
                }
            }
            for (int c = 0; c < 7; ++c)
            {
                if (! heard[c])
                    std::printf ("%2d.%-2d %-24s %s\n", model, style, filters::filterModelStyleName (model, style), kNames[c]);
#ifndef MAP_ONLY
                if (heard[c] != filters::filterUses (model, style, static_cast<filters::FilterControl> (c)))
                {
                    ++differences;
                    std::printf ("      the table says the opposite of %s\n", kNames[c]);
                }
#endif
            }
        }
    return differences ? 1 : 0;
}
