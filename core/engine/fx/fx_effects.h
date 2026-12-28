// SynthyBoy - engine: the nine effects of the standard chain (chorus, compressor, delay, distortion, EQ, filter, flanger, phaser, reverb).
// Written from public DSP knowledge and tuned against the oracle (tools/oracle); original code.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "../dsp/fastmath.h"
#include "../dsp/simd.h"
#include "../dsp/neon_cmp.h"
#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <cstring>

#include "../osc/warp.h"
#include "../voice/filter_unit.h"
#include "fx_compressor.h"
#include "fx_distortion.h"
#include "fx_dsp.h"
#include "fx_eq.h"
#include "fx_makeup.h"
#include "fx_phaser_spread.h"
#include "fx_reverb.h"

namespace synthyboy
{
namespace synth
{
/** The soft limit inside the feedback loops: hardtanh with a knee at 1/8 of the range. */
inline float loopLimit (float v) noexcept
{
    return 8.0f * std::clamp (v * 0.125f, -1.0f, 1.0f);
}

/** The loop filter of the Delay: a band pass with a constant peak. Its normalised frequency stays fixed when the host rate changes; the bandwidth is given in octaves between the
    half power frequencies. */
inline void designLoopBand (Biquad& band, float freqHz, float bwOctaves) noexcept
{
    const double angle = (6.283185307179586 / 44100.0) * std::clamp (freqHz, 40.0f, 18000.0f);
    const double width = std::clamp (bwOctaves, 0.75f, 8.25f) * (26.0 / 15.0);
    const double alpha = std::sin (angle) * std::sinh (0.5 * std::log (2.0) * width);
    band.set (alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * std::cos (angle), 1.0 - alpha);
}

/** Every effect: prepare once, setParams once per control period, process in place. `mix` is 0 .. 1; the level (dB) is applied by the chain. */
class Delay
{
public:
    struct Params
    {
        float mix = 0.3f, feedback = 0.4f, timeL = 0.3f, timeR = 0.3f, cutoff = 848.5f, bandwidth = 6.75f, offsetL = 1.0f, offsetR = 1.0f; // the bandwidth of the loop filter in octaves
        int style = 1;
        bool hq = false, freeTime = false;
    };
    void prepare (double sr)
    {
        sampleRate = sr;
        for (auto& d : line)
            d.prepare (static_cast<int> (sr * 4.2));
        for (auto& k : tapCache)
            k.valid = false;
        glideValid = bandValid = false;
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : line) d.reset();
        for (auto& b : band) b.reset();
        primed = false;
        previousRead = {};
        mixDryRamp.reset();
        mixWetRamp.reset();
        fbRamp.reset();
    }
    void set (const Params& np) noexcept
    {
        p = np;
        const MixGains mg (p.mix);
        mixDryRamp.set (mg.dry);
        mixWetRamp.set (mg.wet);
        fbRamp.set (std::clamp (p.feedback, -1.0f, 1.0f));
    }
    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        const bool rampMix = mixDryRamp.active (period) || mixWetRamp.active (period);
        const bool rampFb = fbRamp.active (period);
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        const MixGains mg (p.mix);
        const float sr = static_cast<float> (sampleRate);
        // the target periods (seconds) of the two sides; Mid ping pong adds the right time to the left side
        float tL = p.timeL, tR = p.style == 0 ? p.timeL : p.timeR;
        const bool importedStereo = p.style == 1;
        if (p.freeTime)
        {
            tL -= 0.001f;
            tR -= 0.001f;
        }
        tL *= p.offsetL;
        tR *= p.offsetR;
        const float minSec = (p.freeTime && (! importedStereo || p.hq) ? 8.0f : 3.0f) / sr;
        const float fTarget[2] = { 1.0f / std::clamp (tL, minSec, 4.0f), 1.0f / std::clamp (tR, minSec, 4.0f) };
        if (!primed)
        {
            fLast[0] = fTarget[0];
            fLast[1] = fTarget[1];
            primed = true;
        }
        // what depends on the sample rate and the filter settings only is made again when they changed (the exact bits): the glide (a power) and the coefficients of the two loop filters (4 exp2
        // and 4 exp; both sides have the same coefficients: designed once)
        if (!glideValid || !sameBits (sr, glideSr))
        {
            glide = 1.0f - std::pow (0.5f, 1.0f / (0.02f * sr)); // half life of 20 ms: a change of the time bends the echoes like a tape
            glideSr = sr;
            glideValid = true;
        }
        if (!bandValid || !sameBits (p.cutoff, bandCutoff) || !sameBits (p.bandwidth, bandWidth) || !sameBits (sr, bandSr))
        {
            designLoopBand (band[0], p.cutoff, p.bandwidth);
            band[1].copyCoefficients (band[0]);
            bandCutoff = p.cutoff;
            bandWidth = p.bandwidth;
            bandSr = sr;
            bandValid = true;
        }
        const float fb = std::clamp (p.feedback, -1.0f, 1.0f);
        // Classic Normal mode scales the longer lane's feedback to match the shorter lane's decay rate per second; classic Ping-Pong does the same for its loop when the left time is the longer one (source: the echo
        // step of a click at Feedback 20 / 60 is -14.81 / -4.92 dB per loop with the left time 1.0039 and the right 0.96875, and -14.30 / -4.76 dB with the times swapped or equal, which is the Normal law F^(tL / tR)).
        const float fbExpL = ((p.style == 1 || p.style == 2) && tL > tR && tR > 0.0f) ? (tL / tR) : 1.0f;
        const float fbExpR = (p.style == 1 && tR > tL && tL > 0.0f) ? (tR / tL) : 1.0f;
        const auto scaleFb = [] (float f, float exp) noexcept {
            if (exp == 1.0f) return f;
            const float a = std::abs (f);
            return a > 0.0f ? std::copysign (std::pow (a, exp), f) : 0.0f;
        };
        const float fbLStatic = scaleFb (fb, fbExpL), fbRStatic = scaleFb (fb, fbExpR);
        // Reads precede the write. First tap leads nominal time by two samples in HQ and by one otherwise.
        // Feedback in Normal and Ping-Pong modes returns one sample after the audible tap.
        const int readOffset = p.hq ? 3 : 2;
        const float minimumRead = importedStereo ? (p.hq ? 5.0f : 1.0f) : 3.0f;
        const float glideNow = glide; // (a member: copied, the stores to l and r may alias it as far as the compiler knows)
        for (int i = 0; i < n; ++i)
        {
            float rd[2];
            for (int c = 0; c < 2; ++c)
            {
                fLast[c] += (fTarget[c] - fLast[c]) * glideNow;
                // the read position, its split and the Lagrange weights are functions of fLast alone: once the glide has settled (the float no longer changes) they are the same as the
                // sample before, so they are kept (the quotient sr / fLast, the clamp, the truncation and the weights are not redone)
                TapCache& k = tapCache[c];
                uint32_t bits;
                std::memcpy (&bits, &fLast[c], sizeof bits);
                if (!k.valid || bits != k.fBits || k.offset != readOffset)
                {
                    k.fBits = bits;
                    k.offset = readOffset;
                    k.valid = true;
                    k.period = std::clamp (sr / fLast[c] - static_cast<float> (readOffset), minimumRead, 4.0f * sr);
                    k.cubic = DelayLine::cubicTap (k.period);
                    k.lagValid = false;
                }
                if (p.hq)
                {
                    if (!k.lagValid || k.lagDivision != divisionWeights)
                    {
                        k.lag = DelayLine::lagrange8Tap (k.period, divisionWeights);
                        k.lagDivision = divisionWeights;
                        k.lagValid = true;
                    }
                    rd[c] = line[c].readLagrange8At (k.lag);
                }
                else
                    rd[c] = line[c].readCubicAt (k.cubic);
            }
            const float xl = l[i], xr = r[i];
            const float fbNow = rampFb ? fbRamp.at (t0, i, invP) : fb;
            const float dryG = rampMix ? mixDryRamp.at (t0, i, invP) : mg.dry;
            const float wetG = rampMix ? mixWetRamp.at (t0, i, invP) : mg.wet;
            float wl = 0.0f, wr = 0.0f, outL = 0.0f, outR = 0.0f;
            const auto prior = previousRead;
            previousRead = { rd[0], rd[1] };
            switch (p.style)
            {
                case 4: // tap -> delay: the left side is a tap of the mono input, the right side is a delay fed by the tap and by itself
                {
                    const float mono = 0.70710678f * (xl + xr);
                    wl = mono;
                    wr = loopLimit (rd[0] + fbNow * rd[1]);
                    outL = outR = rd[0] + rd[1];
                    line[0].push (band[0].process (wl));
                    line[1].push (band[1].process (wr));
                    l[i] = xl * dryG + outL * wetG;
                    r[i] = xr * dryG + outR * wetG;
                    continue;
                }
                case 2: // ping pong: classic mode mono-sums input (0.5*(L+R)) -> L -> R with feedback on R->L only
                    wl = loopLimit (0.5f * (xl + xr) + (rampFb ? scaleFb (fbNow, fbExpL) : fbLStatic) * prior[1]);
                    line[0].push (band[0].process (wl));
                    line[1].push (loopLimit (rd[0]));
                    break;
                case 3: // mid ping pong; classic Tap->Delay series chains mono sum through tL into feedback loop tR and outputs tR only
                    wl = loopLimit (xl + xr);
                    wr = loopLimit (rd[0] + fbNow * rd[1]);
                    outL = outR = rd[1];
                    line[0].push (wl);
                    line[1].push (band[1].process (wr));
                    l[i] = xl * dryG + outL * wetG;
                    r[i] = xr * dryG + outR * wetG;
                    continue;
                default: // mono, stereo
                {
                    const float fbL = rampFb ? scaleFb (fbNow, fbExpL) : fbLStatic;
                    const float fbR = rampFb ? scaleFb (fbNow, fbExpR) : fbRStatic;
                    wl = loopLimit (xl + fbL * (importedStereo ? prior[0] : rd[0]));
                    wr = loopLimit (xr + fbR * (importedStereo ? prior[1] : rd[1]));
                    line[0].push (band[0].process (wl));
                    line[1].push (band[1].process (wr));
                    break;
                }
            }
            l[i] = xl * dryG + rd[0] * wetG;
            r[i] = xr * dryG + rd[1] * wetG;
        }
    }

private:
    /** The read position of one side for the fLast it was made for (bits), so a settled glide costs nothing per sample. */
    struct TapCache
    {
        uint32_t fBits = 0;
        int offset = 0;
        bool valid = false, lagValid = false, lagDivision = false;
        float period = 0.0f;
        DelayLine::CubicTap cubic;
        DelayLine::Lagrange8Tap lag;
    };
    Params p;
    double sampleRate = 48000.0;
    std::array<DelayLine, 2> line;
    Biquad band[2];
    std::array<float, 2> previousRead {};
    float fLast[2] = {};
    bool primed = false;
    TapCache tapCache[2];
    float glide = 0.0f, glideSr = 0.0f, bandCutoff = 0.0f, bandWidth = 0.0f, bandSr = 0.0f;
    bool glideValid = false, bandValid = false;
    ControlRamp mixDryRamp, mixWetRamp, fbRamp;
    static bool sameBits (float a, float b) noexcept { return std::memcmp (&a, &b, 4) == 0; }

public:
    /** Tests only: the 8 point Lagrange weights in the division form of the first version (bit identical to it), not the products (rounding level, CPU review item 3). */
    bool divisionWeights = false;
};

