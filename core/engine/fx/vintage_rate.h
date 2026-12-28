// SynthyBoy - an inner sample rate for the reverbs that run at one of their own (Vintage 29761 Hz, Space 44100 Hz).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synthyboy {
namespace synth {

class VintageRate
{
public:
    static constexpr double kRate = 29761.0;

    /** innerRate: the rate of the network. shortInput: the way in is a 4 point Lagrange interpolation instead of the wide sinc and its one-pole (Space). */
    void prepare (double hostRate, double innerRate = kRate, bool shortInput = false)
    {
        lagrange = shortInput;
        hostPerTick = std::clamp (hostRate, 8000.0, 384000.0) / innerRate;
        inStep = std::min (1.0, 1.0 / hostPerTick);
        outStep = std::min (1.0, hostPerTick);
        inTaps = static_cast<int> (std::ceil (kRadius / inStep));
        outTaps = static_cast<int> (std::ceil (kRadius / outStep));
        const double rightWing = kRadius * std::max (1.0, hostPerTick);
        const double transportPhase = (kRadius - 1) * hostPerTick;
        latency = transportPhase + std::ceil (rightWing - transportPhase) + 1.0;
        window = &sincTable();
        reset();
    }

    void reset() noexcept
    {
        std::fill (input.begin(), input.end(), 0.0f);
        std::fill (output.begin(), output.end(), Stereo {});
        inPos = outPos = 0;
        nextTickHost = 0.0;
        inputLowpass = 0.0f;
    }

    // Keep the remaining external Vintage transport delay an integer host-frame count.
    double latencySamples() const noexcept { return latency; }   // the Lagrange way in adds one frame

    template<class Kernel>
    void process (float mono, Kernel&& kernel, float& left, float& right) noexcept
    {
        const auto imask = input.size() - 1;
        const auto omask = output.size() - 1;
        input[inPos] = mono;
        // nextTickHost is measured relative to the frame just written. Both
        // input wings read backwards from the two samples bracketing the tick.
        while (nextTickHost < 0.0)
        {
            const int base = static_cast<int> (std::floor (nextTickHost));
            const double frac = nextTickHost - base;
            std::size_t i = inPos + static_cast<std::size_t> (base);
            outPos = (outPos + 1) & omask;
            nextTickHost += hostPerTick;
            if (lagrange)   // one frame later than the sinc: it needs a frame after the bracket
            {
                const float x = static_cast<float> (frac), a = input[(i - 2) & imask], b = input[(i - 1) & imask], c = input[i & imask], d = input[(i + 1) & imask];
                const float u = x + 1.0f, v = x - 1.0f, w = x - 2.0f;
                kernel (-a * x * v * w / 6.0f + 0.5f * (b * u * v * w - c * u * x * w) + d * u * x * v / 6.0f, output[outPos].l, output[outPos].r);
                continue;
            }
            float sum = 0.0f;
            for (int j = 0; j < inTaps; ++j, --i)
                sum += input[i & imask] * weight ((j + frac) * inStep)
                     + input[(i + 1) & imask] * weight ((j + 1.0 - frac) * inStep);

            const float sample = sum * static_cast<float> (inStep);
            inputLowpass += 0.85f * (sample - inputLowpass);
            kernel (inputLowpass, output[outPos].l, output[outPos].r);
        }
        // The symmetric reconstruction reads the available internal history.
        const double age = (latencySamples() + nextTickHost) / hostPerTick - 1.0;
        const int base = static_cast<int> (std::floor (age));
        const double frac = age - base;
        Stereo sum {};
        for (int j = 0; j < outTaps; ++j)
        {
            const Stereo& a = output[(outPos - static_cast<std::size_t> (base - j)) & omask];
            const Stereo& b = output[(outPos - static_cast<std::size_t> (base + 1 + j)) & omask];
            const float wa = weight ((j + frac) * outStep);
            const float wb = weight ((j + 1.0 - frac) * outStep);
            sum.l += wa * a.l + wb * b.l;
            sum.r += wa * a.r + wb * b.r;
        }
        left = sum.l * static_cast<float> (outStep);
        right = sum.r * static_cast<float> (outStep);
        inPos = (inPos + 1) & imask;
        nextTickHost -= 1.0;
    }

private:
    struct Stereo { float l = 0.0f, r = 0.0f; };
    static constexpr int kRadius = 16, kPhases = 64;
    using Table = std::array<float, kRadius * kPhases + 2>;

    static double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int i = 1; i <= 32; ++i)
        {
            term *= (x * x) / (4.0 * i * i);
            sum += term;
        }
        return sum;
    }

    static const Table& sincTable()
    {
        // The half-phase response of the isolated source at exactly twice
        // the tank rate identifies this Kaiser window independently of the tank.
        static const Table table = [] {
            Table t {};
            constexpr double pi = 3.14159265358979323846;
            constexpr double radius = kRadius - 1.0 / kPhases;
            const double norm = besselI0 (15.0);
            t[0] = 1.0f;
            for (std::size_t i = 1; i < kRadius * kPhases; ++i)
            {
                const double x = static_cast<double> (i) / kPhases;
                const double r = x / radius;
                t[i] = static_cast<float> (std::sin (pi * x) / (pi * x)
                           * besselI0 (15.0 * std::sqrt (1.0 - r * r)) / norm);
            }
            return t;
        }();
        return table;
    }

    float weight (double x) const noexcept
    {
        if (x >= kRadius) return 0.0f;
        const double index = x * kPhases;
        const auto i = static_cast<std::size_t> (index);
        const float frac = static_cast<float> (index - static_cast<double> (i));
        return (*window)[i] + frac * ((*window)[i + 1] - (*window)[i]);
    }

    double hostPerTick = 1.0, nextTickHost = 0.0, inStep = 1.0, outStep = 1.0;
    double latency = 17.0;
    int inTaps = kRadius, outTaps = kRadius;
    std::size_t inPos = 0, outPos = 0;
    float inputLowpass = 0.0f;
    bool lagrange = false;
    // At 384 kHz the input wing spans 207 host frames. At 8 kHz the
    // reconstruction window and lookahead fit within 128 internal ticks.
    std::array<float, 256> input {};
    std::array<Stereo, 128> output {};
    const Table* window = nullptr;
};

} // namespace synth
} // namespace synthyboy
