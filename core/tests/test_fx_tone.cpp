// SynthyBoy - engine tests, effects, tone.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_fx_common.h"

// A fresh imported multiband wet path starts on the first input in either channel.
TEST (fx_compressor_peak_wet_start_survives_silence_and_block_boundaries)
{
    synth::Compressor c;
    c.prepare (48000);
    synth::Compressor::Params p;
    p.knobs.multiband = true;
    for (auto& band : p.knobs.band)
        band.ratio = 0.0f;

    auto render = [&] (float mix, int lead, int block)
    {
        p.mix = mix;
        c.set (p);
        c.reset();
        std::vector<float> left (lead + 4096), right (left.size());
        for (int i = lead; i < static_cast<int> (right.size()); ++i)
            right[i] = (i - lead) % 2 == 0 ? 0.25f : -0.25f;
        for (int i = 0; i < static_cast<int> (right.size()); i += block)
            c.process (left.data() + i, right.data() + i, std::min (block, static_cast<int> (right.size()) - i));
        return std::vector<float> (right.begin() + lead, right.end());
    };
    const auto wet = render (1.0f, 0, 4096);
    CHECK (wet == render (1.0f, 257, 31));
    const auto dry = render (0.0f, 0, 4096);
    CHECK_NEAR (wet.front() / dry.front(), 0.01, 0.002);
    CHECK_NEAR (wet[100] / dry[100], 0.63, 0.02);
    CHECK_NEAR (wet.back() / dry.back(), 1.00056, 0.00015);
}

TEST (fx_filter_module_is_the_filter_unit_at_the_rate_of_the_host)
{
    using namespace synthyboy::synth;
    constexpr int frames = 2048;
    constexpr float drivePercent = 60.0f; // 100 % = 20 dB
    // French LP: the drive is in its loop too
    constexpr int model = 14, style = 0;
    CHECK (synthyboy::filters::extraFilterTypeOf (model, style) == static_cast<int> (synthyboy::filters::FilterType::FrenchLP));
    std::vector<float> input (frames);
    for (int i = 0; i < frames; ++i)
        input[i] = 0.4f * std::sin (i * 0.043f) + 0.3f * std::sin (i * 0.171f);
    const auto render = [&] (float drive)
    {
        ModuleValues values (6);
        values["fxfilter.model"] = static_cast<float> (model);
        values["fxfilter.style"] = static_cast<float> (style);
        values["fxfilter.cutoff"] = 1366.0f;
        values["fxfilter.resonance"] = 36.0f;
        values["fxfilter.var"] = 50.0f;
        values["fxfilter.blend"] = 0.0f;
        values["fxfilter.drive"] = drive;
        values["fxfilter.mix"] = 100.0f;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        module->update (f, values.v);
        std::vector<float> left (input), right (input);
        module->process (left.data(), right.data(), frames, 0, frames);
        return left;
    };
    // the filter unit at the rate of the host, set by hand
    FilterUnit unit;
    unit.prepare (48000.0, true, true, true, false);
    FilterSettings s;
    s.model = model;
    s.style = style;
    s.cutoffHz = 1366.0f;
    s.resonance = 0.36f;
    s.var = 0.5f;
    s.blend = 0.0f;
    s.driveKnob = drivePercent * 0.01f;
    unit.set (s);
    std::vector<float> outL (frames), outR (frames);
    for (int pos = 0; pos < frames; pos += 32)
        unit.process (input.data() + pos, input.data() + pos, outL.data() + pos, outR.data() + pos, 32, pos % kControlPeriod);
    const auto driven = render (drivePercent);
    const auto clean = render (0.0f);
    double diffUnit = 0.0, diffDrive = 0.0;
    for (int i = 0; i < frames; ++i)
    {
        CHECK (std::isfinite (driven[i]));
        diffUnit = std::max (diffUnit, static_cast<double> (std::fabs (driven[i] - outL[i])));
        diffDrive = std::max (diffDrive, static_cast<double> (std::fabs (clean[i] - driven[i])));
    }
    CHECK (diffUnit < 0.02);
    CHECK (diffDrive > 0.02);
}

// The DJ Mixer FX filter: a low pass below the centre of the Freq knob, a high pass above it, nothing in the dead zone around the centre; the
// gains at the listed frequencies are those of the source on noise (Reso 0, Freq knob 0.1 / 0.3 / 0.5 / 0.8 / 0.9).
TEST (fx_imported_dj_mixer_filter_follows_the_measured_sections)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = synthyboy::filters::kFirstExtraModel; m <= synthyboy::filters::kLastExtraModel && model < 0; ++m)
        for (int s = 0; s < synthyboy::filters::filterModelStyleCount (m); ++s)
            if (synthyboy::filters::extraFilterTypeOf (m, s) == static_cast<int> (synthyboy::filters::FilterType::DJMixerXfer)) { model = m; style = s; break; }
    CHECK (model >= 0);
    const auto gainDb = [&] (float knob, float resPct, float hz)
    {
        ModuleValues values (6);
        values["fxfilter.model"] = static_cast<float> (model);
        values["fxfilter.style"] = static_cast<float> (style);
        values["fxfilter.cutoff"] = synthyboy::filters::kStageCutoffMinHz * std::exp2 (synth::kClassicFilterCutoffSpan * knob / 12.0f);
        values["fxfilter.drive"] = 0.0f;
        values["fxfilter.resonance"] = resPct;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.v);
        constexpr int frames = 24000;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.1f * std::sin (2.0f * 3.14159265f * hz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 12000; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 12000.0 / (0.01 * 0.5), 1.0e-20));
    };
    struct Row { float knob, hz, want; };
    const Row rows[] = { { 0.1f, 296.0f, -4.3f }, { 0.1f, 440.0f, -9.9f }, { 0.1f, 656.0f, -16.6f }, { 0.1f, 976.0f, -23.4f },
                         { 0.3f, 2171.0f, -1.9f }, { 0.3f, 3237.0f, -5.3f }, { 0.3f, 4828.0f, -11.0f }, { 0.3f, 7198.0f, -17.8f },
                         { 0.5f, 440.0f, 0.0f },   { 0.5f, 5000.0f, 0.0f },
                         { 0.8f, 296.0f, -26.0f }, { 0.8f, 656.0f, -12.4f }, { 0.8f, 976.0f, -6.2f }, { 0.8f, 1456.0f, -1.9f },
                         { 0.9f, 2171.0f, -9.2f }, { 0.9f, 3237.0f, -3.8f }, { 0.9f, 4828.0f, -0.4f }, { 0.9f, 10731.0f, 1.3f } };
    for (const Row& row : rows)
        CHECK_NEAR (gainDb (row.knob, 0.0f, row.hz), row.want, 0.5);
}

static void checkImportedDryTransport (bool downsample, bool enabled)
{
    auto plain = make(), bypassed = make();
    sawPatch (*plain);
    sawPatch (*bypassed);
    setSlot (*bypassed, 1, kFxTypeDistortion, 0, 0, enabled);
    const auto& keys = fxInstanceKeys (0);
    const auto& desc = fxTypeDescriptor (kFxTypeDistortion);
    for (int i = 0; i < desc.count; ++i)
    {
        const ParamInfo& param = *fxInstanceSource (kFxTypeDistortion, i);
        float value;
        if (std::strcmp (param.key, "distortion.type") == 0) value = static_cast<float> (downsample ? synth::kDistDownSample : synth::kDistSoftSaturation);
        else if (std::strcmp (param.key, "distortion.mix") == 0) value = 0.0f;
        else continue;
        bypassed->setParam (paramTable()[keys.p[i]].id, fxInstanceNormalise (kFxTypeDistortion, i, value));
    }
    // the note starts after one second: the master volume smoother sits behind the delay and must have settled
    const std::vector<Event> ev { sbtest::noteOn (48000, 60) };
    const auto a = sbtest::render (*plain, ev, 52096, 256);
    const auto b = sbtest::render (*bypassed, ev, 52096, 256);
    constexpr int delay = synth::Distortion::kLatency;
    CHECK_EQ (plain->latencySamples(), 0);
    CHECK_EQ (bypassed->latencySamples(), delay);
    // a slot keeps its level normalised, so the gain of a running slot at 0 dB is one float step off 1: two steps of full scale there, exact while it is off
    const float tolerance = enabled ? 2.4e-7f : 0.0f;
    float worst = 0.0f;
    for (size_t i = 0; i + delay < a.left.size(); ++i)
        worst = std::max ({ worst, std::fabs (a.left[i] - b.left[i + delay]), std::fabs (a.right[i] - b.right[i + delay]) });
    CHECK (worst <= tolerance);
}