class Chorus
{
public:
    bool fast = false; // tier low: tanh, sin, exp, exp2 and pow by the cheaper forms of dsp/fastmath.h
    bool scalarLoops = false; // measurements (setSavingsOff, kSavingVectorFilters): the LFO refresh of the taps one by one also where the four lane form exists
    int rackAwakeSamples = 0; // the imported rack clock (FxModule::rackAwakeSamples): the sweep also runs for this many samples of the block, set by the module before every block
    struct Params { float mix = 0.5f, rate = 0.4f, depth = 0.5f, feedback = 0.4f, delay1 = 0.002f, delay2 = 0.008f, cutoff = 1000.0f; bool highpass = false; bool withSong = false; }; // highpass: the input filter passes what is above the cutoff; withSong: a sweep in note values runs with the song, not from the first sound
    /** Imported sweep extent per unit of depth (seconds): the two taps sweep over 0.07708 s at depth 1, the slope per tap is 2 * extent * Rate Hz = 4.8177 ms/s per knob unit and Hz. */
    static constexpr float kClassicSweepPerDepth = 0.07708f;
    static constexpr float kMaxDepth = 0.8125f; // knob 26
    /** The imported sweep advances only while the unit is awake (the source LFO pauses on silence): the input or one of the taps is above `kRackRestLevel` (within `kRackHoldSec` after the
     *  last sample above it), or the rack is awake behind this unit (rackAwakeSamples). The level is `kRackRestLevel` from the depth `kClassicIdleDepthHigh` up and `kClassicIdleLevelLow` up to `kClassicIdleDepthLow`, linear between,
     *  fitted without a mechanism: at the depth fraction 0.1875 (knob 6, Feedback 3 .. 60 percent, click pairs) the tap delays follow the source up to 4.8e-7 and the error grows from 5.5e-7 on; at 0.479 (the
     *  h-pad Chorus, click pairs over gaps of 0.2 .. 8 s) from 7.0e-7 to 5e-6; at 0.8125 (the ladder Chorus, identical input stages of the takes with a lead-in note and 3 s of silence) from 6.5e-7 to 8e-7. */
    static constexpr float kClassicIdleLevelLow = 4.77e-7f;
    static constexpr float kClassicIdleDepthLow = 0.1875f, kClassicIdleDepthHigh = 0.4787f;
    /** The hold after the end of the first burst of signal after a fresh state is this much shorter: the sweep position of every later click then matches the source, a continuous series is unchanged. */
    static constexpr float kClassicFirstBurstTrimSec = 0.029f;
    /** The delays follow the sweep with this time constant (the same as in the Flanger, m-1268). */
    static constexpr float kSweepFollowSec = 0.0235f;
    /** Base delay added to both taps, in seconds: the tap centroids of the source sit 0.255 ms above the Delay knob value on both taps. */
    static constexpr float kClassicTapBaseSec = 0.000114f;
    void prepare (double sr)
    {
        sampleRate = sr;
        int size = 16; // the length of a delay line: a power of two (the same rule as DelayLine::prepare)
        while (size < static_cast<int> (sr * 0.085) + 4)
            size <<= 1;
        lineSize = size;
        lineMask = size - 1;
        store.assign (static_cast<size_t> (4) * static_cast<size_t> (size), 0.0f);
        classicCutoff = -1.0f;
        reset();
    }
    void reset() noexcept
    {
        std::fill (store.begin(), store.end(), 0.0f);
        linePos = 0;
        idleHold = 0;
        firstBurst = false;
        swepts = false;
        std::fill (std::begin (swept), std::end (swept), 0.0f);   // else the first sample is old + (new - old), which is not new to the last bit
        for (auto& f : classicFilter) f.reset();
        classicStarted = false;
        phase = 0.0f;
        mixDryRamp.reset();
        mixWetRamp.reset();
        fbRamp.reset();
        depthRamp.reset();
        d1Ramp.reset();
        d2Ramp.reset();
    }
    void idle (int) noexcept
    {
    }
    void set (const Params& np) noexcept
    {
        p = np;
        // The native controls cover 1..20 ms; imported delays span 0..20 ms. Depth clamps at knob 26.0 (p.depth = 0.8125).
        p.delay1 = std::max (0.0f, (p.delay1 - 0.001f) / 0.95f);
        p.delay2 = std::max (0.0f, (p.delay2 - 0.001f) / 0.95f);
        classicRate = p.rate;   // the sweep runs at the Rate knob in Hz; its slope per tap is 2 * extent * rate
        if (p.cutoff != classicCutoff || p.highpass != classicHighpass)
        {
            classicCutoff = p.cutoff;
            classicHighpass = p.highpass;
            designInput (classicFilter[0], p.cutoff, p.highpass, sampleRate);
            classicFilter[1].copyCoefficients (classicFilter[0]);
        }
        const MixGains mg (p.mix);
        mixDryRamp.set (mg.dry);
        mixWetRamp.set (mg.wet);
        fbRamp.set (std::clamp (p.feedback, -0.95f, 0.95f));
        depthRamp.set (p.depth);
        d1Ramp.set (p.delay1);
        d2Ramp.set (p.delay2);
    }
    void setPhase (float ph) noexcept { phase = ph - ffloor (ph); }
    /** The input filter: a two-pole low pass or high pass with the same poles, fitted to isolated wet responses (five cutoffs; the high pass 357 .. 8000 Hz). */
    static void designInput (Biquad& filter, float cutoff, bool highpass, double sr) noexcept
    {
        const float f = cutoff / static_cast<float> (sr);
        const float correction = 0.85f + 0.95f * f * f;
        filter.design (highpass ? Biquad::highpass : Biquad::lowpass, cutoff * correction, 1.4f - 0.33f * f, 0.0f, sr);
    }
    /** `voices` pairs of two delay lines (A with delay 1, B with delay 2), each with a left and a right side. */
    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        processClassic (l, r, n, t0, period);
    }


