// SynthyBoy - engine: the reverb: five networks, the pre-delay and the mix. Original code.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

#include "reverb_cores.h"

namespace synthyboy
{
namespace synth
{
struct MixGains
{
    float dry, wet;
    /** wet sin^2 a, dry 1 - sin^4 a of the Mix knob a = 0 .. pi / 2 (measured). */
    explicit MixGains (float mix) noexcept
    {
        const float s = std::sin (clamp01 (mix) * (kPif * 0.5f));
        wet = s * s;
        dry = 1.0f - wet * wet;
    }
    float apply (float d, float w) const noexcept { return d * dry + w * wet; }
};

class Reverb
{
public:
    using Params = ReverbSettings;
    static constexpr float kMaxPreDelay = 2.5f;

    Reverb() = default;
    // the rings point into the storage: a copy would point into the storage of the other reverb
    Reverb (const Reverb&) = delete;
    Reverb& operator= (const Reverb&) = delete;

    /** One block of storage: the two pre-delay rings, then, overlapping, the rings of the five networks (one runs at a time). It comes from calloc, so pages no setting has reached yet
        cost nothing; outside the active network it is always zero. */
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        storage.reset();
        floats = 0;
        layout (nullptr);
        storage.reset (static_cast<float*> (std::calloc (floats, sizeof (float))));
        if (storage == nullptr)
            throw std::bad_alloc();
        layout (storage.get());
        active = -1;
        preK = static_cast<float> (1.0 - std::exp (-1.0 / (0.065 * sr)));
        typeFadeStep = 1.0f / std::max (1.0f, 0.010f * static_cast<float> (sr));
        preFadeStep = 1.0f / std::max (1.0f, 0.030f * static_cast<float> (sr));
        preGlide = 0.0005f * static_cast<float> (sr);
        reset();
    }
    /** The reserved bytes of the rings (one block; touched only as far as a setting needs) and the number of blocks. */
    size_t memoryBytes() const noexcept { return storage != nullptr ? floats * sizeof (float) : 0; }
    int bufferAllocCount() const noexcept { return storage != nullptr ? 1 : 0; }
    /** The Hall starts at the default size and glides to its own while it sounds; after this call (before the first set) it starts there, for a
        measurement of the settled response. */
    void settleHallGlide() noexcept { hall.settle(); }

    void reset() noexcept
    {
        if (storage == nullptr)
            return;
        for (auto& r : pre) r.clear();
        clearActive();
        active = -1;
        preNow = preNext = -1.0f;
        preHeld = 0;
        wipeAt = 0;
        wiping = false;
        typeFade = 1.0f;
        dryRamp.reset();
        wetRamp.reset();
        configured = false;
    }
    void set (const Params& np) noexcept
    {
        const MixGains g (np.mix);
        dryRamp.set (g.dry);
        wetRamp.set (g.wet);
        Params q = np;
        q.type = std::clamp (q.type, 0, reverbmodel::kTypes - 1);
        const auto knobs = [] (const Params& a) { return std::array<float, 10> { a.size, a.decay, a.lowCut, a.highCut, a.tone, a.shape, a.rate, a.width, a.scaleA, a.scaleB }; };
        const bool first = active < 0;
        if (first)
            active = q.type;
        if (active == q.type && (first || ! configured || knobs (q) != knobs (p)))   // a network on its way out keeps its knobs
            setActive (q);
        p = q;
        configured = true;
    }
    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        if (! configured)
            set (p);
        if (typeFade <= 0.0f && active != p.type)
            wiping = true;
        if (wiping && ! nextType())   // the network before is silent and its rings are being wiped
        {
            run (l, r, n, t0, period, [] (float, float, float& wl, float& wr) noexcept { wl = wr = 0.0f; });
            return;
        }
        switch (active)
        {
            case reverbmodel::kPlate: run (l, r, n, t0, period, [this] (float a, float b, float& wl, float& wr) noexcept { plate.step (a, b, wl, wr); }); break;
            case reverbmodel::kHall: run (l, r, n, t0, period, [this] (float a, float b, float& wl, float& wr) noexcept { hall.step (a, b, wl, wr); }); break;
            case reverbmodel::kVintage: run (l, r, n, t0, period, [this] (float a, float b, float& wl, float& wr) noexcept { vintage.step (a, b, wl, wr); }); break;
            case reverbmodel::kSpace: run (l, r, n, t0, period, [this] (float a, float b, float& wl, float& wr) noexcept { wl = wr = space.step (a, b); }); break;
            default: run (l, r, n, t0, period, [this] (float a, float b, float& wl, float& wr) noexcept { abyss.step (a, b, wl, wr); }); break;
        }
    }

private:
    struct Free { void operator() (float* q) const noexcept { std::free (q); } };