TEST (imported_soft_saturation_bypass_keeps_dry_transport)
{
    checkImportedDryTransport (false, false);
}

TEST (imported_downsample_delays_the_dry_signal_with_the_slot_on_and_off)
{
    checkImportedDryTransport (true, false);
    checkImportedDryTransport (true, true);
}

TEST (imported_distortion_cold_bypass_passes_quiet_input_until_either_channel_wakes)
{
    synth::FxPool::Slot slot;
    constexpr int delay = synth::Distortion::kLatency;
    float l[3 + delay + 2] = { 1e-8f, -2e-8f, 3e-8f, 1e-8f, 2e-8f };
    float r[3 + delay + 2] = { -3e-8f, 2e-8f, 1e-8f, -3e-7f, 1e-8f };
    slot.clockDry (l, r, l, r, 2);
    slot.clockDry (l + 2, r + 2, l + 2, r + 2, 1 + delay + 2);
    CHECK (l[0] == 1e-8f && l[1] == -2e-8f && l[2] == 3e-8f);
    CHECK (r[0] == -3e-8f && r[1] == 2e-8f && r[2] == 1e-8f);
    for (int i = 3; i < 3 + delay; ++i) CHECK (l[i] == 0.0f && r[i] == 0.0f);
    CHECK (l[3 + delay] == 1e-8f && r[3 + delay] == -3e-7f);
    CHECK (l[4 + delay] == 2e-8f && r[4 + delay] == 1e-8f);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// the SVF styles 2 .. 5 of Digital, Analog, Dirty and Ladder: the vectors (noise, cutoff 1 kHz, drive 0)

namespace
{
struct SvfRow { int model, style, res, blend; double want[8]; };
const SvfRow kSvfRows[] = {
    { 0, 0, 0, 0, { -1.5, -1.8, -3.3, -7.3, -15.3, -26.0, -37.9, -51.2 } }, // Analog, 0, 0, section 10
    { 0, 0, 50, 0, { -6.5, -6.0, -4.6, -2.1, -16.7, -30.2, -42.9, -56.4 } }, // Analog, 0, 50, section 10
    { 0, 1, 0, 0, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 } }, // Analog, 1, 0, section 10
    { 0, 1, 50, 0, { -6.1, -5.4, -3.3, -0.5, -27.2, -53.8, -79.1, -105.9 } }, // Analog, 1, 50, section 10
    { 1, 0, 0, 0, { 0.4, 0.0, -1.2, -5.1, -13.2, -24.0, -36.1, -49.4 } }, // Dirty, 0, 0, section 10
    { 1, 0, 50, 0, { -4.8, -4.3, -2.7, 1.5, -14.8, -28.6, -41.3, -54.8 } }, // Dirty, 0, 50, section 10
    { 1, 1, 0, 0, { 0.6, -0.2, -2.8, -10.8, -26.8, -48.5, -72.4, -98.9 } }, // Dirty, 1, 0, section 10
    { 1, 1, 50, 0, { -4.5, -4.5, -4.3, -3.8, -28.2, -52.7, -77.5, -104.2 } }, // Dirty, 1, 50, section 10
    { 2, 0, 0, 0, { -1.5, -1.9, -3.3, -7.4, -15.4, -26.1, -38.1, -51.4 } }, // Ladder, 0, 0, section 10
    { 2, 0, 50, 0, { -6.6, -5.5, -2.2, -1.4, -13.1, -24.0, -35.9, -49.2 } }, // Ladder, 0, 50, section 10
    { 2, 1, 0, 0, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 } }, // Ladder, 1, 0, section 10
    { 2, 1, 50, 0, { -8.8, -8.1, -5.9, -5.4, -27.2, -49.0, -72.8, -99.4 } }, // Ladder, 1, 50, section 10
    { 3, 0, 0, 0, { -0.1, -0.5, -1.9, -6.0, -14.0, -24.7, -36.6, -49.9 } }, // Digital, 0, 0, section 10
    { 3, 0, 50, 0, { -1.8, -1.4, 0.3, 5.7, -11.8, -25.6, -38.3, -51.8 } }, // Digital, 0, 50, section 10
    { 3, 1, 0, 0, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 } }, // Digital, 1, 0, section 10
    { 3, 1, 50, 0, { -1.8, -1.1, 1.2, 5.7, -22.9, -49.5, -74.8, -101.5 } }, // Digital, 1, 50, section 10
    { 3, 2, 0, 0, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 } }, // Digital, 2, r 0, 0 %
    { 3, 2, 0, 50, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 2, r 0, 50 %
    { 3, 2, 0, 100, { -30.3, -30.6, -19.0, -4.1, -0.9, -0.6, -0.6, -0.4 } }, // Digital, 2, r 0, 100 %
    { 3, 2, 50, 0, { -1.8, -1.1, 1.2, 5.7, -22.9, -49.5, -74.8, -101.5 } }, // Digital, 2, r 50, 0 %
    { 3, 2, 50, 50, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 2, r 50, 50 %
    { 3, 2, 50, 100, { -28.9, -29.8, -19.1, 6.6, 1.2, -1.3, -2.0, -2.1 } }, // Digital, 2, r 50, 100 %
    { 3, 3, 0, 0, { -9.4, -9.1, -4.3, -1.4, -9.6, -21.2, -33.7, -46.6 } }, // Digital, 3, r 0, 0 %
    { 3, 3, 0, 50, { -3.5, -4.6, -5.8, -10.3, -11.3, -5.4, -4.5, -3.8 } }, // Digital, 3, r 0, 50 %
    { 3, 3, 0, 100, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 3, r 0, 100 %
    { 3, 3, 50, 0, { -12.3, -10.0, -3.2, 10.8, -6.4, -20.9, -33.8, -47.4 } }, // Digital, 3, r 50, 0 %
    { 3, 3, 50, 50, { -4.5, -4.6, -4.7, 0.5, -8.7, -5.5, -5.1, -5.0 } }, // Digital, 3, r 50, 50 %
    { 3, 3, 50, 100, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 3, r 50, 100 %
    { 3, 4, 0, 0, { -30.5, -17.9, -7.0, -0.0, -7.0, -18.4, -30.6, -43.8 } }, // Digital, 4, r 0, 0 %
    { 3, 4, 0, 50, { -6.0, -6.0, -6.0, -6.0, -6.0, -6.0, -6.0, -6.0 } }, // Digital, 4, r 0, 50 %
    { 3, 4, 0, 100, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 4, r 0, 100 %
    { 3, 4, 50, 0, { -30.3, -18.6, -4.7, 11.8, -4.9, -19.2, -32.2, -45.8 } }, // Digital, 4, r 50, 0 %
    { 3, 4, 50, 50, { -7.7, -5.7, 0.4, 13.7, 0.3, -5.7, -7.6, -8.1 } }, // Digital, 4, r 50, 50 %
    { 3, 4, 50, 100, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 4, r 50, 100 %
    { 0, 2, 0, 0, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 } }, // Analog, 2, r 0, 0 %
    { 0, 2, 0, 50, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 2, r 0, 50 %
    { 0, 2, 0, 100, { -59.7, -48.2, -27.3, -7.8, -2.6, -1.7, -1.5, -1.4 } }, // Analog, 2, r 0, 100 %
    { 0, 3, 0, 0, { -15.8, -17.6, -15.1, -7.8, -14.2, -25.3, -37.4, -50.6 } }, // Analog, 3, r 0, 0 %
    { 0, 3, 0, 50, { -6.4, -7.7, -13.3, -19.4, -15.1, -8.4, -7.1, -6.7 } }, // Analog, 3, r 0, 50 %
    { 0, 3, 0, 100, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 3, r 0, 100 %
    { 0, 4, 0, 0, { -30.8, -18.3, -7.3, -0.3, -7.3, -18.7, -30.8, -44.1 } }, // Analog, 4, r 0, 0 %
    { 0, 4, 0, 50, { -6.7, -6.1, -4.1, -1.0, -4.1, -6.1, -6.6, -6.8 } }, // Analog, 4, r 0, 50 %
    { 0, 4, 0, 100, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 4, r 0, 100 %
    { 0, 5, 0, 50, { -36.7, -24.1, -13.2, -6.2, -13.2, -24.5, -36.7, -50.0 } }, // Analog, 5, r 0, 50 %
    { 1, 2, 0, 0, { 0.6, -0.2, -2.8, -10.8, -26.8, -48.5, -72.4, -98.9 } }, // Dirty, 2, r 0, 0 %
    { 1, 2, 0, 50, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 2, r 0, 50 %
    { 1, 2, 0, 100, { -19.3, -20.6, -20.0, -14.2, -5.7, -2.7, -2.0, -1.5 } }, // Dirty, 2, r 0, 100 %
    { 1, 3, 0, 0, { -30.1, -18.2, -9.1, -5.1, -9.1, -18.6, -30.3, -43.4 } }, // Dirty, 3, r 0, 0 %
    { 1, 3, 0, 50, { -3.9, -6.0, -14.4, -18.6, -14.3, -5.7, -3.9, -3.3 } }, // Dirty, 3, r 0, 50 %
    { 1, 3, 0, 100, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 3, r 0, 100 %
    { 1, 4, 0, 0, { -29.7, -17.8, -8.7, -4.7, -8.7, -18.2, -29.9, -43.0 } }, // Dirty, 4, r 0, 0 %
    { 1, 4, 0, 50, { -6.0, -5.8, -5.7, -5.5, -5.7, -5.9, -5.9, -5.9 } }, // Dirty, 4, r 0, 50 %
    { 1, 4, 0, 100, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 4, r 0, 100 %
    { 1, 5, 0, 50, { -35.7, -23.7, -14.7, -10.6, -14.7, -24.2, -35.8, -48.9 } }, // Dirty, 5, r 0, 50 %
    { 2, 2, 0, 0, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 } }, // Ladder, 2, r 0, 0 %
    { 2, 2, 0, 50, { -1.9, -3.6, -10.3, -48.1, -10.1, -3.5, -1.8, -1.4 } }, // Ladder, 2, r 0, 50 %
    { 2, 2, 0, 100, { -69.5, -51.2, -29.3, -13.3, -5.2, -2.4, -1.5, -1.3 } }, // Ladder, 2, r 0, 100 %
    { 2, 3, 0, 0, { -26.0, -14.0, -5.1, -1.3, -5.3, -14.6, -26.2, -39.3 } }, // Ladder, 3, r 0, 0 %
    { 2, 3, 0, 50, { -2.4, -6.6, -11.8, -1.3, -12.6, -6.3, -2.3, -1.5 } }, // Ladder, 3, r 0, 50 %
    { 2, 3, 0, 100, { -1.9, -3.6, -10.3, -48.1, -10.1, -3.5, -1.8, -1.4 } }, // Ladder, 3, r 0, 100 %
    { 2, 4, 0, 0, { -16.9, -10.7, -6.2, -4.3, -6.3, -11.0, -16.8, -23.3 } }, // Ladder, 4, r 0, 0 %
    { 2, 4, 0, 50, { -4.4, -4.3, -4.3, -4.3, -4.3, -4.3, -4.3, -4.3 } }, // Ladder, 4, r 0, 50 %
    { 2, 4, 0, 100, { -1.6, -2.4, -5.9, -33.4, -5.7, -2.4, -1.5, -1.4 } }, // Ladder, 4, r 0, 100 %
    { 2, 5, 0, 50, { -20.0, -13.7, -9.2, -7.3, -9.3, -14.0, -19.8, -26.4 } }, // Ladder, 5, r 0, 50 %
};

// The vectors belong to one level of white noise in front of the filter (rms 0.55, a sum of six uniform numbers): the saturators answer to it. The filter is
// measured alone, so the level of the Noise source does not matter here.
std::vector<double> filterGain (int model, int style, int res, int blend)
{
    const std::vector<double> freqs = { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    ParamValues values = ParamValues::defaults();
    const auto set = [&] (const char* key, float v) { values.plain[static_cast<size_t> (findParamIndex (hashKey (key)))] = v; };
    set ("filter1.model", static_cast<float> (model));
    set ("filter1.style", static_cast<float> (style));
    set ("filter1.cutoff", 1000.0f);
    set ("filter1.resonance", static_cast<float> (res));
    set ("filter1.blend", static_cast<float> (blend));
    set ("filter1.keytrack", 0.0f);
    set ("filter1.drive", 0.0f);
    set ("filter1.mix", 100.0f);
    const auto plain = [&] (int i) { return values.plain[static_cast<size_t> (i)]; };
    synth::FilterSettings st;
    synth::fillFilterSettings (st, synth::paramIndex().filter[0], plain, plain, false, 60.0f, 0.0f, false);
    synth::FilterUnit unit;
    unit.prepare (kSr);
    synth::Rng rng;
    constexpr int kBlock = 32;
    const size_t frames = static_cast<size_t> (3.0 * kSr) / kBlock * kBlock, from = static_cast<size_t> (0.3 * kSr);
    std::vector<float> in (frames), outL (frames), outR (frames);
    for (float& x : in)
        x = (rng.uni() + rng.uni() + rng.uni() + rng.uni() + rng.uni() + rng.uni() - 3.0f) * 0.78f;
    for (size_t i = 0; i < frames; i += kBlock)
    {
        unit.set (st);
        unit.process (in.data() + i, in.data() + i, outL.data() + i, outR.data() + i, kBlock, 0);
    }
    const auto pa = bandPowers (outL, freqs, from), pb = bandPowers (in, freqs, from);
    std::vector<double> g;
    for (size_t i = 0; i < freqs.size(); ++i)
        g.push_back (10.0 * std::log10 (pa[i] / pb[i]));
    return g;
}
} // namespace

TEST (fx_svf_styles_2_to_5_vectors)
{
    // quick run: every 4th row; SB_TEST_FULL=1: all rows
    const int rowStride = sbtest::quickScaled ("fx SVF styles 2 to 5 vectors, every Nth row", 1, 4, 48);
    int rowIndex = 0;
    for (const SvfRow& row : kSvfRows)
    {
        if (rowIndex++ % rowStride != 0)
            continue;
        const auto g = filterGain (row.model, row.style, row.res, row.blend);
        const char* names[4] = { "Analog", "Dirty", "Ladder", "Digital" };
        double worst = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            const double w = row.want[i];
            const double got = g[static_cast<size_t> (i)];
            const bool dirty = row.model == 1;
            double err;
            if (w < -40.0)
                err = got < -36.0 ? 0.0 : got + 36.0;
            else if (w < (dirty ? -10.0 : -20.0)) // a deeper stop band or notch than the reference is better (its floor comes from the distortion of a loud noise input)
                err = std::max (0.0, got - w);
            else
                err = std::fabs (got - w);
            // +-1.5 dB for Analog, Ladder, Digital, +-3 dB for Dirty and near a resonance; the dual / band styles (3, 4) sit on the distortion floor of the loud noise: +-3 dB
            double tol = (dirty || w > 0.0 || row.res > 0) ? 3.0 : 1.5;
            if (row.style == 3 || row.style == 4 || (row.style == 2 && row.blend != 0))
                tol = 3.0;
            if (row.style >= 2 && w < -9.0)
                tol = 5.0; // deep parts of the notch / band styles sit on the distortion floor of the loud noise (the reference noise is some 2 dB lower in the limiter)
            worst = std::max (worst, err - tol);
        }
        if (verbose() || worst > 0.0)
        {
            std::printf ("    %s style %d r %d blend %d: %s", names[row.model], row.style, row.res, row.blend, worst > 0.0 ? "FAIL" : "ok");
            for (int i = 0; i < 8; ++i)
                std::printf (" %.1f(%.1f)", g[static_cast<size_t> (i)], row.want[i]);
            std::printf ("\n");
        }
        CHECK (worst <= 0.0);
    }
}

TEST (fx_pool_imported_filter_modulates_cutoff_in_semitones)
{
    const auto render = [] (float cutoff, float depth)
    {
        auto e = make();
        sawPatch (*e);
        setSlot (*e, 1, kFxTypeFilter);

        set (*e, "fxi01.p03", fxInstanceNormalise (kFxTypeFilter, 2, cutoff));
        if (depth != 0.0f)
        {
            set (*e, "mod01.source", srcChoiceFx ("fixed"));
            set (*e, "mod01.destination", dstChoiceFx ("fxi01.p03"));
            set (*e, "mod01.amount", depth);
        }
        const std::vector<Event> ev = { sbtest::noteOn (480, 60) };
        return sbtest::render (*e, ev, 4800, 256);
    };
    for (const float amount : { -12.0f, 18.0f })
    {
        const auto modulated = render (880.0f, amount);
        // a full amount moves the FX filter cutoff by synth::kFxFilterCutoffSpan semitones
        const auto reference = render (880.0f * std::exp2 (0.01f * synth::kFxFilterCutoffSpan * amount / 12.0f), 0.0f);
        double peak = 0.0;
        for (size_t i = 1440; i < reference.left.size(); ++i)
        {
            peak = std::max (peak, static_cast<double> (std::fabs (reference.left[i])));
            CHECK_NEAR (modulated.left[i], reference.left[i], 4.0e-5f);
            CHECK_NEAR (modulated.right[i], reference.right[i], 4.0e-5f);
        }
        CHECK (peak > 0.05);
    }
}

TEST (fx_distortion_reset_clears_dc_blocker_and_downsample_phase)
{
    // (a1) DC blocker reset: after an input with an offset through the type with the DC blocker (Sine Shaper), reset() leaves no state behind:
    // on silence the used instance gives what a fresh one gives.
    {
        synth::Distortion dist, fresh;
        dist.prepare (kSr);
        fresh.prepare (kSr);
        synth::Distortion::Params p;
        p.type = synth::kDistSineShaper;
        p.drive = 0.5f;
        p.mix = 1.0f;
        p.order = 0; // bypass SVF filter
        dist.set (p);

        const int nDc = static_cast<int> (0.5 * kSr);
        std::vector<float> dcL (nDc, 0.5f), dcR (nDc, 0.5f);
        dist.process (dcL.data(), dcR.data(), nDc);

        dist.reset();

        const int nSilence = static_cast<int> (0.1 * kSr);
        std::vector<float> silL (nSilence, 0.0f), silR (nSilence, 0.0f);
        dist.process (silL.data(), silR.data(), nSilence);

        dist.reset();
        fresh.set (p);
        std::vector<float> freshL (nSilence, 0.0f), freshR (nSilence, 0.0f);
        fresh.process (freshL.data(), freshR.data(), nSilence);
        std::vector<float> againL (nSilence, 0.0f), againR (nSilence, 0.0f);
        dist.process (againL.data(), againR.data(), nSilence);
        CHECK (againL == freshL && againR == freshR);
    }

    // (a2) Down Sample (sample-hold) phase reset: a used and reset instance gives the output of a fresh one bit for bit.
    {
        synth::Distortion fresh, used;
        fresh.prepare (kSr);
        used.prepare (kSr);

        synth::Distortion::Params p;
        p.type = synth::kDistDownSample;
        p.drive = 0.3f; // hold 1 + 96 u^2 = 9.64 samples at 48 kHz
        p.mix = 1.0f;
        p.order = 0;
        fresh.set (p);
        used.set (p);

        // Advance used instance by 5 samples so holdPhase becomes 5.0f
        std::vector<float> warmL (5, 0.7f), warmR (5, 0.7f);
        used.process (warmL.data(), warmR.data(), 5);

        used.reset();

        // Process identical input on both: test signal with sine wave (period not a multiple of downsample period)
        const int nTest = 480;
        std::vector<float> inFreshL (nTest), inFreshR (nTest);
        std::vector<float> inUsedL (nTest), inUsedR (nTest);
        for (int i = 0; i < nTest; ++i)
        {
            const float s = 0.8f * std::sin (2.0f * 3.14159265f * 333.0f * static_cast<float> (i) / static_cast<float> (kSr));
            inFreshL[i] = inUsedL[i] = s;
            inFreshR[i] = inUsedR[i] = s;
        }

        fresh.process (inFreshL.data(), inFreshR.data(), nTest);
        used.process (inUsedL.data(), inUsedR.data(), nTest);

        bool bitIdentical = true;
        float maxDiff = 0.0f;
        for (int i = 0; i < nTest; ++i)
        {
            if (inFreshL[i] != inUsedL[i] || inFreshR[i] != inUsedR[i])
                bitIdentical = false;
            maxDiff = std::max (maxDiff, std::max (std::fabs (inFreshL[i] - inUsedL[i]), std::fabs (inFreshR[i] - inUsedR[i])));
        }
        CHECK (bitIdentical);
        CHECK_EQ (maxDiff, 0.0f);
    }
}

// the drive of the distortion is reached across the control period (linear), never stepped; the settled output after the ramp equals an instance
// that ran the new drive from the start.
TEST (fx_distortion_drive_ramps_across_the_period)
{
    const int period = 32;
    auto run = [] (int type, float driveA, float driveB, int jumpPeriod, int periods, std::vector<float>& out)
    {
        synth::Distortion d;
        d.prepare (kSr);
        out.clear();
        for (int k = 0; k < periods; ++k)
        {
            synth::Distortion::Params p;
            p.type = type;
            p.drive = k >= jumpPeriod ? driveB : driveA;
            p.mix = 1.0f;
            p.order = 0;
            d.set (p);
            std::vector<float> l (period), r (period);
            for (int i = 0; i < period; ++i)
                l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (k * period + i) / static_cast<float> (kSr));
            d.process (l.data(), r.data(), period, 0, period);
            out.insert (out.end(), l.begin(), l.end());
        }
    };
    // 1. a step of the drive from 0 to 1 on a constant small input: the output climbs across the period, no step of the size of the whole change
    {
        synth::Distortion d;
        d.prepare (kSr);
        synth::Distortion::Params p;
        p.type = 0;
        p.mix = 1.0f;
        p.order = 0;
        std::vector<float> y;
        for (int k = 0; k < 4; ++k)
        {
            p.drive = k < 2 ? 0.0f : 1.0f;
            d.set (p);
            std::vector<float> l (period, 0.2f), r (period, 0.2f);
            d.process (l.data(), r.data(), period, 0, period);
            y.insert (y.end(), l.begin(), l.end());
        }
        const float before = y[2 * period - 1], after = y[3 * period + period - 1];
        double maxStep = 0.0;
        for (size_t i = 2 * period - 1; i < y.size(); ++i)
            maxStep = std::max (maxStep, static_cast<double> (std::fabs (y[i] - y[i - 1])));
        CHECK (after - before > 0.25f);                                            // the change is there (Soft Clip gain 1 -> 3.948 on 0.1: 0.1 -> 0.395)
        CHECK (maxStep < 0.4 * static_cast<double> (after - before));              // and it is spread: one sample takes at most 40 % of it (a step takes all of it)
        CHECK_NEAR (after, 0.3948f, 2.0e-3f);                                      // the end of the period has the new drive
    }
    // 2. the settled output after the ramp equals the instance with the new drive from the start
    for (int type : { 0, 1, 2, 3, 8, 9, 12 })
    {
        std::vector<float> jumped, b;
        run (type, 0.0f, 0.8f, 100, 300, jumped);
        run (type, 0.8f, 0.8f, 0, 300, b);
        double maxDiff = 0.0;
        for (size_t i = 102 * period; i < jumped.size(); ++i)
            maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (jumped[i] - b[i])));
        bool finite = true;
        for (float v : jumped)
            finite = finite && std::isfinite (v);
        CHECK (finite);
        if (maxDiff > 1.0e-4)
            std::printf ("    type %d: settled output differs by %g\n", type, maxDiff);
        CHECK (maxDiff < 1.0e-4);
    }
    // 3. a still drive is bit for bit what it was without periods
    for (int type : { 0, 4, 5, 12 })
    {
        std::vector<float> withPeriods;
        run (type, 0.7f, 0.7f, 0, 50, withPeriods);
        synth::Distortion d;
        d.prepare (kSr);
        synth::Distortion::Params p;
        p.type = type;
        p.drive = 0.7f;
        p.mix = 1.0f;
        p.order = 0;
        d.set (p);
        std::vector<float> l (period * 50), r (period * 50);
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        d.process (l.data(), r.data(), static_cast<int> (l.size()));
        CHECK (l == withPeriods);
    }
}

TEST (fx_t012_eq_nyquist_behavior)
{
    using synth::Equalizer;
    const double rates[] = { 44100.0, 48000.0 };
    const float cutoffs[] = { 16000.0f, 18000.0f, 20000.0f, 21500.0f, 22000.0f, 23952.0f };
    double worstRbjMidThdDb = -200.0, worstRbjNyqThdDb = -200.0, worstHarmDb = -200.0;
    for (double sr : rates)
    {
        // Integer-bin tone near 19 kHz; long settle (131072 samples) clears Q<=19 near-Nyquist ringing.
        const int settle = 131072;
        const int len = 4096;
        const int total = settle + len;
        const int bin = static_cast<int> (std::llround (19000.0 * len / sr));
        const double fTest = static_cast<double> (bin) * sr / len;
        auto foldBin = [] (int b) -> int
        {
            int k = b % len;
            if (k < 0) k += len;
            return k > len / 2 ? len - k : k;
        };
        const int h2Bin = foldBin (2 * bin);
        const int h3Bin = foldBin (3 * bin);

        {
            for (int mode : { 0, 1 }) // high: 0 = Shelf, 1 = Low pass; mid: 0 = Peak, 1 = Notch
            {
                for (float fc : cutoffs)
                {
                    if (fc >= 0.4999f * static_cast<float> (sr))
                        continue;
                    for (float res : { 0.0f, 0.5f, 1.0f })
                    {
                        Equalizer eq;
                        eq.prepare (sr);
                        Equalizer::Params p;
                        p.high.mode = mode;
                        p.high.hz = fc;
                        p.high.gainDb = (mode == 0) ? 12.0f : 0.0f;
                        p.high.res = res;
                        p.mid.mode = mode;
                        p.mid.hz = fc;
                        p.mid.gainDb = (mode == 0) ? 12.0f : 0.0f;
                        p.mid.res = res;
                        eq.set (p);

                        std::vector<float> l (total), r (total);
                        for (int i = 0; i < total; ++i)
                        {
                            const float s = 0.25f * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * fTest * i / sr));
                            l[i] = r[i] = s;
                        }
                        for (int pos = 0; pos < total; pos += 32)
                            eq.process (l.data() + pos, r.data() + pos, 32, 0, 32);

                        double peak = 0.0, totalSq = 0.0;
                        double re = 0.0, im = 0.0, h2Re = 0.0, h2Im = 0.0, h3Re = 0.0, h3Im = 0.0;
                        for (int i = 0; i < len; ++i)
                        {
                            const double v = l[settle + i];
                            peak = std::max (peak, std::fabs (v));
                            totalSq += v * v;
                            const double ph1 = 2.0 * 3.14159265358979323846 * bin * i / len;
                            const double ph2 = 2.0 * 3.14159265358979323846 * h2Bin * i / len;
                            const double ph3 = 2.0 * 3.14159265358979323846 * h3Bin * i / len;
                            re += v * std::cos (ph1);
                            im -= v * std::sin (ph1);
                            h2Re += v * std::cos (ph2);
                            h2Im -= v * std::sin (ph2);
                            h3Re += v * std::cos (ph3);
                            h3Im -= v * std::sin (ph3);
                        }
                        const double mag = 2.0 * std::sqrt (re * re + im * im) / len;
                        const double h2Mag = 2.0 * std::sqrt (h2Re * h2Re + h2Im * h2Im) / len;
                        const double h3Mag = 2.0 * std::sqrt (h3Re * h3Re + h3Im * h3Im) / len;
                        const double harmDb = 20.0 * std::log10 (std::max (std::hypot (h2Mag, h3Mag), 1e-12) / 0.25);
                        worstHarmDb = std::max (worstHarmDb, harmDb);
                        const double fundSq = 0.5 * mag * mag * len;
                        const double residSq = std::max (0.0, totalSq - fundSq);
                        // Input-referenced floor (0.25 amplitude) avoids artificially inflating SNR when a deep notch nulls 19 kHz.
                        const double refSq = std::max (fundSq, 0.5 * 0.25 * 0.25 * len);
                        const double thdN = std::sqrt (residSq / refSq);
                        const double thdNDb = 20.0 * std::log10 (std::max (thdN, 1e-12));
                        CHECK (std::isfinite (peak));
                        CHECK (peak < 20.0);
                        CHECK (harmDb < -115.0); // the floors here: measured worst -121.2 / -111.1 / -98.3 / -48.2 dB (m-142), each bound 3 to 6 dB above it
                        if (fc <= 0.46f * static_cast<float> (sr))
                        {
                            worstRbjMidThdDb = std::max (worstRbjMidThdDb, thdNDb);
                            CHECK (thdNDb < -95.0);
                        }
                        else
                        {
                            // Float32 DF2T amplifies rounding noise by 1/(1 - a1 + a2) near 0.499*sr (narrowband around fc, non-harmonic).
                            worstRbjNyqThdDb = std::max (worstRbjNyqThdDb, thdNDb);
                            CHECK (thdNDb < -45.0);
                        }
                        if (res == 1.0f && (fc == 20000.0f || fc >= 21900.0f))
                            std::printf ("EQ-NYQ sr=%.0f mode=%d fc=%.0f res=%.1f: peak=%.4f mag=%.4f thdN=%.2f dB harm=%.2f dB\n",
                                         sr, mode, static_cast<double> (fc), static_cast<double> (res), peak, mag, thdNDb, harmDb);
                    }
                }
            }
        }
    }
    std::printf ("EQ-NYQ worst steady-state THD+N: rbj<=0.46sr=%.2f dB, rbj@0.499sr=%.2f dB, harmonics=%.2f dB\n",
                 worstRbjMidThdDb, worstRbjNyqThdDb, worstHarmDb);
    // Swept modulation across Nyquist (both alternating jump and smooth ramp).
    {
        Equalizer eq;
        eq.prepare (44100.0);
        double maxPeakJump = 0.0, maxPeakRamp = 0.0;
        for (int blk = 0; blk < 100; ++blk)
        {
            Equalizer::Params p;
            p.mid.mode = 0;
            p.mid.hz = (blk % 2 == 0) ? 16000.0f : 22000.0f;
            p.mid.gainDb = 24.0f;
            p.mid.res = 1.0f;
            p.high.mode = 1;
            p.high.hz = (blk % 2 == 0) ? 16000.0f : 22000.0f;
            p.high.res = 1.0f;
            eq.set (p);
            float l[32], r[32];
            for (int i = 0; i < 32; ++i)
                l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 19000.0f * static_cast<float> (blk * 32 + i) / 44100.0f);
            eq.process (l, r, 32, 0, 32);
            for (int i = 0; i < 32; ++i)
            {
                CHECK (std::isfinite (l[i]));
                maxPeakJump = std::max (maxPeakJump, static_cast<double> (std::fabs (l[i])));
            }
        }
        eq.reset();
        for (int blk = 0; blk < 100; ++blk)
        {
            Equalizer::Params p;
            const float fc = 16000.0f + (22000.0f - 16000.0f) * (static_cast<float> (blk) / 99.0f);
            p.mid.mode = 0;
            p.mid.hz = fc;
            p.mid.gainDb = 24.0f;
            p.mid.res = 1.0f;
            p.high.mode = 1;
            p.high.hz = fc;
            p.high.res = 1.0f;
            eq.set (p);
            float l[32], r[32];
            for (int i = 0; i < 32; ++i)
                l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 19000.0f * static_cast<float> (blk * 32 + i) / 44100.0f);
            eq.process (l, r, 32, 0, 32);
            for (int i = 0; i < 32; ++i)
            {
                CHECK (std::isfinite (l[i]));
                maxPeakRamp = std::max (maxPeakRamp, static_cast<double> (std::fabs (l[i])));
            }
        }
        std::printf ("EQ-NYQ-SWEEP jumpPeak=%.4f rampPeak=%.4f\n", maxPeakJump, maxPeakRamp);
    }
}

// The recirculated echoes of the chorus are not filtered again: on white noise (Rate 0.078 Hz, depth 0, Delay 18 ms, Feedback 34.9 percent, Filt 2318 Hz, Wet 100 percent) the
// energy of the echo window of the source around 2 T over the window around T (T = the longer tap, 18.2 ms, windows +-2.5 ms of the impulse response) is -9.18 dB and the next echo over
// this one -9.24 dB, flat across the third octave bands from 40 Hz to 9 kHz; a band filter inside the loop gave -7.9 dB broadband with a loss of 17 dB per pass above 4 kHz.
TEST (fx_imported_chorus_feedback_echoes_follow_the_knob_gain_without_a_loop_filter)
{
    synth::Chorus ch;
    ch.prepare (kSr);
    synth::Chorus::Params p;
    p.mix = 1.0f;
    p.rate = 0.078125f;
    p.depth = 0.0f;
    p.feedback = 0.349167f;
    p.delay1 = (0.95f * 18.0f + 1.0f) * 0.001f;
    p.delay2 = (0.95f * 1.0f + 1.0f) * 0.001f;
    p.cutoff = 2318.0f;
    ch.set (p);
    ch.setPhase (0.0f);
    const int n = static_cast<int> (kSr * 12.0);
    std::vector<float> in (static_cast<size_t> (n)), l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
    uint32_t state = 12345u;
    for (int i = 0; i < n; ++i)
    {
        state = state * 1664525u + 1013904223u;
        in[static_cast<size_t> (i)] = l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
    }
    for (int pos = 0; pos < n; pos += 128)
        ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    // the impulse response of the left channel from the cross correlation with the white input (valid for lags far inside the block)
    const int skip = static_cast<int> (kSr * 0.2);
    const auto response = [&] (int lag) {
        double s = 0.0;
        for (int i = skip; i < n - 8000; ++i)
            s += static_cast<double> (l[static_cast<size_t> (i + lag)]) * static_cast<double> (in[static_cast<size_t> (i)]);
        return s;
    };
    int tap = 0;
    double best = 0.0;
    for (int lag = static_cast<int> (kSr * 0.016); lag <= static_cast<int> (kSr * 0.021); ++lag)
        if (std::fabs (response (lag)) > best) { best = std::fabs (response (lag)); tap = lag; }
    const auto windowEnergy = [&] (int centre) {
        double e = 0.0;
        for (int lag = centre - static_cast<int> (kSr * 0.0025); lag <= centre + static_cast<int> (kSr * 0.0025); ++lag)
            e += response (lag) * response (lag);
        return e;
    };
    // the estimate of the white input leaves a noise floor in every window: the energy of a window far behind the last echo is taken off
    const double floor = windowEnergy (static_cast<int> (kSr * 0.15));
    const double e1 = windowEnergy (tap) - floor, e2 = windowEnergy (2 * tap) - floor, e3 = windowEnergy (3 * tap) - floor;
    const double first = 10.0 * std::log10 (e2 / e1), second = 10.0 * std::log10 (e3 / e2);
    if (std::fabs (first + 9.18) > 0.5 || std::fabs (second + 9.24) > 0.5)
        std::printf ("    echo ratios %.2f / %.2f dB (source -9.18 / -9.24), tap %.2f ms\n", first, second, 1000.0 * tap / kSr);
    CHECK (std::fabs (first + 9.18) < 0.5);
    CHECK (std::fabs (second + 9.24) < 0.5);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// distortion: the laws of docs/dsp-knowledge/distortion.md (z = half of the input in units of the full scale 0.8306, q = g(u) z, Mix m = sin^2 (mix pi / 2))

// Soft Saturation (docs/dsp-knowledge/distortion.md): q = (1 + 16 u^2) z, z = half of the input in units of the full scale 0.8306; straight to half of the ceiling, then a parabola
// that is flat from 1.5 times the ceiling on.
TEST (distortion_soft_saturation_is_straight_to_half_the_ceiling_then_a_parabola)
{
    using namespace synthyboy::synth;
    for (const float u : { 0.0f, 0.5f, 1.0f })
        for (const float x : { 0.05f, 0.4f, 1.0f, 2.0f, -1.0f })
        {
            Distortion::Params p;
            p.type = kDistSoftSaturation;
            p.drive = u;
            Distortion d;
            d.prepare (kSr);
            d.set (p);
            std::vector<float> l (512, x), r (512, x);
            d.process (l.data(), r.data(), 512);
            const double q = (1.0 + 16.0 * u * u) * 0.5 * std::fabs (x) / 0.8306, gap = std::max (0.0, 1.5 - q);
            const double want = q <= 0.5 ? q : 1.0 - 0.5 * gap * gap;
            CHECK_NEAR (l.back(), std::copysign (0.8306 * want, x), 3.0e-3);
        }
}

TEST (distortion_tape_settles_on_the_linear_knee_and_the_fold)
{
    for (const float u : { 0.0f, 0.6f })
        for (const float v : { 0.1f, 0.65f, 1.3f, 2.402f, -3.803f })
        {
            synth::Distortion fx;
            fx.prepare (kSr);
            synth::Distortion::Params p;
            p.type = synth::kDistTape;
            p.drive = u;
            fx.set (p);
            std::vector<float> l (512, v), r (512, -v);
            fx.process (l.data(), r.data(), 512);
            // straight up to 0.669, then a sine that folds at the rate 2.5125 / (1 + 9 u) (no fold without drive)
            const double q = (1.0 + 3.0 * u) * 0.5 * v / 0.8306, a = std::fabs (q), rate = u > 0.0f ? 2.5125 / (1.0 + 9.0 * u) : 0.0;
            const double shaped = a <= 0.6694 || rate == 0.0 ? q : std::copysign (std::sin (0.733 + (a - 0.6694) * rate), q);
            CHECK_NEAR (l.back(), 0.8306 * shaped, 0.005);
            CHECK_NEAR (r.back(), -0.8306 * shaped, 0.005);
        }
}

TEST (distortion_mix_blends_the_delayed_dry_and_the_wet_by_the_sine_squared_law)
{
    const auto render = [] (float mix)
    {
        synth::Distortion fx;
        fx.prepare (kSr);
        synth::Distortion::Params p;
        p.type = synth::kDistHardClip;
        p.drive = 0.0f;
        p.mix = mix;
        fx.set (p);
        std::vector<float> l (512), r (512);
        for (int i = 0; i < 512; ++i)
            l[i] = r[i] = 0.25f * std::sin (6.2831853f * 500.0f * static_cast<float> (i) / static_cast<float> (kSr));
        fx.process (l.data(), r.data(), 512);
        return l;
    };
    const auto dry = render (0.0f), wet = render (1.0f), half = render (0.5f);
    for (int i = 0; i < 512 - synth::Distortion::kLatency; ++i)
        CHECK_NEAR (dry[i + synth::Distortion::kLatency], 0.25 * std::sin (6.283185307179586 * 500.0 * i / kSr), 1.0e-6);
    for (int i = 0; i < 512; ++i)
        CHECK_NEAR (half[i], 0.75f * dry[i] + 0.5f * wet[i], 1.0e-6); // m = 0.5: dry (1 - m^2), wet m
}

// ------------------------------------------------------------------------------------------------------------------------------------
// EQ: RBJ cookbook sections with the Q laws of the Resonance knob (core/engine/fx/fx_eq.h)

namespace
{
/** Magnitude in dB at hz of an RBJ cookbook section: kind 0 peak, 1 notch, 2 low shelf, 3 high shelf, 4 low pass, 5 high pass. */
double rbjDb (int kind, double f0, double res, double gainDb, double hz)
{
    const bool shelf = kind == 2 || kind == 3;
    const double q = shelf ? 0.4 + 1.7417 * res * res * res : 0.1 + 18.9053 * res * res * res * res;
    const double w0 = 6.283185307179586 * f0 / kSr, cs = std::cos (w0), alpha = std::sin (w0) / (2.0 * q), A = std::pow (10.0, gainDb / 40.0), s = 2.0 * std::sqrt (A) * alpha;
    double b[3], a[3] = { 1.0 + alpha, -2.0 * cs, 1.0 - alpha };
    switch (kind)
    {
        case 0: b[0] = 1 + alpha * A; b[1] = -2 * cs; b[2] = 1 - alpha * A; a[0] = 1 + alpha / A; a[2] = 1 - alpha / A; break;
        case 1: b[0] = 1; b[1] = -2 * cs; b[2] = 1; break;
        case 2: b[0] = A * ((A + 1) - (A - 1) * cs + s); b[1] = 2 * A * ((A - 1) - (A + 1) * cs); b[2] = A * ((A + 1) - (A - 1) * cs - s);
                a[0] = (A + 1) + (A - 1) * cs + s; a[1] = -2 * ((A - 1) + (A + 1) * cs); a[2] = (A + 1) + (A - 1) * cs - s; break;
        case 3: b[0] = A * ((A + 1) + (A - 1) * cs + s); b[1] = -2 * A * ((A - 1) + (A + 1) * cs); b[2] = A * ((A + 1) + (A - 1) * cs - s);
                a[0] = (A + 1) - (A - 1) * cs + s; a[1] = 2 * ((A - 1) - (A + 1) * cs); a[2] = (A + 1) - (A - 1) * cs - s; break;
        case 4: b[0] = (1 - cs) / 2; b[1] = 1 - cs; b[2] = (1 - cs) / 2; break;
        default: b[0] = (1 + cs) / 2; b[1] = -(1 + cs); b[2] = (1 + cs) / 2; break;
    }
    const double w = 6.283185307179586 * hz / kSr;
    const auto power = [w] (const double* c)
    {
        const double re = c[0] + c[1] * std::cos (w) + c[2] * std::cos (2 * w), im = c[1] * std::sin (w) + c[2] * std::sin (2 * w);
        return re * re + im * im;
    };
    return 10.0 * std::log10 (std::max (power (b) / power (a), 1.0e-20));
}
} // namespace

TEST (fx_eq_bands_follow_the_cookbook_sections_and_the_resonance_laws)
{
    struct Row { int band, mode, kind; float hz, gainDb, res; };
    const Row rows[] = {
        { 0, 0, 2, 250, 12, 0.6f }, { 0, 1, 5, 250, 0, 0.6f }, { 1, 0, 0, 1000, 12, 0.6f }, { 1, 0, 0, 1000, 12, 1.0f }, { 1, 1, 1, 1000, 0, 0.3f },
        { 3, 0, 3, 4000, -12, 0.6f }, { 3, 1, 4, 4000, 0, 0.6f }, { 2, 1, 0, 2000, -9, 0.3f }, { 2, 2, 1, 2000, 0, 0.3f },
    };
    for (const Row& row : rows)
        for (const double probe : { 63.0, 250.0, 700.0, 1000.0, 2000.0, 4000.0, 11000.0 })
        {
            synth::Equalizer eq;
            eq.prepare (kSr);
            synth::Equalizer::Params p;
            synth::Equalizer::Band* bands[4] = { &p.low, &p.mid, &p.mid2, &p.high };
            p.mid.gainDb = 0.0f; // the other bands flat: peaks and shelves without gain
            *bands[row.band] = { row.mode, row.hz, row.gainDb, row.res };
            eq.set (p);
            std::vector<float> l (32768), r (32768);
            for (size_t i = 0; i < l.size(); ++i)
                l[i] = r[i] = 0.1f * static_cast<float> (std::sin (6.283185307179586 * probe * static_cast<double> (i) / kSr));
            eq.process (l.data(), r.data(), static_cast<int> (l.size()), 0, static_cast<int> (l.size()));
            double sum = 0.0;
            for (size_t i = l.size() / 2; i < l.size(); ++i)
                sum += static_cast<double> (l[i]) * l[i];
            const double got = 10.0 * std::log10 (std::max (sum / (l.size() / 2) / 0.005, 1.0e-20)), want = rbjDb (row.kind, row.hz, row.res, row.gainDb, probe);
            if (want > -40.0)
            {
                if (!CHECK (std::fabs (got - want) < 0.1) || verbose())
                    std::printf ("    band %d mode %d @%g Hz: %.2f dB, cookbook %.2f dB\n", row.band, row.mode, probe, got, want);
            }
            else
                CHECK (got < -34.0);
        }
}

TEST (fx_eq_keys_reach_the_sections_and_the_second_mid_band_adds)
{
    // two peaks add in dB
    const auto two = fxGain ({ { "eq.on", 1 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 6 }, { "eq.mid2.mode", 1 }, { "eq.mid2.cutoff", 1000 }, { "eq.mid2.gain", 6 } }, kEqFreqs);
    CHECK (std::fabs (two[4] - 12.0) < 1.0); // spec 6: +-1 dB
    const auto none = fxGain ({ { "eq.on", 1 }, { "eq.mid2.mode", 0 }, { "eq.mid2.gain", 12 } }, kEqFreqs);
    for (double g : none)
    {
        if (verbose())
            std::printf ("    mid2 off: %.4f dB\n", g);
        CHECK (std::fabs (g) < 1.0e-5); // a band switched off leaves the signal as it was, within the rounding of the slot's normalised values
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// compressor: the laws of docs/dsp-knowledge/compressor.md

namespace
{
/** RMS gain in dB of the settled half second for a 630 Hz sine (or a 1 kHz square: its instantaneous peak is constant, so the one band law holds exactly) of amplitude `amp`. */
double compressorGainDb (synth::Compressor::Params p, float amp, bool square)
{
    synth::Compressor c;
    c.prepare (kSr);
    c.set (p);
    const int n = static_cast<int> (kSr);
    std::vector<float> l (n), r (n);
    for (int i = 0; i < n; ++i)
        l[i] = r[i] = square ? ((i % 48) < 24 ? amp : -amp) : amp * static_cast<float> (std::sin (6.283185307179586 * 630.0 * i / kSr));
    const std::vector<float> in = l;
    for (int pos = 0; pos < n; pos += 128)
        c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    double si = 0.0, so = 0.0;
    for (int i = n / 2; i < n; ++i)
    {
        si += static_cast<double> (in[i]) * in[i];
        so += static_cast<double> (l[i]) * l[i];
    }
    return 10.0 * std::log10 (so / si);
}

/** Three bands with crossovers far from 630 Hz; the low and the high band neither reduce nor lift. */
synth::Compressor::Params midBandOnly (float threshold, float ratio, float upward)
{
    synth::Compressor::Params p;
    p.crossLow = 20.0f;
    p.crossHigh = 18000.0f;
    p.knobs.multiband = true;
    p.knobs.threshold = threshold;
    p.knobs.ratio = ratio;
    p.knobs.upward = upward;
    for (int b : { 0, 2 })
    {
        p.knobs.band[b].ratio = 0.0f;
        p.knobs.band[b].upward = 0.5f;
    }
    return p;
}
} // namespace

TEST (fx_compressor_one_band_static_law)
{
    for (const float t : { 0.5f, 0.7f })
        for (const float ratio : { 2.0f, 4.0f, 20.0f })
            for (const float makeup : { 1.0f, 2.0f })
                for (const float amp : { 0.01f, 0.4f, 0.9f })
                {
                    synth::Compressor::Params p;
                    p.knobs.threshold = t;
                    p.knobs.ratio = ratio;
                    p.knobs.makeup = makeup;
                    const double u = 1.0 - t, thr = 20.0 * std::log10 (3.43 * u * u * u + 3.44e-6) - 0.4, in = 20.0 * std::log10 (amp);
                    const double want = -(1.0 - 1.0 / ratio) * std::max (in - thr, 0.0) + 20.0 * std::log10 (1.0 + 31.0 / 30.0 * (makeup - 1.0));
                    CHECK_NEAR (compressorGainDb (p, amp, true), want, 0.05);
                }
}

TEST (fx_compressor_three_band_static_law_down_and_up)
{
    const auto levelDb = [] (float amp) { return 10.0 * std::log10 (0.5 * amp * amp); }; // band power of a sine
    // downward: mid threshold = 7.52 - t^2 (121.2 - 96 (offset - 1)), reduction 1 - 1/R dB per dB
    for (const float offset : { 1.0f, 1.5f })
        for (const float amp : { 0.5f, 0.05f })
        {
            auto p = midBandOnly (0.6f, 4.0f, 0.0f);
            p.knobs.band[1].offset = offset;
            const double thr = 7.52 - 0.36 * (121.2 - 96.0 * (offset - 1.0));
            CHECK_NEAR (compressorGainDb (p, amp, false), -0.75 * std::max (levelDb (amp) - thr, 0.0), 0.2);
        }
    // upward: lower threshold = upper - deadband; slope = Upward (2 band upward - 1)
    for (const float bandUp : { 1.0f, 0.25f })
    {
        auto p = midBandOnly (0.5f, 4.0f, 0.5f);
        p.knobs.band[1].upward = bandUp;
        const double lower = 7.52 - 0.25 * 121.2 - 7.0;
        const double slope = 0.5 * (2.0 * bandUp - 1.0);
        CHECK_NEAR (compressorGainDb (p, 0.01f, false), slope * (lower - levelDb (0.01f)), 0.2);
    }
}

// The dry part of the three band mode passes the same crossovers as the wet part (Align Dry), so a neutral compressor is flat at every Mix; without it the Mix notches at the crossovers.
TEST (fx_compressor_multiband_align_dry_keeps_the_mix_flat_across_the_crossovers)
{
    const auto gainDb = [] (float mix, bool align, double hz)
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.knobs.multiband = true;
        p.knobs.ratio = 1.0f;
        p.mix = mix;
        p.alignDry = align;
        c.set (p);
        const int n = static_cast<int> (kSr);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
            l[i] = r[i] = 0.25f * static_cast<float> (std::sin (6.283185307179586 * hz * i / kSr));
        c.process (l.data(), r.data(), n);
        double s = 0.0;
        for (int i = n / 2; i < n; ++i)
            s += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (s / (n / 2) / 0.03125 + 1.0e-20);
    };
    for (const double hz : { 128.3, 440.0, 2500.0 })
        for (const float mix : { 0.0f, 0.25f, 0.5f, 0.75f })
            CHECK_NEAR (gainDb (mix, true, hz), gainDb (1.0f, true, hz), 0.05);
    CHECK (gainDb (0.5f, false, 128.3) < -20.0); // 24 dB at 50 % (docs/dsp-knowledge/compressor.md)
}

TEST (fx_compressor_limiter_holds_the_ceiling_and_reports_the_look_ahead)
{
    // Ratio at the top: the threshold is the ceiling 3.43 (1 - t)^3 + 3.44e-6 itself, the make-up 1 + 2.1 (m - 1) behind it
    for (const float makeup : { 1.0f, 2.0f })
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.knobs.ratio = 64.0f;
        p.knobs.makeup = makeup;
        c.set (p);
        std::vector<float> l (48000), r (48000);
        for (int i = 0; i < 48000; ++i)
            l[i] = r[i] = 0.9f * static_cast<float> (std::sin (6.283185307179586 * 1000.0 * i / kSr));
        c.process (l.data(), r.data(), 48000);
        double peak = 0.0;
        for (int i = 24000; i < 48000; ++i)
            peak = std::max (peak, static_cast<double> (std::fabs (l[i])));
        const double want = (3.43 * 0.125 + 3.44e-6) * (1.0 + 2.1 * (makeup - 1.0));
        CHECK_NEAR (20.0 * std::log10 (peak / want), 0.0, 0.1);
    }
    auto e = make();
    set (*e, "compressor.on", 1);
    set (*e, "compressor.ratio", 64);
    sbtest::render (*e, {}, 512, 256);
    CHECK_EQ (e->latencySamples(), static_cast<int> (kSr * (0.00099 + 0.000005 * 90.1))); // look-ahead 0.99 ms + 0.005 x Attack (default 90.1 ms)
}

TEST (fx_compressor_one_band_and_three_bands_have_their_hard_ceilings_behind_the_makeup)
{
    const auto peakOf = [] (bool multiband, float ratio = 4.0f, bool sine = false)
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.knobs.multiband = multiband;
        p.knobs.threshold = 0.0f;
        p.knobs.ratio = ratio;
        p.knobs.makeup = 31.0f; // gain 32 (64 at Limit)
        c.set (p);
        const int n = static_cast<int> (kSr);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
        {
            const float ph = 130.81f * static_cast<float> (i) / static_cast<float> (kSr);
            l[i] = r[i] = sine ? 0.45f * std::sin (6.2831853f * ph) : 0.45f * (2.0f * std::fmod (ph, 1.0f) - 1.0f);
        }
        c.process (l.data(), r.data(), n);
        double peak = 0.0;
        for (int i = n / 4; i < n; ++i)
            peak = std::max (peak, static_cast<double> (std::fabs (l[i])));
        return peak;
    };
    CHECK (peakOf (false) > 3.2 && peakOf (false) < 4.1); // 3.3244 and the droop of the 12 Hz high pass behind it
    CHECK (peakOf (true) > 6.0 && peakOf (true) < 8.5);  // 6.6488 (2 * kOneBandCeiling) and the droop of the 12 Hz high pass behind it
    const double sinePeak = peakOf (true, 64.0f, true);
    CHECK (sinePeak > 6.5 && sinePeak < 7.8);
}

// The upward gain of a band ends at 63 (36 dB): a sine far below the lower threshold keeps that gain at any level.
TEST (fx_compressor_multiband_upward_gain_ends_at_63)
{
    auto p = midBandOnly (0.5f, 1.0f, 1.0f);
    CHECK_NEAR (compressorGainDb (p, 1.0e-5f, false), 20.0 * std::log10 (63.0), 0.1);
    CHECK_NEAR (compressorGainDb (p, 1.0e-6f, false), compressorGainDb (p, 1.0e-5f, false), 0.05); // the plateau, not a slope
}

// The detectors of the three bands start at zero: the upward gain of a quiet tone is there from the first milliseconds, with the overshoot of the 5 ms power average on it, and does not
// wait for the Release. Reference (m-1251): 1047 Hz, threshold knob 0.14, Upward 75 %, Release 111 ms: 24.6 dB after 2 ms, 25.1 after 4, 24.3 after 20 and from then on.
TEST (fx_compressor_multiband_upward_gain_is_there_from_the_note_start)
{
    synth::Compressor c;
    c.prepare (kSr);
    synth::Compressor::Params p;
    p.attackMs = 0.1f;
    p.releaseMs = 111.0f;
    p.knobs.multiband = true;
    p.knobs.threshold = 0.14f;
    p.knobs.upward = 0.75f;
    c.set (p);
    const int lead = static_cast<int> (0.1 * kSr), n = static_cast<int> (0.6 * kSr), period = static_cast<int> (kSr / 1000.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int i = lead; i < n; ++i)
        l[i] = r[i] = 0.007f * std::sin (6.2831853f * static_cast<float> ((i - lead) % period) / static_cast<float> (period));
    const std::vector<float> in = l;
    for (int pos = 0; pos < n; pos += 128)
        c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    const auto gainAt = [&] (double ms)
    {
        const int a = lead + static_cast<int> (ms * 0.001 * kSr);
        double x = 0.0, y = 0.0;
        for (int i = a; i < a + 2 * period; ++i) { x += static_cast<double> (in[i]) * in[i]; y += static_cast<double> (l[i]) * l[i]; }
        return 10.0 * std::log10 (y / x);
    };
    const double settled = gainAt (450.0);
    if (verbose())
        std::printf ("    settled %.2f dB, at 1 ms %.2f, 3 ms %.2f, 20 ms %.2f\n", settled, gainAt (1.0), gainAt (3.0), gainAt (20.0));
    CHECK (settled > 15.0);
    CHECK_NEAR (gainAt (3.0) - settled, 0.8, 0.4);
    CHECK_NEAR (gainAt (20.0) - settled, 0.0, 0.3);
}

// The imported Utility keeps its 24 dB/oct high pass and 12 dB/oct low pass in the path at the ends of their knobs (20 Hz, 20 kHz), as the source does:
// the source Utility at HPF 20 Hz / LPF 20 kHz on white noise is -0.29 dB at 50 Hz, -0.06 dB at 71 Hz and -1.12 dB at 18 kHz.
TEST (fx_imported_utility_keeps_the_filters_in_the_path_at_the_knob_ends)
{
    using namespace synthyboy::synth;
    const auto gainDb = [] (float freqHz)
    {
        ModuleValues values (11);
        values["utility.hpf"] = 20.0f;
        values["utility.lpf"] = 20000.0f;
        auto module = makeFxModule (10);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.v);
        constexpr int frames = 8192;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 4096; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 4096.0, 1.0e-20)) - 10.0 * std::log10 (0.5 * 0.45 * 0.45);
    };
    CHECK_NEAR (gainDb (50.0f), -0.29, 0.1);
    CHECK_NEAR (gainDb (71.0f), -0.06, 0.05);
    CHECK_NEAR (gainDb (18000.0f), -0.70, 0.05); // a sine at 18 kHz; the -1.12 dB above is the energy of the 15 .. 21 kHz band
    CHECK_NEAR (gainDb (1000.0f), 0.0, 0.01);
}