private:
    /** The cubic (Catmull-Rom) read of four taps, `d` samples back from the newest sample (the arithmetic of DelayLine::readCubic, lane by lane). */
    void readGroup (int k0, const float* d, float* out) const noexcept
    {
        int idx[4][4];
        float t[4];
        for (int j = 0; j < 4; ++j)
        {
            const float dd = std::max (d[j], 1.0f);
            const int i = static_cast<int> (dd);
            t[j] = dd - static_cast<float> (i);
            idx[j][0] = (linePos - i + 1) & lineMask;
            idx[j][1] = (linePos - i) & lineMask;
            idx[j][2] = (linePos - i - 1) & lineMask;
            idx[j][3] = (linePos - i - 2) & lineMask;
        }
#if SB_NEON
        float32x4_t y0 = vdupq_n_f32 (0.0f), y1 = y0, y2 = y0, y3 = y0;
        const float* b0 = store.data() + static_cast<size_t> (k0) * lineSize;
        const size_t ls = static_cast<size_t> (lineSize);
        y0 = vld1q_lane_f32 (b0 + idx[0][0], y0, 0);
        y0 = vld1q_lane_f32 (b0 + ls + idx[1][0], y0, 1);
        y0 = vld1q_lane_f32 (b0 + 2 * ls + idx[2][0], y0, 2);
        y0 = vld1q_lane_f32 (b0 + 3 * ls + idx[3][0], y0, 3);
        y1 = vld1q_lane_f32 (b0 + idx[0][1], y1, 0);
        y1 = vld1q_lane_f32 (b0 + ls + idx[1][1], y1, 1);
        y1 = vld1q_lane_f32 (b0 + 2 * ls + idx[2][1], y1, 2);
        y1 = vld1q_lane_f32 (b0 + 3 * ls + idx[3][1], y1, 3);
        y2 = vld1q_lane_f32 (b0 + idx[0][2], y2, 0);
        y2 = vld1q_lane_f32 (b0 + ls + idx[1][2], y2, 1);
        y2 = vld1q_lane_f32 (b0 + 2 * ls + idx[2][2], y2, 2);
        y2 = vld1q_lane_f32 (b0 + 3 * ls + idx[3][2], y2, 3);
        y3 = vld1q_lane_f32 (b0 + idx[0][3], y3, 0);
        y3 = vld1q_lane_f32 (b0 + ls + idx[1][3], y3, 1);
        y3 = vld1q_lane_f32 (b0 + 2 * ls + idx[2][3], y3, 2);
        y3 = vld1q_lane_f32 (b0 + 3 * ls + idx[3][3], y3, 3);
        const float32x4_t tv = vld1q_f32 (t), half = vdupq_n_f32 (0.5f);
        const float32x4_t c1 = vmulq_f32 (half, vsubq_f32 (y2, y0));
        float32x4_t c2 = neon::msub (y0, vdupq_n_f32 (2.5f), y1);
        c2 = neon::madd (c2, vdupq_n_f32 (2.0f), y2);
        c2 = neon::msub (c2, half, y3);
        const float32x4_t c3 = neon::madd (vmulq_f32 (half, vsubq_f32 (y3, y0)), vdupq_n_f32 (1.5f), vsubq_f32 (y1, y2));
        vst1q_f32 (out, neon::madd (y1, neon::madd (c1, neon::madd (c2, c3, tv), tv), tv));
#else
        for (int j = 0; j < 4; ++j)
        {
            const float* b = store.data() + static_cast<size_t> (k0 + j) * lineSize;
            const float y0 = b[idx[j][0]], y1 = b[idx[j][1]], y2 = b[idx[j][2]], y3 = b[idx[j][3]];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            out[j] = ((c3 * t[j] + c2) * t[j] + c1) * t[j] + y1;
        }
#endif
    }
    void pushGroup (int k0, const float* x) noexcept
    {
        const int at = (linePos + 1) & lineMask;
        for (int j = 0; j < 4; ++j)
            store[static_cast<size_t> (k0 + j) * lineSize + static_cast<size_t> (at)] = x[j];
    }

    // Two opposite triangular tap sweeps, a quarter cycle apart in stereo.
    void processClassic (float* l, float* r, int n, int t0, int period) noexcept
    {
        const float sr = static_cast<float> (sampleRate);
        const float inc = classicRate / sr, follow = 1.0f - std::exp (-1.0f / (kSweepFollowSec * sr));
        const float inv = 1.0f / static_cast<float> (std::max (period, 1));
        const float idleLevel = kClassicIdleLevelLow + (kRackRestLevel - kClassicIdleLevelLow) * std::min (std::max ((p.depth - kClassicIdleDepthLow) * (1.0f / (kClassicIdleDepthHigh - kClassicIdleDepthLow)), 0.0f), 1.0f);
        const auto value = [&] (const ControlRamp& ramp, int i) { return ramp.active (period) ? ramp.at (t0, i, inv) : ramp.cur; };
        classicStarted = classicStarted || p.withSong;
        for (int i = 0; i < n; ++i)
        {
            if (!classicStarted)
            {
                if (l[i] == 0.0f && r[i] == 0.0f) continue;
                classicStarted = true;
                firstBurst = true;
            }
            const float extent = std::min (value (depthRamp, i), kMaxDepth) * kClassicSweepPerDepth;
            const float d1 = value (d1Ramp, i), d2 = value (d2Ramp, i);
            float delays[4];
            for (int c = 0; c < 2; ++c)
            {
                float ph = phase + 0.25f * c;
                ph -= ffloor (ph);
                const float tri = 1.0f - std::fabs (2.0f * ph - 1.0f);
                const float limit = static_cast<float> (lineSize - 3);
                delays[c] = std::min (limit, (kClassicTapBaseSec + d1 + extent * tri) * sr - 1.0f);
                delays[2 + c] = std::min (limit, (kClassicTapBaseSec + d2 + extent * (1.0f - tri)) * sr - 1.0f);
            }
            for (int j = 0; j < 4; ++j)
                delays[j] = swept[j] += swepts ? (idleHold > 0 || i < rackAwakeSamples || p.withSong ? follow : 0.0f) * (delays[j] - swept[j]) : delays[j] - swept[j];   // it rests with the sweep
            swepts = true;
            float taps[4], writes[4];
            readGroup (0, delays, taps);
            if (std::max (std::fabs (l[i]), std::fabs (r[i])) > idleLevel || std::max (std::max (std::fabs (taps[0]), std::fabs (taps[1])), std::max (std::fabs (taps[2]), std::fabs (taps[3]))) > idleLevel)
                idleHold = static_cast<int> ((kRackHoldSec - (firstBurst ? kClassicFirstBurstTrimSec : 0.0f)) * sr);
            const bool active = idleHold > 0 || i < rackAwakeSamples;
            if (! active) firstBurst = false;
            if (idleHold > 0) --idleHold;
            const float fb = value (fbRamp, i);
            // the band limit acts on the input only: the recirculated echoes are not filtered again (the loop gain of the source is the feedback knob, flat from 40 Hz to 9 kHz)
            const float filtered[2] = { classicFilter[0].process (l[i]), classicFilter[1].process (r[i]) };
            for (int j = 0; j < 4; ++j)
                writes[j] = loopLimit (filtered[j & 1] + fb * taps[j]);
            pushGroup (0, writes);
            linePos = (linePos + 1) & lineMask;
            const float dry = value (mixDryRamp, i), wet = 0.5f * value (mixWetRamp, i);
            l[i] = dry * l[i] + wet * (taps[0] + taps[2]);
            r[i] = dry * r[i] + wet * (taps[1] + taps[3]);
            if (active)
            {
                phase += inc;
                phase -= ffloor (phase);
            }
        }
    }

    Biquad classicFilter[2];
    float classicCutoff = -1.0f, classicRate = 0.0f;
    bool classicHighpass = false;
    int idleHold = 0;
    bool firstBurst = false;
    bool classicStarted = false, swepts = false;
    float swept[4] = {};   // the followed delays (samples)
    Params p;
    double sampleRate = 48000.0;
    std::vector<float> store;         // the delay lines of the 4 taps, one after the other (all with the same length and the same write position)
    ControlRamp mixDryRamp, mixWetRamp, fbRamp, depthRamp, d1Ramp, d2Ramp;
    static bool sameBits (float a, float b) noexcept { return std::memcmp (&a, &b, 4) == 0; }
    int lineSize = 16, lineMask = 15, linePos = 0;
    float phase = 0.0f;
};

