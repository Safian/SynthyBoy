// SynthyBoy - engine: the equalizer, four bands of the RBJ cookbook as transposed direct form II sections whose state runs through every edit. Original code.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "fx_dsp.h"
#include "fx_makeup.h"

namespace synthyboy
{
namespace synth
{
class Equalizer
{
public:
    /** mode: low 0 Shelf, 1 High pass; mid 0 Peak, 1 Notch; mid2 0 Off, 1 Peak, 2 Notch; high 0 Shelf, 1 Low pass. res is the knob 0 .. 1. */
    struct Band { int mode = 0; float hz = 1000.0f, gainDb = 0.0f, res = 0.3f; };
    struct Params { Band low, mid, mid2, high; };

    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset() noexcept
    {
        for (auto& c : state)
            for (auto& s : c)
                s = State();
        for (auto& j : jumped)
            j = false;
        primed = false;
        for (auto& k : rbjKey)
            k.valid = false;
    }
    void set (const Params& np) noexcept
    {
        p = np;
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 5 && ! jumped[b]; ++k) // a far jump that has not been played yet keeps its old section, also when the settings come twice
                prevCo[b][k] = primed ? curCo[b][k] : 0.0;
        const Voicing before[4] = { voicing[0], voicing[1], voicing[2], voicing[3] };
        designRbj (0, p.low.mode == 1 ? Biquad::highpass : Biquad::lowShelf, p.low, p.low.mode == 0);
        designRbj (1, p.mid.mode == 1 ? Biquad::notch : Biquad::peak, p.mid, false);
        Band mid2 = p.mid2;
        if (mid2.mode == 0)
            mid2.gainDb = 0.0f; // switched off: a 0 dB peak, so that the poles stay and the tail of the band rings out instead of being cut
        designRbj (2, mid2.mode == 2 ? Biquad::notch : Biquad::peak, mid2, false);
        designRbj (3, p.high.mode == 1 ? Biquad::lowpass : Biquad::highShelf, p.high, p.high.mode == 0);
        if (!primed)
        {
            for (int b = 0; b < 4; ++b)
                for (int k = 0; k < 5; ++k)
                    prevCo[b][k] = curCo[b][k];
            primed = true;
            return;
        }
        for (int b = 0; b < 4; ++b)
            if (! before[b].sharesHistory (voicing[b]))
            {
                for (auto& c : state)
                {
                    if (! jumped[b])
                    {
                        c[b].old1 = c[b].z1;
                        c[b].old2 = c[b].z2;
                    }
                    c[b].z1 = c[b].z2 = 0.0;
                }
                jumped[b] = true;
            }
    }
    /** t0 / period: the position of the call in the control period (the coefficients are interpolated across it: every blend of two stable sections is stable; a band that jumped far is crossfaded from the old section to a fresh one). */
    void process (float* l, float* r, int n, int t0, int period) noexcept
    {
        float* io[2] = { l, r };
        const double invP = 1.0 / static_cast<double> (std::max (period, 1));
        // band after band, every band over the whole call (a band only needs the output of the band before it for the same sample, and the sections of both channels are independent: the
        // same arithmetic as the sample by sample loop over the bands). A band whose coefficients stand still runs on the coefficients themselves.
        for (int b = 0; b < 4; ++b)
        {
            if (idle (b))
                continue;
            if (jumped[b])
            {
                for (int c = 0; c < 2; ++c)
                {
                    State& q = state[c][b];
                    for (int i = 0; i < n; ++i)
                    {
                        const double x = io[c][i], from = rbjSample (prevCo[b], x, q.old1, q.old2), to = rbjSample (curCo[b], x, q.z1, q.z2);
                        io[c][i] = static_cast<float> (from + (to - from) * std::min (1.0, static_cast<double> (t0 + i + 1) * invP));
                    }
                }
                continue;
            }
            if (steady (prevCo[b], curCo[b]))
            {
                const double co[] = { curCo[b][0], curCo[b][1], curCo[b][2], curCo[b][3], curCo[b][4] };
                for (int c = 0; c < 2; ++c)
                {
                    State& q = state[c][b];
                    double z1 = q.z1, z2 = q.z2;
                    float* const x = io[c];
                    for (int i = 0; i < n; ++i)
                        x[i] = rbjSample (co, x[i], z1, z2);
                    q.z1 = z1;
                    q.z2 = z2;
                }
                continue;
            }
            for (int i = 0; i < n; ++i)
            {
                const double t = static_cast<double> (t0 + i + 1) * invP;
                double co[5];
                for (int k = 0; k < 5; ++k)
                    co[k] = prevCo[b][k] + (curCo[b][k] - prevCo[b][k]) * t;
                for (int c = 0; c < 2; ++c)
                {
                    State& q = state[c][b];
                    io[c][i] = rbjSample (co, io[c][i], q.z1, q.z2);
                }
            }
        }
        // a decaying tail ends here, long before it could reach the denormal range
        for (auto& c : state)
            for (auto& s : c)
            {
                if (std::fabs (s.z1) < 1.0e-30)
                    s.z1 = 0.0;
                if (std::fabs (s.z2) < 1.0e-30)
                    s.z2 = 0.0;
            }
        if (t0 + n >= period)
            for (int b = 0; b < 4; ++b)
            {
                jumped[b] = false;
                for (int k = 0; k < 5; ++k)
                    prevCo[b][k] = curCo[b][k];
            }
    }

private:
    // Double precision for the design, the coefficients and the state: with float32 a peak at 20 Hz was up to 1.55 dB off its formula, and the rounding noise of the state was
    // -84 dB of the signal in low bands.
    struct State { double z1 = 0.0, z2 = 0.0, old1 = 0.0, old2 = 0.0; }; // old: the section before a far jump, while it fades out
    /** What scales the state of a section: the kind of its poles and their frequency. Up to a third of an octave a kept state overshoots no more than a fresh section; from half an
        octave it does (measured), up to tens of dB. A peak and a notch have the same poles. */
    struct Voicing
    {
        int poles = 0;
        double hz = 1000.0;
        bool sharesHistory (const Voicing& o) const noexcept { return poles == o.poles && o.hz <= hz * 1.2599210498948732 && hz <= o.hz * 1.2599210498948732; }
    };
    static float rbjSample (const double* co, double x, double& z1, double& z2) noexcept
    {
        const double y = co[0] * x + z1;
        z1 = co[1] * x - co[3] * y + z2;
        z2 = co[2] * x - co[4] * y;
        return static_cast<float> (y);
    }
    /** The inputs of a band design, compared by their bits: a design that was made for the same inputs is not made again (pow, tan, sin, cos, sqrt per band and control period). */
    struct DesignKey
    {
        int kind = 0;
        float hz = 0.0f, gainDb = 0.0f, res = 0.0f;
        bool valid = false;
        bool same (int k, const Band& b) const noexcept
        {
            return valid && kind == k && std::memcmp (&hz, &b.hz, 4) == 0 && std::memcmp (&gainDb, &b.gainDb, 4) == 0 && std::memcmp (&res, &b.res, 4) == 0;
        }
        void store (int k, const Band& b) noexcept { kind = k; hz = b.hz; gainDb = b.gainDb; res = b.res; valid = true; }
    };
    /** True if a coefficient set stands still (then it is used as it is, without the interpolation). */
    static bool steady (const double* prev, const double* cur) noexcept
    {
        for (int k = 0; k < 5; ++k)
            if (! (prev[k] == cur[k]))
                return false;
        return true;
    }
    /** A band whose numerator is its denominator (0 dB, or switched off) and whose tail has left the section: the signal passes unchanged, also while such a band moves. */
    bool idle (int b) const noexcept
    {
        if (jumped[b])
            return false; // the old section still fades out
        for (const double* co : { prevCo[b], curCo[b] })
            if (! (co[0] == 1.0 && co[1] == co[3] && co[2] == co[4]))
                return false;
        for (const auto& c : state)
            if (c[b].z1 != 0.0 || c[b].z2 != 0.0)
                return false;
        return true;
    }
    void designRbj (int band, Biquad::Type type, const Band& b, bool shelf) noexcept
    {
        // (the key holds the type and the shelf flag: the shelf flag of the call is the mode of the band, which is not in the key of the band)
        const int kindKey = static_cast<int> (type) * 2 + (shelf ? 1 : 0);
        if (rbjKey[band].same (kindKey, b))
            return;
        rbjKey[band].store (kindKey, b);
        const double r = clamp01 (b.res);
        const double q = shelf ? 0.4 + 1.7417 * r * r * r : 0.1 + 18.9053 * r * r * r * r;
        const double w0 = 2.0 * 3.14159265358979323846 * std::clamp (static_cast<double> (b.hz), 10.0, sampleRate * 0.499) / sampleRate;
        voicing[band] = { type == Biquad::notch ? static_cast<int> (Biquad::peak) : static_cast<int> (type), std::max (static_cast<double> (b.hz), 10.0) };
        const double cs = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
        switch (type)
        {
            case Biquad::lowpass: store (band, (1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + alpha, -2 * cs, 1 - alpha); return;
            case Biquad::highpass: store (band, (1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + alpha, -2 * cs, 1 - alpha); return;
            case Biquad::notch: store (band, 1, -2 * cs, 1, 1 + alpha, -2 * cs, 1 - alpha); return;
            default: break;
        }
        const double A = std::pow (10.0, std::clamp (static_cast<double> (b.gainDb), -24.0, 24.0) / 40.0);
        if (type == Biquad::peak)
        {
            store (band, 1 + alpha * A, -2 * cs, 1 - alpha * A, 1 + alpha / A, -2 * cs, 1 - alpha / A);
            return;
        }
        const double s = type == Biquad::lowShelf ? 1.0 : -1.0; // the high shelf is the low shelf with the cosine turned over
        const double sq = 2.0 * std::sqrt (A) * alpha;
        store (band, A * ((A + 1) - s * (A - 1) * cs + sq), s * 2 * A * ((A - 1) - s * (A + 1) * cs), A * ((A + 1) - s * (A - 1) * cs - sq),
               (A + 1) + s * (A - 1) * cs + sq, -s * 2 * ((A - 1) + s * (A + 1) * cs), (A + 1) + s * (A - 1) * cs - sq);
    }
    void store (int band, double b0, double b1, double b2, double a0, double a1, double a2) noexcept
    {
        const double co[5] = { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
        std::copy (co, co + 5, curCo[band]);
    }

    Params p;
    double sampleRate = 48000.0;
    State state[2][4];
    double prevCo[4][5] = {}, curCo[4][5] = {};
    DesignKey rbjKey[4];
    Voicing voicing[4];
    bool jumped[4] = {};
    bool primed = false;
};
} // namespace synth
} // namespace synthyboy
