// SynthyBoy - core/fx-extra-b: the frequency shifter (Bode).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "bode_classic.h"

namespace synthyboy::fx
{
/** Eight all-pass delays, coefficient 0.25, in four pairs: each pair is a delay with an all-pass inside an all-pass. Blur scales the delays with its square; Blur 0 is a wire.
    The delays move to their length with one pole from the first sound after reset(). */
class BodeBlur
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    /** `lengths`: the four outer delays, then the four inner ones (samples at 48 kHz at Blur 1). */
    void set (float blur, const float (&lengths)[8]) noexcept;
    float process (float x) noexcept
    {
        heard = heard || x != 0.0f;
        if (!on)
            return x;
        if (gliding && heard)
            glide();
        for (int k = 0; k < 4; ++k)
        {
            const float outer = line[k].read (pos), inner = line[k + 4].read (pos);
            const float v = outer + kGain * inner;       // the inner all-pass, fed by the outer delay
            line[k + 4].write (pos, v);
            const float d = inner - kGain * v, u = x + kGain * d;
            line[k].write (pos, u);
            x = d - kGain * u;
        }
        pos = (pos + 1) & (kSize - 1);
        return x;
    }

private:
    void glide() noexcept;
    void tune (int k) noexcept;
    static constexpr float kGain = 0.25f;
    static constexpr int kSize = 2048;
    /** A delay with a first order all-pass for the fraction. */
    struct Line
    {
        std::vector<float> buf;
        int whole = 1;
        float c = 0.0f, last = 0.0f;
        float read (int p) noexcept
        {
            const float a = buf[static_cast<size_t> ((p - whole) & (kSize - 1))], b = buf[static_cast<size_t> ((p - whole - 1) & (kSize - 1))];
            const float y = b + c * (a - last);
            return last = std::fabs (y) < 1.0e-15f ? 0.0f : y;
        }
        void write (int p, float v) noexcept { buf[static_cast<size_t> (p)] = v; }
    };
    std::array<Line, 8> line;
    double scale = 1.0, step = 0.0;
    std::array<double, 8> length {}, target {}; // samples at 48 kHz: where the delays are and where they go
    bool gliding = false, heard = false;
    float now = -1.0f;
    int pos = 0;
    bool on = false;
};

/** The frequency shifter. The left input makes the band that is shifted down, the right input the one that is shifted up; Output Mix and Width set how much of each reaches the two outputs.
    Input + feedback -> blur -> all-pass pair -> carrier -> the two bands -> outputs, and through Balance and the delay back to both inputs. Measured: docs/dsp-knowledge/bode.md.
    Zero allocations or locks in process(). Denormal and NaN/inf safe. */
class Bode
{
public:

    struct Params
    {
        bool swap = false;        // the two bands change places in the outputs (the feedback keeps its own)
        bool monoInput = false;   // both shifters get the mean of the input
        float shift = 0.0f;       // -1.0 .. +1.0
        float range = 1000.0f;    // Hz
        float width = 1.0f;       // 1: left down, right up; 0: both in both
        float delay = 0.0f;       // seconds (0.0 .. 2.0)
        bool bpm = false;         // tempo sync
        double tempoBpm = 120.0;
        double delayBeats = 0.25; // in whole beats (e.g. 0.25 = 1/16)
        float feedback = 0.0f;    // 0 .. 1
        float balance = 0.0f;     // what the feedback takes: -1 the band shifted down .. +1 the one shifted up
        float blur = 0.0f;        // 0.0 .. 1.0
        float mix = 1.0f;         // 0.0 .. 1.0
        float outMix = 0.0f;      // -1 only the band shifted down .. +1 only the one shifted up
        float level = 0.0f;       // dB
    };

    Params params;

    Bode() noexcept;
    ~Bode() = default;

    /** Allocates delay and history buffers for the given sample rate and max block size. (non-RT) */
    void prepare (double sampleRate, int maxBlock);

    /** Clears all delay and filter histories. (RT safe) */
    void reset() noexcept;

    /** Resets the carrier oscillator phase. (RT safe) */
    void retrig() noexcept;

    /** Processes stereo in-place audio blocks. Block size n can be 1 to maxBlock. (RT safe) */
    void process (float* l, float* r, int n) noexcept;

    /** The real shift for the nominal one (Hz): 0.24 % less at 500 Hz, 6.4 % at 5000 Hz. Fitted to 16 measured shifts, error at most 0.2 Hz. */
    static double realShift (double hz) noexcept;
    /** The share of the band shifted up in the left and the right output; the rest is the band shifted down. */
    static void upShares (float outMix, float width, bool swap, float& left, float& right) noexcept
    {
        const float m = std::clamp (outMix, -1.0f, 1.0f), both = 0.5f * (1.0f + m), split = 0.5f * std::clamp (width, 0.0f, 1.0f) * (1.0f - std::fabs (m));
        left = swap ? 1.0f - (both - split) : both - split;
        right = swap ? 1.0f - (both + split) : both + split;
    }

    /** Constant latency of the all-pass pair in frames. */
    int latency() const noexcept { return classicDryDelay; }

private:
    double m_sampleRate = 48000.0;

    std::vector<float> m_delay;   // the feedback, mono
    int m_delayWritePos = 0;
    BodeBlur m_blur[2];
    bode_classic::Channel m_pair[2];
    std::array<float, 64> m_dryL {}, m_dryR {};
    int m_dryPos = 0;
    int classicDryDelay = 11;
    double m_carrierPhase = 0.0;
    struct SmoothState
    {
        float feedback = 0.0f, upBack = 0.5f, upL = 0.0f, upR = 1.0f, mix = 1.0f, level = 1.0f;
        double samples = 0.0, phaseInc = 0.0;
        bool valid = false;
    } m_smooth;
};
} // namespace synthyboy::fx