/** The flanger (the intended design): a stereo feedback delay whose time follows a triangle LFO around the note `center`. */
class Flanger
{
public:
    struct Params { float mix = 0.5f, feedback = 0.5f, rate = 0.25f, depth = 0.5f, phaseOffset = 120.0f / 360.0f; bool withSong = false; }; // withSong: see Chorus::Params
    void prepare (double sr)
    {
        sampleRate = sr;
        for (auto& d : line)
            d.prepare (static_cast<int> (sr * 0.105));
        designInput();
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : line) d.reset();
        for (auto& c : inputZ) c[0] = c[1] = 0.0f;
        classicStarted = swept = false;
        phase = 0.0f;
        mixDryRamp.reset();
        mixWetRamp.reset();
        fbRamp.reset();
        depthRamp.reset();
    }
    void idle (int) noexcept
    {
        // the sweep stands still while the unit sleeps (processClassic)
    }
    void set (const Params& np) noexcept
    {
        p = np;
        if (!mixValid || std::memcmp (&p.mix, &mixKey, 4) != 0)
            updateMixGains();
        mixDryRamp.set (dryGain);
        mixWetRamp.set (wetGain);
        fbRamp.set (clamp01 (p.feedback));
        depthRamp.set (p.depth);
    }
    void setPhase (float ph) noexcept { phase = ph - ffloor (ph); }
    static float triangle (float frac) noexcept { return 1.0f - std::fabs (2.0f * frac - 1.0f); }
    static float sweepSeconds (float depth, float lfo) noexcept { return 0.000120f + 0.00350f * depth * lfo; }
    static void mixGains (float mix, float& dry, float& wet) noexcept
    {
        static constexpr float kDryTable[21] = {
            1.0000f, 0.9977f, 0.9907f, 0.9791f, 0.9627f, 0.9415f, 0.9153f,
            0.8841f, 0.8477f, 0.8060f, 0.7589f, 0.7064f, 0.6484f, 0.5849f,
            0.5160f, 0.4418f, 0.3624f, 0.2782f, 0.1894f, 0.0965f, 0.0000f
        };
        const float m = clamp01 (mix);
        const float pos = m * 20.0f;
        const int idx = std::min (static_cast<int> (pos), 19);
        const float frac = pos - static_cast<float> (idx);
        const float dOut = kDryTable[idx] + (kDryTable[idx + 1] - kDryTable[idx]) * frac;
        const float wOut = 1.0f - std::cos (0.5f * kPif * m);
        wet = 0.50f * wOut;
        dry = dOut + 0.75f * wOut;
    }
    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        const float sr = static_cast<float> (sampleRate);
        const float inc = p.rate / sr;
        const float f = clamp01 (p.feedback);
        if (!mixValid || std::memcmp (&p.mix, &mixKey, 4) != 0)
            updateMixGains();
        const bool rampMix = mixDryRamp.active (period) || mixWetRamp.active (period);
        const bool rampFb = fbRamp.active (period);
        const bool rampDepth = depthRamp.active (period);
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        const float wetG = wetGain, dryG = dryGain;
        const float phaseOff = p.phaseOffset, depth = p.depth;
        const float maxPeriod = 0.1f * sr;
        const float follow = 1.0f - std::exp (-1.0f / (kSweepFollowSec * sr));
        float* io[2] = { l, r };
        classicStarted = classicStarted || p.withSong;
        for (int i = 0; i < n; ++i)
        {
            if (!classicStarted)
            {
                if (l[i] == 0.0f && r[i] == 0.0f) continue;
                classicStarted = true;
            }
            const float fNow = rampFb ? fbRamp.at (t0, i, invP) : f;
            const float depthNow = rampDepth ? depthRamp.at (t0, i, invP) : depth;
            const float dryNow = rampMix ? mixDryRamp.at (t0, i, invP) : dryG;
            const float wetNow = rampMix ? mixWetRamp.at (t0, i, invP) : wetG;
            for (int c = 0; c < 2; ++c)
            {
                const float ph = (p.rate > 0.0f ? phase : depthNow) + (c == 1 ? phaseOff : 0.0f);   // at a rate of 0 the depth knob is the position of the sweep
                const float phFrac = ph - ffloor (ph);
                const float classicLfo = triangle (phFrac);
                const float delay = sweepSeconds (depthNow, classicLfo);
                if (!swept) sweep[c] = delay;
                sweep[c] += follow * (delay - sweep[c]);
                const float rdPeriod = std::clamp (sweep[c] * sr - 1.0f, 2.0f, maxPeriod);   // read in front of the push, which is one sample more
                const float rd = line[c].readCubic (rdPeriod);
                const float in = io[c][i];
                line[c].push (loopLimit (bandLimit (c, in) + fNow * rd));
                io[c][i] = dryNow * in + wetNow * rd;
            }
            swept = true;
            phase += inc;
            phase -= ffloor (phase);
        }
    }