    void layout (float* base) noexcept
    {
        size_t at = 0;
        for (auto& r : pre) r.place (base, at, (kMaxPreDelay + 0.02) * sr + 1024.0);
        const size_t start = at;
        const auto core = [&] (auto& c) { at = start; c.layout (base, at, sr); floats = std::max (floats, at); };
        core (plate);
        core (hall);
        core (vintage);
        core (space);
        core (abyss);
    }
    void setActive (const Params& q) noexcept
    {
        switch (active)
        {
            case reverbmodel::kPlate: plate.set (q); break;
            case reverbmodel::kHall: hall.set (q); break;
            case reverbmodel::kVintage: vintage.set (q); break;
            case reverbmodel::kSpace: space.set (q); break;
            default: abyss.set (q); break;
        }
    }
    /** A changed type: the wet part fades out, the rings of the network are wiped a slice per call (the next one uses the same storage and must find silence; one wipe of megabytes would
        hold up the audio thread), then the new network fades in. True when it is there. */
    bool nextType() noexcept
    {
        size_t left = kWipePerCall;
        bool clean = true;
        const auto wipe = [&] (ReverbRing& q) noexcept { clean = q.wipe (wipeAt, left) && clean; };
        switch (active)
        {
            case reverbmodel::kPlate: plate.eachRing (wipe); break;
            case reverbmodel::kHall: hall.eachRing (wipe); break;
            case reverbmodel::kVintage: break;   // short lines at a low rate: clearActive () does it
            case reverbmodel::kSpace: space.eachRing (wipe); break;
            default: abyss.eachRing (wipe); break;
        }
        if (! clean)
            return false;
        clearActive();   // what is left: the states and the shortest ring lengths
        active = p.type;
        setActive (p);
        wiping = false;
        return true;
    }
    void clearActive() noexcept
    {
        switch (active)
        {
            case reverbmodel::kPlate: plate.clear(); break;
            case reverbmodel::kHall: hall.clear(); break;
            case reverbmodel::kVintage: vintage.clear(); break;
            case reverbmodel::kSpace: space.clear(); break;
            case reverbmodel::kAbyss: abyss.clear(); break;
            default:   // the first network of this storage: every one of them starts from silence
                plate.clear(); hall.clear(); vintage.clear(); space.clear(); abyss.clear();
                break;
        }
    }
    template<class Core>
    void run (float* l, float* r, int n, int t0, int period, Core&& core) noexcept
    {
        const bool isVintage = active == reverbmodel::kVintage;
        const float target = std::clamp (p.predelay, 0.0f, kMaxPreDelay) * static_cast<float> (sr) + (isVintage ? vintage.transport() : 0.0f);
        for (auto& q : pre) q.need (std::max ({ preNow, preNext, target }) + 8.0f);
        if (preNow < 0.0f)   // the line is new and its silence is real
        {
            preNow = preNext = target;
            preHeld = pre[0].mask;
        }
        const auto tap = [&] (int c, float delay) noexcept -> float {
            if (! isVintage) return pre[c].linear (clock, delay);
            const int i0 = static_cast<int> (delay);
            const float f = delay - static_cast<float> (i0);
            const uint32_t k = clock - static_cast<uint32_t> (i0);
            if (f == 0.0f) return pre[c].at (k);
            const float y0 = i0 > 0 ? pre[c].at (k + 1) : pre[c].at (k), y1 = pre[c].at (k), y2 = pre[c].at (k - 1), y3 = pre[c].at (k - 2);
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        };
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        const bool ramp = dryRamp.active (period) || wetRamp.active (period);
        const MixGains g (p.mix);
        for (int i = 0; i < n; ++i)
        {
            // A moved pre-delay fades from the old place of the line to the new one: a moving read position would bend the pitch of the reverb. Only a step too small to hear glides.
            // The old place plays on until the line has recorded the new one.
            if (preNext != preNow)
            {
                preFade += preFadeStep;
                if (preFade >= 1.0f)
                    preNow = preNext;
            }
            else if (preNow != target && static_cast<float> (preHeld) >= target + 3.0f * (target > 0.0f))
            {
                if (std::fabs (target - preNow) > preGlide || target == 0.0f || preNow == 0.0f)
                {
                    preNext = target;
                    preFade = 0.0f;
                }
                else
                {
                    preNow += (target - preNow) * preK;
                    if (std::fabs (target - preNow) < 1.0e-3f)
                        preNow = target;
                    preNext = preNow;
                }
            }
            const float x[2] = { l[i], r[i] };
            float w[2] = { 0.0f, 0.0f };
            core (x[0], x[1], w[0], w[1]);
            if (! wiping && (typeFade < 1.0f || active != p.type))
            {
                typeFade = std::clamp (typeFade + (active != p.type ? -typeFadeStep : typeFadeStep), 0.0f, 1.0f);
                w[0] *= typeFade;
                w[1] *= typeFade;
            }
            if (preNow > 0.0f || preNext > 0.0f || target > 0.0f)
            {
                preHeld = std::min (preHeld + 1, pre[0].mask);
                const bool fading = preNext != preNow;
                const float s = preFade * preFade * (3.0f - 2.0f * preFade);
                for (int c = 0; c < 2; ++c)
                {
                    pre[c].at (clock) = w[c];
                    w[c] = tap (c, preNow);
                    if (fading)
                        w[c] += s * (tap (c, preNext) - w[c]);
                }
            }
            else
                preHeld = 0;
            ++clock;
            if (isVintage)
                vintage.startOutput (x[0], x[1], w[0], w[1]);
            const float dry = ramp ? dryRamp.at (t0, i, invP) : g.dry, wet = ramp ? wetRamp.at (t0, i, invP) : g.wet;
            l[i] = x[0] * dry + w[0] * wet;
            r[i] = x[1] * dry + w[1] * wet;
        }
    }

    Params p;
    ReverbPlate plate;
    ReverbHall hall;
    ReverbVintage vintage;
    ReverbSpace space;
    ReverbAbyss abyss;
    std::unique_ptr<float, Free> storage;
    static constexpr size_t kWipePerCall = 8192;   // floats
    size_t floats = 0, wipeAt = 0;
    ReverbRing pre[2];
    ControlRamp dryRamp, wetRamp;
    double sr = 48000.0;
    float preNow = -1.0f, preNext = -1.0f, preFade = 0.0f, preFadeStep = 0.0f, preGlide = 0.0f, preK = 0.0f, typeFade = 1.0f, typeFadeStep = 0.0f;   // preNow -> preNext: the two pre-delays (samples) of a fade
    uint32_t preHeld = 0;   // the samples of the pre-delay line that are recorded in one piece
    uint32_t clock = 0;
    int active = -1;
    bool configured = false, wiping = false;
};
} // namespace synth
} // namespace synthyboy