private:
    static constexpr float kSweepFollowSec = 0.0235f;   // the delay follows the sweep with this time constant: a slow sweep comes this much later, a fast one is rounder (m-1268)
    /** The band limit of the wet path, on the input only (the echoes in the loop are not filtered again): two poles at 8.52 kHz with a decay of 4.6 kHz and a fitted zero side,
        a small bump at 6 kHz and -20 dB at 21 kHz. Measured at 44.1 and 48 kHz (m-1263). */
    void designInput() noexcept
    {
        static constexpr float k44[3] = { 0.30061f, 0.49210f, 0.12621f }, k48[3] = { 0.24021f, 0.48899f, 0.08516f };
        const float radius = std::exp (-kTwoPi * 4600.0f / static_cast<float> (sampleRate));
        a1 = -2.0f * radius * std::cos (kTwoPi * 8520.0f / static_cast<float> (sampleRate));
        a2 = radius * radius;
        const float w = std::clamp ((static_cast<float> (sampleRate) - 44100.0f) / 3900.0f, 0.0f, 1.0f);
        float sum = 0.0f;
        for (int k = 0; k < 3; ++k)
            sum += b[k] = k44[k] + (k48[k] - k44[k]) * w;
        for (float& v : b)
            v *= (1.0f + a1 + a2) / sum;
    }
    float bandLimit (int c, float x) noexcept
    {
        const float y = b[0] * x + inputZ[c][0];
        inputZ[c][0] = b[1] * x - a1 * y + inputZ[c][1];
        inputZ[c][1] = flushDenormal (b[2] * x - a2 * y);
        return y;
    }
    void updateMixGains () noexcept
    {
        mixGains (p.mix, dryGain, wetGain);
        mixKey = p.mix;
        mixValid = true;
    }

    Params p;
    double sampleRate = 48000.0;
    std::array<DelayLine, 2> line;
    float b[3] = {}, a1 = 0.0f, a2 = 0.0f, inputZ[2][2] = {};
    float phase = 0.0f;
    float mixKey = 0.0f, wetGain = 0.0f, dryGain = 1.0f; // sin and cos of the mix law for the mix they were made for (the exact bits)
    bool mixValid = false;
    bool classicStarted = false, swept = false;
    float sweep[2] = {};   // the followed delay (seconds)
    ControlRamp mixDryRamp, mixWetRamp, fbRamp, depthRamp;
};

class Phaser
{
public:
    bool fast = false; // tier low: tanh, sin, exp, exp2 and pow by the cheaper forms of dsp/fastmath.h
    int rackAwakeSamples = 0; // as Chorus::rackAwakeSamples
    struct Params { float mix = 0.5f, feedback = 0.5f, rate = 0.12f, depth = 0.5f, centerHz = 600.0f, phaseOffset = 0.5f, spread = 0.5f; int poles = 4; bool withSong = false; };   // classic: the pole count (1 .. kPhaserMaxPoles) and the Depth 2 knob (0 .. 1) of the source phaser
    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset() noexcept
    {
        for (auto& c : classicZ) for (auto& x : c) x = 0.0f;
        classicPhase = 0.0;
        classicRefresh = true;
        started = false;
        idleHold = 0;
        fb[0] = fb[1] = 0.0f;
        mixRamp.reset();
        fbkRamp.reset();
        depthRamp.reset();
    }
    /** The module is skipped on silence (FxChain, tier low): the LFO rests there. */
    void idle (int) noexcept
    {
    }
    void set (const Params& np) noexcept
    {
        if (np.poles != p.poles || np.spread != p.spread)
            classicRefresh = true;
        p = np;
        mixRamp.set (p.mix);
        fbkRamp.set (clamp01 (p.feedback));
        depthRamp.set (p.depth);
    }
    void setPhase (float ph) noexcept
    {
        classicPhase = ph - ffloor (ph);
        classicRefresh = true;
    }
    /** The phaser: 1 .. 18 poles of all-pass pairs in a one-sample feedback loop, a triangle LFO on the stage cutoffs, the right channel offset by the phase offset.
        The LFO starts at the first sound and, as the Chorus sweep, advances only while the input or the chain is above kRackRestLevel (within kRackHoldSec) or the rack behind is awake. */
    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        processClassic (l, r, n, t0, period);
    }
    static float classicWet (float mix) noexcept
    {
        const float s = std::sin (static_cast<float> (kTwoPi * 0.125) * mix);
        return 2.0f * s * s;
    }
    /** The full-wet signal includes 0.75 of the dry input. */
    static float directGain (float wet) noexcept { return 1.0f - 0.25f * wet * wet; }
    static float loopGain (float feedback) noexcept { return 0.99f * feedback; }
    /** The stage integrator gain at the bottom of the sweep: a little under proportional to the centre (fitted at 16 centres, 40 Hz .. 11 kHz, within 0.04 %), at most pi / 4
        (from about 11.4 kHz up at 48 kHz). The sweep multiplies it past that limit. */
    static float baseGain (float centerHz, double sr) noexcept
    {
        const float center = std::clamp (centerHz, 20.0f, static_cast<float> (0.45 * sr));
        const float high = center * (1.0f / 8000.0f);
        const float perHz = 1.2155f * std::pow (center * (1.0f / 600.0f), -0.01727f) / (1.0f + 0.03852f * high * high);
        return std::min (static_cast<float> ((kTwoPi * 0.5) / sr) * center * perHz, static_cast<float> (kTwoPi * 0.125));
    }
    static float sweepSpan (float depth) noexcept { return 25.1f * depth * depth * depth; }
    static float stageGain (float g, float depth2, float spread) noexcept { return g * kPhaserStageScale * std::max (1.0f + depth2 * spread, 0.01f); }

private:
    // The imported response is the chain of 2 N dispersive all-pass sections (N = the pole count, default 4) in a one-sample feedback loop; section j sits at s0 (1 + Depth 2 K_j) (fx_phaser_spread.h).
    void processClassic (float* l, float* r, int n, int t0, int period) noexcept
    {
        const int sections = 2 * std::clamp (p.poles, 1, kPhaserMaxPoles);
        const float* const spread = kPhaserSpread[sections / 2 - 1];
        const float depth2 = clamp01 (p.spread);
        const double inc = static_cast<double> (p.rate) / sampleRate;
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        const bool slewMix = mixRamp.active (period), slewFeedback = fbkRamp.active (period), slewDepth = depthRamp.active (period);
        // The modulation scales the stage integrator gains, including when a sweep
        // reaches gains above unity. The center control sets the unmodulated gain.
        const float base = baseGain (p.centerHz, sampleRate);
        const float storedWet = classicWet (p.mix);
        float* output[] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            if (((t0 + i) & 7) == 0 || classicRefresh)
            {
                const float depth = clamp01 (slewDepth ? depthRamp.at (t0, i, invP) : p.depth);
                const float span = sweepSpan (depth);
                for (int c = 0; c < 2; ++c)
                {
                    const float ph = static_cast<float> (classicPhase) + c * p.phaseOffset;
                    const float triangle = 1.0f - std::fabs (2.0f * (ph - ffloor (ph)) - 1.0f);
                    const float g = base * (1.0f + span * triangle);
                    for (int j = 0; j < sections; ++j)
                    {
                        const float stage = stageGain (g, depth2, spread[j]);
                        classicCoeff[c][j] = stage / (1.0f + stage);
                        classicZ[c][j] = flushDenormal (classicZ[c][j]);
                    }
                }
                classicRefresh = false;
            }
            const float wet = slewMix ? classicWet (mixRamp.at (t0, i, invP)) : storedWet;
            const float direct = directGain (wet);
            const float feedback = loopGain (slewFeedback ? fbkRamp.at (t0, i, invP) : clamp01 (p.feedback));
            float level = std::max (std::fabs (output[0][i]), std::fabs (output[1][i]));
            started = started || level != 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                const float dry = output[c][i];
                float ap = dry + fb[c];
                for (int j = 0; j < sections; ++j)
                {
                    const float v = (ap - classicZ[c][j]) * classicCoeff[c][j];
                    const float low = v + classicZ[c][j];
                    classicZ[c][j] = low + v;
                    ap -= 2.0f * low;
                }
                fb[c] = flushDenormal (feedback * ap);
                output[c][i] = direct * dry + 0.5f * wet * ap;
                level = std::max (level, std::fabs (ap));
            }
            if (level > kRackRestLevel)
                idleHold = static_cast<int> (kRackHoldSec * static_cast<float> (sampleRate));
            const bool active = p.withSong || (started && (idleHold > 0 || i < rackAwakeSamples));
            if (idleHold > 0)
                --idleHold;
            if (! active)
                continue;
            classicPhase += inc;
            if (classicPhase >= 1.0)
                classicPhase -= 1.0;
        }
    }

    double classicPhase = 0.0;
    float classicCoeff[2][2 * kPhaserMaxPoles] = {};
    float classicZ[2][2 * kPhaserMaxPoles] = {};
    bool classicRefresh = true;
    bool started = false;
    int idleHold = 0;
    Params p;
    double sampleRate = 48000.0;
    float fb[2] = {};
    ControlRamp mixRamp, fbkRamp, depthRamp;
};

/** A high pass biquad with double precision coefficients and state: the classic Utility high pass reaches down to 1 Hz, where the float coefficients of Biquad (and its 10 Hz floor)
    put the poles on the wrong radius. */
struct BiquadD
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() noexcept { z1 = z2 = 0.0; }
    void copyCoefficients (const BiquadD& o) noexcept { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    void designHighpass (double hz, double q, double sr) noexcept
    {
        const double w0 = 6.283185307179586 * std::clamp (hz, 0.1, sr * 0.45) / sr;
        const double cs = std::cos (w0), alpha = std::sin (w0) / (2.0 * std::max (q, 0.05));
        const double na0 = 1.0 + alpha;
        b0 = (1.0 + cs) * 0.5 / na0;
        b1 = -(1.0 + cs) / na0;
        b2 = b0;
        a1 = -2.0 * cs / na0;
        a2 = (1.0 - alpha) / na0;
    }
    float process (float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        if (std::fabs (z1) < 1.0e-30) z1 = 0.0;
        if (std::fabs (z2) < 1.0e-30) z2 = 0.0;
        return static_cast<float> (y);
    }
};

/** Classic Utility signal path: 24 dB/oct Butterworth HPF, 12 dB/oct
    Butterworth LPF, LR4 mono bass crossover, pre-Width Balance, Polarity, and 0..500% Width. */
class ClassicUtility
{
public:
    struct Params
    {
        bool invertL = false, invertR = false;
        bool hpfEnabled = false, lpfEnabled = false, monoBassEnabled = false;
        float hpfFreq = 20.0f, lpfFreq = 20000.0f, monoBassFreq = 120.0f;
        float width = 1.0f, pan = 0.0f, mix = 1.0f;
    };
    static constexpr float kButterQ = 0.70710678f;

    void prepare (double sr)
    {
        sampleRate = sr > 8000.0 ? sr : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            hpf[c][0].reset(); hpf[c][1].reset();
            lpf[c].reset();
        }
        mbHp[0].reset(); mbHp[1].reset();
        lastHpf = lastLpf = lastMb = -1.0f;
        primed = false;
    }

    void set (const Params& np) noexcept
    {
        p = np;
        if (!primed)
        {
            curWidth = std::clamp (p.width, 0.0f, 5.0f);
            curPan = std::clamp (p.pan, -1.0f, 1.0f);
            curMix = clamp01 (p.mix);
            primed = true;
        }
        if (p.hpfEnabled && p.hpfFreq != lastHpf)
        {
            lastHpf = p.hpfFreq;
            hpf[0][0].designHighpass (lastHpf, kButterQ, sampleRate);
            hpf[0][1].copyCoefficients (hpf[0][0]);
            hpf[1][0].copyCoefficients (hpf[0][0]);
            hpf[1][1].copyCoefficients (hpf[0][0]);
        }
        if (p.lpfEnabled && p.lpfFreq != lastLpf)
        {
            lastLpf = p.lpfFreq;
            lpf[0].design (Biquad::lowpass, lastLpf, kButterQ, 0.0f, sampleRate);
            lpf[1].copyCoefficients (lpf[0]);
        }
        if (p.monoBassEnabled && p.monoBassFreq != lastMb)
        {
            lastMb = p.monoBassFreq;
            mbHp[0].design (Biquad::highpass, lastMb, kButterQ, 0.0f, sampleRate);
            mbHp[1].copyCoefficients (mbHp[0]);
        }
    }

    void process (float* l, float* r, int n) noexcept
    {
        if (n <= 0) return;
        const float targetW = std::clamp (p.width, 0.0f, 5.0f);
        const float targetP = std::clamp (p.pan, -1.0f, 1.0f);
        const float targetM = clamp01 (p.mix);
        const float invN = 1.0f / static_cast<float> (n);
        const float stepW = (targetW - curWidth) * invN;
        const float stepP = (targetP - curPan) * invN;
        const float stepM = (targetM - curMix) * invN;

        for (int i = 0; i < n; ++i)
        {
            curWidth += stepW;
            curPan += stepP;
            curMix += stepM;
            const float inL = l[i], inR = r[i];
            float sL = inL, sR = inR;

            if (p.hpfEnabled)
            {
                sL = hpf[0][1].process (hpf[0][0].process (sL));
                sR = hpf[1][1].process (hpf[1][0].process (sR));
            }
            if (p.lpfEnabled)
            {
                sL = lpf[0].process (sL);
                sR = lpf[1].process (sR);
            }
            if (p.monoBassEnabled)
            {
                // the source leaves the mid signal alone and high-passes the side signal (a split into low and high band would rotate the phase of the mid around the crossover, 360 degrees)
                const float mid = 0.5f * (sL + sR);
                const float hiSide = mbHp[1].process (mbHp[0].process (0.5f * (sL - sR)));
                sL = mid + hiSide;
                sR = mid - hiSide;
            }
            // Pan/Balance runs before Polarity and Width in the classic Utility path.
            if (curPan < 0.0f)      sR *= 1.0f + curPan;
            else if (curPan > 0.0f) sL *= 1.0f - curPan;
            if (p.invertL) sL = -sL;
            if (p.invertR) sR = -sR;
            if (curWidth != 1.0f)
            {
                const float mid = 0.5f * (sL + sR);
                const float side = 0.5f * (sL - sR) * curWidth;
                sL = mid + side;
                sR = mid - side;
            }
            l[i] = flushDenormal (inL + (sL - inL) * curMix);
            r[i] = flushDenormal (inR + (sR - inR) * curMix);
        }
        curWidth = targetW; curPan = targetP; curMix = targetM;
    }

private:
    Params p;
    double sampleRate = 44100.0;
    BiquadD hpf[2][2];
    Biquad lpf[2], mbHp[2];
    float lastHpf = -1.0f, lastLpf = -1.0f, lastMb = -1.0f;
    float curWidth = 1.0f, curPan = 0.0f, curMix = 1.0f;
    bool primed = false;
};

} // namespace synth
} // namespace synthyboy
