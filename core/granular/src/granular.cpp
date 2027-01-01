// SynthyBoy - core/granular: the granular oscillator DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/granular/granular.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

#if defined(__ARM_NEON) && ! defined(SB_NO_NEON)
 #include <arm_neon.h>
 #include "../../engine/dsp/neon_mla.h"
 #include "../../engine/dsp/neon_cmp.h"
 #define SB_GRAIN_NEON 1
#else
 #define SB_GRAIN_NEON 0
#endif

// No fused multiply-add: -ffp-contract=off comes from synthyboy_apply_cxx_flags (root CMakeLists.txt).

namespace synthyboy
{
namespace granular
{
namespace
{
constexpr int kTableSize = 1024;
constexpr double kPi = 3.14159265358979323846;
constexpr double kTurnsBeforeTheNote = 0.95;
constexpr double kRandomPositionReach = 0.135;   // the share of the file a grain moves by at most (measured: 0.263 s of 2 s, 1.08 s of 8 s)
constexpr double kGaussEnd = 4.0, kSincEnd = 5.1, kExpEnd = 12.0;   // the argument at the end of a table

/** The table a window shape reads at c = 0 .. 1 (makeWindow () says how c follows from the position in the grain and from Window Amount). */
double baseWindow (WindowShape shape, double c) noexcept
{
    switch (shape)
    {
        case WindowShape::hann:           return 0.5 - 0.5 * std::cos (2.0 * kPi * c);
        case WindowShape::welch:          return 1.0 - (2.0 * c - 1.0) * (2.0 * c - 1.0);
        case WindowShape::gaussian:       return std::exp (-kGaussEnd * kGaussEnd * c * c);
        case WindowShape::blackmanHarris: return 0.35875 - 0.48829 * std::cos (2.0 * kPi * c) + 0.14128 * std::cos (4.0 * kPi * c) - 0.01168 * std::cos (6.0 * kPi * c);
        case WindowShape::sinc:           return c < 1.0e-9 ? 1.0 : std::sin (kSincEnd * c) / (kSincEnd * c);
        case WindowShape::tukey:          return 0.5 - 0.5 * std::cos (kPi * c);
        case WindowShape::triangle:       return 1.0 - std::fabs (2.0 * c - 1.0);
        case WindowShape::trapezoid:      return c;
        case WindowShape::expDec:
        case WindowShape::expDecRev:      return std::exp (-kExpEnd * c);
    }
    return 0.0;
}

struct Windows
{
    float table[kNumWindowShapes][kTableSize + 2];
    Windows()
    {
        for (int s = 0; s < kNumWindowShapes; ++s)
            for (int i = 0; i < kTableSize + 2; ++i)
                table[s][i] = static_cast<float> (baseWindow (static_cast<WindowShape> (s), std::min (1.0, static_cast<double> (i) / kTableSize)));
    }
};

const Windows& windows() noexcept
{
    static const Windows w;
    return w;
}

float clamp01 (float v) noexcept { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : (v == v ? v : 0.0f)); }

/** 4 point cubic Hermite read of one channel of a mip level; zero outside the data. */
float hermite (const float* d, int64_t n, double pos) noexcept
{
    const int64_t i = static_cast<int64_t> (std::floor (pos));
    const float t = static_cast<float> (pos - static_cast<double> (i));
    const auto at = [&] (int64_t k) { return k >= 0 && k < n ? d[k] : 0.0f; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

/** One read of the mip level `m` (the reference kernel). */
void readSample (const SampleView& s, double pos, int m, float& l, float& r) noexcept
{
    if (m > 0 && s.mipLevels != nullptr)
    {
        const auto& lvl = s.mipLevels[m];
        const double p = pos / static_cast<double> (1 << m);
        l = hermite (lvl.channels[0], lvl.numFrames, p);
        r = s.numChannels > 1 ? hermite (lvl.channels[1], lvl.numFrames, p) : l;
        return;
    }
    l = hermite (s.channelData[0], s.numFrames, pos);
    r = s.numChannels > 1 ? hermite (s.channelData[1], s.numFrames, pos) : l;
}
// ---- the grain kernel --------------------------------------------------------------------------------------------------------------
// What does not change while a grain plays inside one block is computed once per grain and block (the window's peak and amount, the mip level of the read, the table of the shape);
// the per sample arithmetic is the reference loop's, expression by expression.

/** hermite () with the four taps read directly where they all lie inside the data (the same bits). */
inline float hermiteFast (const float* d, int n, double pos) noexcept
{
    // All four taps lie outside [0, n) when pos < -2 or pos >= n + 1 (also guards static_cast<int> against NaN/overflow UB).
    if (! (pos >= -2.0 && pos < static_cast<double> (n + 1)))
        return 0.0f;
    int i = static_cast<int> (pos); // 32 bit integers: a 64 bit conversion of a double is a library call on 32 bit ARM
    if (static_cast<double> (i) > pos)
        --i; // floor () of a negative position
    const float t = static_cast<float> (pos - static_cast<double> (i));
    float y0, y1, y2, y3;
    if (i >= 1 && i + 2 < n)
    {
        y0 = d[i - 1]; y1 = d[i]; y2 = d[i + 1]; y3 = d[i + 2];
    }
    else
    {
        const auto at = [&] (int k) { return k >= 0 && k < n ? d[k] : 0.0f; };
        y0 = at (i - 1); y1 = at (i); y2 = at (i + 1); y3 = at (i + 2);
    }
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

/** Where a grain reads for one mip level. */
struct GrainRead
{
    const float* ch[2] = { nullptr, nullptr };
    int n = 0;
    double invScale = 1.0;
    bool stereo = false;
    bool scaled = false;
    void set (const SampleView& s, int m) noexcept
    {
        stereo = s.numChannels > 1;
        if (m > 0 && s.mipLevels != nullptr)
        {
            const auto& lvl = s.mipLevels[m];
            ch[0] = lvl.channels[0];
            ch[1] = stereo ? lvl.channels[1] : nullptr;
            n = static_cast<int> (lvl.numFrames);
            invScale = static_cast<double> (1.0f / static_cast<float> (1 << m)); // a power of two: pos * invScale is pos / scale
            scaled = true;
        }
        else
        {
            ch[0] = s.channelData[0];
            ch[1] = stereo ? s.channelData[1] : nullptr;
            n = static_cast<int> (s.numFrames);
            invScale = 1.0;
            scaled = false;
        }
    }
    inline void read (double pos, float& l, float& r) const noexcept
    {
        const double p = scaled ? pos * invScale : pos;
        l = hermiteFast (ch[0], n, p);
        r = stereo ? hermiteFast (ch[1], n, p) : l;
    }
};

/** The mip level of a rate modulated grain at `rate` (frames per output sample, > 0), picked for every sample. A grain without rate modulation has its two levels from sampleosc::mipBlend. */
inline int mipFor (const SampleView& s, double rate) noexcept
{
    if (rate > 1.0 && s.numMipLevels > 1)
        return std::min (s.numMipLevels - 1, static_cast<int> (std::ceil (std::log2 (rate))));
    return 0;
}

enum class LoopXFade { none, beforeWrap, afterWrap };

struct LoopXFadePlan
{
    double lg0 = 0.0, lg1 = 0.0, loopLen = 0.0;
    bool wrap = false;
    bool fwdReflect = false, revReflect = false;   // a grain that runs forward / backward turns round at its marker instead of wrapping
    // a fade-in after a wrap lies at the marker the turning grains turn at: they read it the same on the way there, so the turn is continuous
    bool mirrorFwd = false, mirrorRev = false;     // backward grains take the forward fade / forward grains the backward one
    LoopXFade fwdMode = LoopXFade::none, revMode = LoopXFade::none;
    double fwdXf = 0.0, revXf = 0.0;
};

/** Computes the grain loop bounds and crossfade mode/length for forward and reverse grains when looping and loopGrains are active. */
inline LoopXFadePlan computeLoopXfade (const GrainParams& p, double fileFrames, bool looping) noexcept
{
    LoopXFadePlan lp;
    lp.lg0 = std::min (p.loopLo, p.loopHi) * fileFrames;
    lp.lg1 = std::max (p.loopLo, p.loopHi) * fileFrames;
    lp.loopLen = lp.lg1 - lp.lg0;
    lp.wrap = looping && p.loopGrains && lp.loopLen > 8.0;
    // Ping-pong turns a grain at both markers, Reverse turns a forward grain at the end, the other loops turn a backward grain at the start
    lp.fwdReflect = p.loopMode == LoopMode::pingPong || p.loopMode == LoopMode::reverse;
    lp.revReflect = p.loopMode != LoopMode::reverse;
    const double xfade = lp.wrap ? std::min (0.5, static_cast<double> (clamp01 (p.loopCrossfade))) * lp.loopLen : 0.0;
    if (lp.wrap && xfade > 1.0)
    {
        // Forward (step > 0): F1 pre-roll available, F2 post-roll available, F3 fallback
        if (lp.lg0 - xfade >= 0.0)
        {
            lp.fwdMode = LoopXFade::beforeWrap;
            lp.fwdXf = xfade;
        }
        else if (lp.lg1 + xfade <= fileFrames - 1.0)
        {
            lp.fwdMode = LoopXFade::afterWrap;
            lp.fwdXf = xfade;
        }
        else if (lp.lg0 >= 1.0)
        {
            lp.fwdMode = LoopXFade::beforeWrap;
            lp.fwdXf = std::min (xfade, lp.lg0);
        }
        else if (fileFrames - 1.0 - lp.lg1 >= 1.0)
        {
            lp.fwdMode = LoopXFade::afterWrap;
            lp.fwdXf = std::min (xfade, fileFrames - 1.0 - lp.lg1);
        }

        // Reverse (step < 0): R1 post-roll available, R2 pre-roll available, R3 fallback
        if (lp.lg1 + xfade <= fileFrames - 1.0)
        {
            lp.revMode = LoopXFade::beforeWrap;
            lp.revXf = xfade;
        }
        else if (lp.lg0 - xfade >= 0.0)
        {
            lp.revMode = LoopXFade::afterWrap;
            lp.revXf = xfade;
        }
        else if (fileFrames - 1.0 - lp.lg1 >= 1.0)
        {
            lp.revMode = LoopXFade::beforeWrap;
            lp.revXf = std::min (xfade, fileFrames - 1.0 - lp.lg1);
        }
        else if (lp.lg0 >= 1.0)
        {
            lp.revMode = LoopXFade::afterWrap;
            lp.revXf = std::min (xfade, lp.lg0);
        }
        lp.mirrorFwd = lp.revReflect && ! lp.fwdReflect && lp.fwdMode == LoopXFade::afterWrap;
        lp.mirrorRev = lp.fwdReflect && ! lp.revReflect && lp.revMode == LoopXFade::afterWrap;
        // no jump, nothing to fade
        if (lp.fwdReflect)
            lp.fwdMode = LoopXFade::none;
        if (lp.revReflect)
            lp.revMode = LoopXFade::none;
    }
    return lp;
}

/** Keeps the read position `q` of a looped grain inside its markers, for the sample about to be read. A grain wraps or turns only at the marker it runs towards (one that starts in front of the loop plays
    the file up to it). `dir`: the direction of the grain without its rate modulation, `step`: with it. True: the grain turns round (the caller negates its step); `q` is then the mirrored place. */
inline bool foldAtMarker (const LoopXFadePlan& lp, double dir, double step, double& q) noexcept
{
    if (q >= lp.lg1 && step >= 0.0)
    {
        if (lp.fwdReflect && dir > 0.0)
        {
            q = lp.lg1 - std::fmod (q - lp.lg1, lp.loopLen);
            return true;
        }
        q -= lp.loopLen;
        if (q >= lp.lg1)   // O(1) for a tiny loop
            q = lp.lg0 + std::fmod (q - lp.lg0, lp.loopLen);
    }
    else if (q < lp.lg0 && step <= 0.0)
    {
        if (lp.revReflect && dir < 0.0)
        {
            q = lp.lg0 + std::fmod (lp.lg0 - q, lp.loopLen);
            return true;
        }
        q += lp.loopLen;
        if (q < lp.lg0)
        {
            q = lp.lg1 - std::fmod (lp.lg0 - q, lp.loopLen);
            if (q >= lp.lg1)
                q = lp.lg0;
        }
    }
    return false;
}

/** The loop crossfade of one read at `pos` of a grain that runs in `direction` (1 forward, -1 backward): the weights of its own read and of a second one a loop length away. */
struct LoopFade
{
    bool on = false;
    bool beforeWrap = false;   // the grain's own read fades out, else it fades in
    float own = 0.0f, other = 0.0f;
    double offset = 0.0;       // from `pos` to the second read

    /** One channel of the two reads mixed (the order of the terms is the one of the vector form). */
    float mix (float sample, float second) const noexcept { return beforeWrap ? sample * own + second * other : second * own + sample * other; }
};

inline LoopFade loopFadeAt (const LoopXFadePlan& lp, int direction, double pos) noexcept
{
    LoopFade f;
    if (direction < 0 ? lp.mirrorFwd : (direction > 0 && lp.mirrorRev))
        direction = -direction;
    const LoopXFade mode = direction > 0 ? lp.fwdMode : (direction < 0 ? lp.revMode : LoopXFade::none);
    if (mode == LoopXFade::none)
        return f;
    const double length = direction > 0 ? lp.fwdXf : lp.revXf;
    f.beforeWrap = mode == LoopXFade::beforeWrap;
    // the distance to the marker the fade lies at: the end going forward into a `beforeWrap`, the start otherwise, mirrored going backward
    const bool toEnd = (direction > 0) == f.beforeWrap;
    const double d = toEnd ? lp.lg1 - pos : pos - lp.lg0;
    if (! (d >= 0.0 && d < length))
        return f;
    const float u = f.beforeWrap ? static_cast<float> (1.0 - d / length) : static_cast<float> (d / length);
    f.on = true;
    f.own = std::cos (u * 1.5707963f);
    f.other = std::sin (u * 1.5707963f);
    f.offset = toEnd ? -lp.loopLen : lp.loopLen;
    return f;
}
} // namespace

GrainWindow makeWindow (WindowShape shape, float amount, float skew) noexcept
{
    amount = clamp01 (amount);
    skew = std::max (-1.0f, std::min (1.0f, skew == skew ? skew : 0.0f));
    GrainWindow w;
    w.table = windows().table[static_cast<int> (shape) < kNumWindowShapes ? static_cast<int> (shape) : 0];
    w.peak = std::max (1.0e-4f, std::min (0.9999f, 0.5f + 0.5f * skew));
    const float s = 2.0f / std::max (1.0e-3f, amount);
    switch (shape)
    {
        // a rectangle blended into the shape
        case WindowShape::hann:
        case WindowShape::welch:
        case WindowShape::blackmanHarris:
        case WindowShape::triangle:       w.c1 = 1.0f; w.blend = amount; break;
        // the amount is the width of the shape
        case WindowShape::gaussian:       w.c2 = std::sqrt (1000.0f * amount) / static_cast<float> (kGaussEnd); break;
        case WindowShape::sinc:           w.c2 = (0.1f + 10.0f * amount) / static_cast<float> (kSincEnd); break;
        case WindowShape::tukey:          w.c0 = 0.5f * s; w.c2 = -s; break;
        // one sided: the amount is the length of the ramp or the speed of the decay, there is no peak to skew
        case WindowShape::trapezoid:      w.peak = 2.0f; w.c1 = s; break;
        case WindowShape::expDec:         w.peak = 2.0f; w.c1 = 100.0f * amount * amount / static_cast<float> (kExpEnd); break;
        case WindowShape::expDecRev:      w.peak = 2.0f; w.c0 = 100.0f * amount * amount / static_cast<float> (kExpEnd); w.c1 = -w.c0; break;
    }
    if (w.peak < 1.0f)
    {
        w.k1 = 0.5f / w.peak;
        w.k2 = 0.5f / (1.0f - w.peak);
    }
    return w;
}

namespace
{
inline float windowKernel (const GrainWindow& g, float x) noexcept
{
    const float u = x < g.peak ? x * g.k1 : 0.5f + (x - g.peak) * g.k2;
    const float c = g.c0 + g.c1 * u + g.c2 * std::fabs (u - 0.5f);
    const float f = std::max (0.0f, std::min (1.0f, c)) * static_cast<float> (kTableSize);
    const int i = std::min (kTableSize - 1, static_cast<int> (f));
    const float w0 = g.table[i] + (g.table[i + 1] - g.table[i]) * (f - static_cast<float> (i));
    return 1.0f + (w0 - 1.0f) * g.blend;
}
} // namespace

float windowValue (WindowShape shape, float x, float amount, float skew) noexcept
{
    return windowKernel (makeWindow (shape, amount, skew), clamp01 (x));
}

void GranularVoice::prepare (double hostSampleRate) noexcept
{
    windows(); // the tables are built here, not on the audio thread
    sampleRate_ = hostSampleRate > 1000.0 ? hostSampleRate : 44100.0;
}

void GranularVoice::reset() noexcept
{
    active_ = false;
    reverseEntered_ = false;
    sample_ = nullptr;
    followed_ = -1;
    if (! grainsLive_)
        return;   // no grain was spawned since the last reset: every `active` is false already
    for (Grain& g : grains_)
        g.active = false;
    grainsLive_ = false;
}

int GranularVoice::activeGrains() const noexcept
{
    int n = 0;
    for (const Grain& g : grains_)
        n += g.active ? 1 : 0;
    return n;
}

int GranularVoice::snapshot (float* pos, float* life, int maxN) const noexcept
{
    int n = 0;
    if (sample_ == nullptr || sample_->numFrames < 2)
        return 0;
    const double frames = static_cast<double> (sample_->numFrames);
    for (const Grain& g : grains_)
    {
        if (n >= maxN)
            break;
        if (! g.active || g.delay > 0)
            continue;
        const double p = g.pos / frames;
        pos[n] = static_cast<float> (p < 0.0 ? 0.0 : (p > 1.0 ? 1.0 : p));
        life[n] = static_cast<float> (g.age) / static_cast<float> (g.length > 0 ? g.length : 1);
        ++n;
    }
    return n;
}

float GranularVoice::random01() noexcept
{
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float> (rng_ >> 8) * (1.0f / 16777216.0f);
}

void GranularVoice::noteOn (const SampleView* sample, const GrainParams& p, uint32_t seed, float spawnFraction, bool jumpStart, float startFraction) noexcept
{
    reset();
    if (sample == nullptr || ! sample->isValid())
        return;
    sample_ = sample;
    active_ = true;
    released_ = false;
    headDone_ = false;
    reverseEntered_ = false;
    headDirection_ = 1;
    // the seeds of the notes are small numbers, whose first xorshift outputs are all near 0: they are spread over the 32 bits first (the finaliser of MurmurHash3)
    seed = (seed ^ (seed >> 16)) * 0x85ebca6bu;
    seed = (seed ^ (seed >> 13)) * 0xc2b2ae35u;
    seed ^= seed >> 16;
    rng_ = seed != 0 ? seed : 0x2545F491u;

    const float lo = std::min (p.regionLo, p.regionHi), hi = std::max (p.regionLo, p.regionHi);
    const bool backwards = p.scanSpeed < 0.0f;
    head_ = backwards ? hi : lo;
    head_ += static_cast<double> (clamp01 (startFraction)) * (hi - lo) * (backwards ? -1.0 : 1.0);
    head_ = std::max (static_cast<double> (lo), std::min (static_cast<double> (hi), head_));
    if (p.manual)
        head_ = lo + (hi - lo) * clamp01 (p.position);

    const double period = std::floor (std::max (1.0, sampleRate_ / std::max (0.01, static_cast<double> (p.densityHz))));
    spawnFraction = clamp01 (spawnFraction);
    if (jumpStart)
    {
        // (with random lengths the longest grain is older than the nominal length, and a grain that drew a length below its age has ended)
        const double spread = static_cast<double> (p.randLength) * p.randLength * p.randLength * p.randLength;
        const int want = std::max (1, static_cast<int> (std::min (std::ceil (static_cast<double> (p.lengthSec) * (1.0 + spread) * sampleRate_ / period), 2.0 * kMaxGrains)));
        // the grains that would sound if the cloud had run before the note: the head of each is taken back from the start at the scan speed, whatever its direction
        const double perSample = p.manual ? 0.0 : std::fabs (static_cast<double> (p.scanSpeed)) * sample_->sampleRate / (static_cast<double> (sample_->numFrames) * sampleRate_);
        for (int j = 0; j < want; ++j)
        {
            const int age = static_cast<int> (static_cast<double> (j) * period);
            double then = head_ - perSample * age;
            if (then < 0.0)
                then += 1.0;   // before the start of the file it runs round to the end: a forward grain from there reads past the end and is silent, without Loop Grains
            spawn (p, 0, age, then);
        }
        spawnTimer_ = period * (1.0 + static_cast<double> (spawnFraction));
    }
    else
        spawnTimer_ = period * static_cast<double> (spawnFraction);
}

void GranularVoice::spawn (const GrainParams& p, int delay, int age, double headFraction) noexcept
{
    const int limit = std::min (p.maxGrains, kMaxGrains);
    Grain* slot = nullptr;
    int running = 0;
    for (Grain& g : grains_)
    {
        if (g.active)
            ++running;
        else if (slot == nullptr)
            slot = &g;
    }
    if (slot == nullptr || running >= limit)
        return; // the pool is full: the spawn is skipped and waits for a grain to end (manual p.101)

    const double spread = static_cast<double> (p.randLength) * p.randLength * p.randLength * p.randLength;   // (fine near 0: half way up the lengths differ by 6 %)
    const double lengthSec = static_cast<double> (p.lengthSec) * (1.0 + spread * (2.0 * static_cast<double> (random01()) - 1.0));
    Grain& g = *slot;
    const double lenSamples = lengthSec * sampleRate_;
    g.length = (lenSamples >= 16.0 && lenSamples < 1.0e8) ? static_cast<int> (lenSamples) : (lenSamples >= 1.0e8 ? 100000000 : 16);
    if (age > 0 && age >= g.length)
        return;   // a grain of the cloud before the note that has ended
    g.age = std::max (0, age);
    g.delay = delay;
    // Random Position: +- a share of the file (not of the region) by the fourth power of the knob, and round the ends of the file
    const double reach = static_cast<double> (p.randOffset) * p.randOffset * p.randOffset * p.randOffset * kRandomPositionReach;
    double fraction = headFraction + (static_cast<double> (random01()) * 2.0 - 1.0) * reach;
    const bool looping = isLooping (p);
    const bool loopGrains = looping && p.loopGrains;
    if (! loopGrains)
    {
        if (fraction < 0.0)
            fraction += 1.0;
        else if (fraction > 1.0)
            fraction -= 1.0;
    }
    const bool backwards = random01() < p.randDir;
    const double pitchRand = static_cast<double> (random01());
    const double rate = (p.randPitch == 0.0f)
        ? static_cast<double> (p.pitchRatio)
        : static_cast<double> (p.pitchRatio) * std::exp2 ((pitchRand * 2.0 - 1.0) * static_cast<double> (p.randPitch) / 12.0);
    const double fileRate = sample_ != nullptr ? sample_->sampleRate : sampleRate_;
    g.inc = std::max (1.0e-4, std::min (64.0, rate)) * fileRate / sampleRate_ * (backwards ? -1.0 : 1.0);
    const double fileFrames = static_cast<double> (sample_->numFrames);
    g.pos = fraction * fileFrames + 1.0 + g.inc * g.age;   // the reference reads one sample ahead
    if (age > 0 && ! backwards && ! loopGrains && g.pos >= fileFrames)
        return;   // a grain of the cloud before the note that has read past the end of the file: it does not take a place among the grains that may sound
    // Ping-pong: a forward grain from before the note that is already past the loop end turns round only if it started in the last 5 % of the file, else it wraps (measured)
    if (age > 0 && loopGrains && p.loopMode == LoopMode::pingPong && ! backwards)
    {
        const LoopXFadePlan lp = computeLoopXfade (p, fileFrames, looping);
        if (lp.wrap && g.pos >= lp.lg1)
        {
            const double over = std::fmod (g.pos - lp.lg1, lp.loopLen);
            if (headFraction > kTurnsBeforeTheNote && over >= 4.0)   // (a whole number of loops past the end is at the start, running forward)
            {
                g.pos = lp.lg1 - over;
                g.inc = -g.inc;
            }
            else
                g.pos = lp.lg0 + over;
        }
    }
    const float panRand = random01();
    const float level = p.gain * (1.0f - p.randGain * random01());
    // The more grains sound at the same time, in all the clouds of the unison together, the lower each of them is. A single cloud whose grains never overlap plays them as they are.
    const double perCloud = std::ceil (static_cast<double> (p.lengthSec) * static_cast<double> (p.densityHz) - 1.0e-3);
    const float clouds = static_cast<float> (std::max (1, p.unison));
    const float together = std::min (static_cast<float> (std::max (1.0, perCloud)) * clouds, static_cast<float> (std::max (1, p.maxTogether)));
    const float norm = perCloud <= 1.0 && clouds <= 1.0f ? 1.0f : std::exp ((clouds > 1.0f ? 0.351f + 0.0288f * clouds : -0.34657f) - 0.122f * std::sqrt (together));
    // the pan of a grain lies between equal power and equal sum: 1 in the middle, +4.4 dB on one side only
    float panCos = 1.0f, panSin = 1.0f;
    if (p.randPan != 0.0f)
    {
        const float angle = ((panRand * 2.0f - 1.0f) * p.randPan + 1.0f) * 0.78539816f;
        panCos = std::pow (std::max (0.0f, std::cos (angle)) * 1.41421356f, 1.462f);
        panSin = std::pow (std::max (0.0f, std::sin (angle)) * 1.41421356f, 1.462f);
    }
    g.tapL = panCos * level;
    g.tapR = panSin * level;
    g.gl = panCos * level * norm;
    g.gr = panSin * level * norm;
    g.windowAmount = clamp01 (p.windowAmount + (random01() - 0.5f) * p.randWindow);
    g.windowSkew = std::max (-1.0f, std::min (1.0f, p.windowSkew + (random01() * 2.0f - 1.0f) * p.randSkew));
    for (int s = 0; s < 2; ++s)
        g.warpAmount[s] = clamp01 (p.shapeAmount[s] + (random01() - 0.5f) * p.randWarp[s]);
    // the constants of the kernel (see renderGrains)
    g.window = makeWindow (p.shape, g.windowAmount, g.windowSkew);
    g.window.invLength = 1.0f / static_cast<float> (g.length);
    g.windowAge = -1;
    // the window as a line between two of its values where that cannot be heard: over 32 samples in a long grain, over 8 in a shorter one; the steep shapes need four times the length
    const bool steep = p.shape == WindowShape::gaussian || p.shape == WindowShape::sinc || p.shape == WindowShape::expDec || p.shape == WindowShape::expDecRev;
    const int longGrain = steep ? 65536 : 16384;
    g.windowLine = g.length >= longGrain ? 32 : (g.length >= longGrain / 4 ? 8 : 0);
    const auto blend = sampleosc::mipBlend (sample_->numMipLevels, std::fabs (g.inc));
    g.mip = blend.level;
    g.mipUpper = blend.upper;
    g.active = true;
    grainsLive_ = true;
    if (followed_ < 0 || ! grains_[followed_].active || grains_[followed_].length - grains_[followed_].age <= delay)
        followed_ = static_cast<int> (slot - grains_);
}

GranularVoice::HeadStep GranularVoice::headStep (const GrainParams& p) const noexcept
{
    HeadStep h;
    const double fileSeconds = static_cast<double> (sample_->numFrames) / sample_->sampleRate;
    h.step = static_cast<double> (p.scanSpeed) / (fileSeconds * sampleRate_);
    h.lo = std::min (p.regionLo, p.regionHi);
    h.hi = std::max (p.regionLo, p.regionHi);
    h.looping = isLooping (p);
    if (h.looping)
    {
        if (p.loopHi < p.loopLo)
            h.step = -h.step;
        h.pingPong = p.loopMode == LoopMode::pingPong;
        h.reverseLoop = p.loopMode == LoopMode::reverse;
        h.l0 = std::max (h.lo, std::min (static_cast<double> (p.loopLo), static_cast<double> (p.loopHi)));
        h.l1 = std::min (h.hi, std::max (static_cast<double> (p.loopLo), static_cast<double> (p.loopHi)));
    }
    return h;
}

/** advanceHead with the constants of the call made once: the same operations on the same values in the same order. */
void GranularVoice::advanceHead (const GrainParams&, const HeadStep& h) noexcept
{
    if (headDone_)
        return;
    double step = h.step;
    if (! h.looping)
    {
        head_ += step;
        if (head_ >= h.hi && step > 0.0) { head_ = h.hi; headDone_ = true; }
        else if (head_ <= h.lo && step < 0.0) { head_ = h.lo; headDone_ = true; }
        return;
    }
    if (h.pingPong)
        step *= static_cast<double> (headDirection_);
    else if (h.reverseLoop && reverseEntered_)
        step = -step;
    const double l0 = h.l0, l1 = h.l1;
    head_ += step;
    if (l1 - l0 < 1.0e-6)
    {
        head_ = l0;
        return;
    }
    if (h.pingPong)
    {
        // Only bounce off the wall toward which the playhead is moving, so a head starting before l0 scans forward until it enters [l0, l1].
        if (step > 0.0 && head_ >= l1)
        {
            head_ = std::max (l0, l1 - (head_ - l1));
            headDirection_ = -headDirection_;
        }
        else if (step < 0.0 && head_ <= l0)
        {
            head_ = std::min (l1, l0 + (l0 - head_));
            headDirection_ = -headDirection_;
        }
        return;
    }
    if (h.reverseLoop)
    {
        // Reverse scans forward until reaching the loop wall, then latches reverseEntered_ and loops backwards (matching SpectralVoice).
        if (! reverseEntered_)
        {
            if (step > 0.0 && head_ >= l1)
            {
                reverseEntered_ = true;
                head_ = l1 - std::fmod (head_ - l1, l1 - l0);
            }
            else if (step < 0.0 && head_ <= l0)
            {
                reverseEntered_ = true;
                head_ = l0 + std::fmod (l0 - head_, l1 - l0);
            }
        }
        else
        {
            if (step < 0.0 && head_ <= l0)
                head_ = l1 - std::fmod (l0 - head_, l1 - l0);
            else if (step > 0.0 && head_ >= l1)
                head_ = l0 + std::fmod (head_ - l1, l1 - l0);
        }
        return;
    }
    if (step > 0.0 && head_ >= l1)
        head_ = l0 + std::fmod (head_ - l1, l1 - l0);
    else if (step < 0.0 && head_ <= l0)
        head_ = l1 - std::fmod (l0 - head_, l1 - l0);
}

bool GranularVoice::renderGrainsReference (Grain* grains, int count, const GrainParams& p, float* left, float* right, int numFrames, const float* stepMod) noexcept
{
    const LoopXFadePlan lp = computeLoopXfade (p, static_cast<double> (sample_->numFrames), isLooping (p));
    const bool wrap = lp.wrap;

    bool any = false;
    for (int gi = 0; gi < count; ++gi)
    {
        Grain& g = grains[gi];
        if (! g.active)
            continue;
        any = true;
        const int start = std::max(0, g.delay);
        g.delay = 0;
        const int sw = p.shapeFn != nullptr ? 1 : 0;
        // a grain between two mip levels plays twice, each level at its share
        const int passes = stepMod == nullptr && g.mipUpper > 0.0f ? 2 : 1;
        const double startPos = g.pos, startInc = g.inc;
        const int startAge = g.age;
        for (int pass = 0; pass < passes; ++pass)
        {
        g.pos = startPos;
        g.inc = startInc;
        g.age = startAge;
        g.active = true;
        const float share = passes == 1 ? 1.0f : (pass == 0 ? 1.0f - g.mipUpper : g.mipUpper);
        const float gl = g.gl * share, gr = g.gr * share;
        for (int i = start; i < numFrames; ++i)
        {
            if (g.age >= g.length)
            {
                g.active = false;
                break;
            }
            const float x = static_cast<float> (g.age) / static_cast<float> (g.length);
            float w = windowKernel (g.window, x);
            double rate = std::fabs (g.inc);
            double step = g.inc;
            if (stepMod != nullptr)
            {
                step += static_cast<double> (stepMod[i]);
                rate = std::fabs (step);
            }
            if (wrap && foldAtMarker (lp, g.inc, step, g.pos))
            {
                g.inc = -g.inc;
                step = stepMod != nullptr ? g.inc + static_cast<double> (stepMod[i]) : g.inc;
            }
            const double shift = p.shift != nullptr ? p.shift[i] : 0.0;
            const int mip = stepMod != nullptr ? mipFor (*sample_, rate) : g.mip + pass;
            float sl, sr;
            readSample (*sample_, shift + g.pos, mip, sl, sr);
            const LoopFade fade = loopFadeAt (lp, step > 0.0 ? 1 : (step < 0.0 ? -1 : 0), g.pos);
            if (fade.on)
            {
                float al, ar;
                readSample (*sample_, shift + g.pos + fade.offset, mip, al, ar);
                sl = fade.mix (sl, al);
                sr = fade.mix (sr, ar);
            }
            if (sw != 0)
                for (int s = 0; s < 2; ++s)
                    if (p.shapeType[s] >= 0 && p.shapeAmount[s] > 0.0f)
                    {
                        sl = p.shapeFn (p.shapeType[s], sl, g.warpAmount[s]);
                        sr = p.shapeFn (p.shapeType[s], sr, g.warpAmount[s]);
                    }
            left[i] += sl * w * gl;
            right[i] += sr * w * gr;
            g.pos += step;
            ++g.age;
        }
        if (g.age >= g.length)
            g.active = false;
        }
    }
    return any;
}

namespace
{
#if SB_GRAIN_NEON
/** windowKernel () of the 4 U ages age, age + stride .., as U groups of four: the operations of the groups interleaved (every step for all groups before the next: the vector unit of the Key 61's
    core issues in order, and one group's chain of dependent operations leaves it idle). */
template <int U>
inline void windowKernelN (const GrainWindow& g, int age, int stride, float32x4_t* out) noexcept
{
    const int32_t kSteps[4] = { 0, stride, 2 * stride, 3 * stride };
    const int32x4_t iota = vld1q_s32 (kSteps);
    const int32x4_t maxIdx = vdupq_n_s32 (kTableSize - 1);
    const float32x4_t peak = vdupq_n_f32 (g.peak), one = vdupq_n_f32 (1.0f);
    const float32x4_t invLen = vdupq_n_f32 (g.invLength), vk1 = vdupq_n_f32 (g.k1), vk2 = vdupq_n_f32 (g.k2);
    const float32x4_t half = vdupq_n_f32 (0.5f), tabSize = vdupq_n_f32 (static_cast<float> (kTableSize)), vAmt = vdupq_n_f32 (g.blend);
    const float32x4_t vc0 = vdupq_n_f32 (g.c0), vc1 = vdupq_n_f32 (g.c1), vc2 = vdupq_n_f32 (g.c2);
    const float32x4_t zero = vdupq_n_f32 (0.0f);
    float32x4_t x[U], f[U], a[U], b[U], fr[U], w0[U];
    int32x4_t iv[U];
    for (int u = 0; u < U; ++u) x[u] = vmulq_f32 (vcvtq_f32_s32 (vaddq_s32 (vdupq_n_s32 (age + 4 * u * stride), iota)), invLen);
    for (int u = 0; u < U; ++u)
    {
        const uint32x4_t first = neoncmp::lt (x[u], peak);   // the IEEE compare on the bit patterns (neon_cmp.h; the float compare is scalar code on 32 bit ARM)
        const float32x4_t u1 = vmulq_f32 (x[u], vk1);
        const float32x4_t u2 = neon::madd (half, vsubq_f32 (x[u], peak), vk2);
        const float32x4_t v = vbslq_f32 (first, u1, u2);
        const float32x4_t c = neon::madd (neon::madd (vc0, vc1, v), vc2, vabsq_f32 (vsubq_f32 (v, half)));
        f[u] = vmulq_f32 (vmaxq_f32 (zero, vminq_f32 (one, c)), tabSize);
    }
    for (int u = 0; u < U; ++u) iv[u] = vminq_s32 (vcvtq_s32_f32 (f[u]), maxIdx);
    // the table cells straight into the lanes (no store of the lanes one by one and load of the vector, which waits for the stores)
    for (int u = 0; u < U; ++u)
    {
        const int i0 = vgetq_lane_s32 (iv[u], 0), i1 = vgetq_lane_s32 (iv[u], 1), i2 = vgetq_lane_s32 (iv[u], 2), i3 = vgetq_lane_s32 (iv[u], 3);
        a[u] = vld1q_lane_f32 (g.table + i0, zero, 0);
        a[u] = vld1q_lane_f32 (g.table + i1, a[u], 1);
        a[u] = vld1q_lane_f32 (g.table + i2, a[u], 2);
        a[u] = vld1q_lane_f32 (g.table + i3, a[u], 3);
        b[u] = vld1q_lane_f32 (g.table + i0 + 1, zero, 0);
        b[u] = vld1q_lane_f32 (g.table + i1 + 1, b[u], 1);
        b[u] = vld1q_lane_f32 (g.table + i2 + 1, b[u], 2);
        b[u] = vld1q_lane_f32 (g.table + i3 + 1, b[u], 3);
    }
    for (int u = 0; u < U; ++u) fr[u] = vsubq_f32 (f[u], vcvtq_f32_s32 (iv[u]));
    for (int u = 0; u < U; ++u) w0[u] = neon::madd (a[u], vsubq_f32 (b[u], a[u]), fr[u]);
    for (int u = 0; u < U; ++u)
        out[u] = neon::madd (one, vsubq_f32 (w0[u], one), vAmt);
}

/** Eight Hermite reads at the frames q[k] (the tap before the position) and the fractions t: the form of Laurent de Soras, the same cubic as hermite (). The two groups of four are
    interleaved, as in windowKernelN. */
inline void hermite8 (const float* const* q, const float32x4_t* t, float32x4_t* y) noexcept
{
    float32x4_t y0[2], y1[2], y2[2], y3[2], c[2], v[2], w[2], k3[2];
    for (int u = 0; u < 2; ++u)
    {
        const float32x4x2_t a = vtrnq_f32 (vld1q_f32 (q[4 * u]), vld1q_f32 (q[4 * u + 1])), b = vtrnq_f32 (vld1q_f32 (q[4 * u + 2]), vld1q_f32 (q[4 * u + 3]));
        y0[u] = vcombine_f32 (vget_low_f32 (a.val[0]), vget_low_f32 (b.val[0]));
        y1[u] = vcombine_f32 (vget_low_f32 (a.val[1]), vget_low_f32 (b.val[1]));
        y2[u] = vcombine_f32 (vget_high_f32 (a.val[0]), vget_high_f32 (b.val[0]));
        y3[u] = vcombine_f32 (vget_high_f32 (a.val[1]), vget_high_f32 (b.val[1]));
    }
    const float32x4_t half = vdupq_n_f32 (0.5f);
    for (int u = 0; u < 2; ++u) { c[u] = vmulq_f32 (half, vsubq_f32 (y2[u], y0[u])); v[u] = vsubq_f32 (y1[u], y2[u]); y3[u] = vmulq_f32 (half, vsubq_f32 (y3[u], y1[u])); }
    for (int u = 0; u < 2; ++u) w[u] = vaddq_f32 (c[u], v[u]);
    for (int u = 0; u < 2; ++u) v[u] = vaddq_f32 (v[u], y3[u]);
    for (int u = 0; u < 2; ++u) k3[u] = vaddq_f32 (w[u], v[u]);
    for (int u = 0; u < 2; ++u) y[u] = vmulq_f32 (k3[u], t[u]);
    for (int u = 0; u < 2; ++u) w[u] = vaddq_f32 (w[u], k3[u]);
    for (int u = 0; u < 2; ++u) y[u] = vsubq_f32 (y[u], w[u]);
    for (int u = 0; u < 2; ++u) y[u] = vmulq_f32 (y[u], t[u]);
    for (int u = 0; u < 2; ++u) y[u] = vaddq_f32 (y[u], c[u]);
    for (int u = 0; u < 2; ++u) y[u] = vmulq_f32 (y[u], t[u]);
    for (int u = 0; u < 2; ++u) y[u] = vaddq_f32 (y[u], y1[u]);
}

/** The read of hermiteFast () at four positions whose taps all lie inside the data: `first[k]` is the tap before position k, t the fractions. The same operations in every lane. */
inline float32x4_t hermite4 (const float* const* first, float32x4_t t) noexcept
{
    const float32x4x2_t a = vtrnq_f32 (vld1q_f32 (first[0]), vld1q_f32 (first[1])), b = vtrnq_f32 (vld1q_f32 (first[2]), vld1q_f32 (first[3]));
    const float32x4_t y0 = vcombine_f32 (vget_low_f32 (a.val[0]), vget_low_f32 (b.val[0])), y1 = vcombine_f32 (vget_low_f32 (a.val[1]), vget_low_f32 (b.val[1]));
    const float32x4_t y2 = vcombine_f32 (vget_high_f32 (a.val[0]), vget_high_f32 (b.val[0])), y3 = vcombine_f32 (vget_high_f32 (a.val[1]), vget_high_f32 (b.val[1]));
    const float32x4_t c1 = vmulq_n_f32 (vsubq_f32 (y2, y0), 0.5f);
    const float32x4_t c2 = vsubq_f32 (vaddq_f32 (vsubq_f32 (y0, vmulq_n_f32 (y1, 2.5f)), vmulq_n_f32 (y2, 2.0f)), vmulq_n_f32 (y3, 0.5f));
    const float32x4_t c3 = vaddq_f32 (vmulq_n_f32 (vsubq_f32 (y3, y0), 0.5f), vmulq_n_f32 (vsubq_f32 (y1, y2), 1.5f));
    return vaddq_f32 (vmulq_f32 (vaddq_f32 (vmulq_f32 (vaddq_f32 (vmulq_f32 (c3, t), c2), t), c1), t), y1);
}

/** Where the four reads of one channel pair start and their fractions; false where a tap of position `q` (frames of the file) leaves the data. */
struct FourReads
{
    const float* first[2][4];
    float t[4];
    inline bool set (const GrainRead& read, int k, double q) noexcept
    {
        const double p = read.scaled ? q * read.invScale : q;
        if (! (p >= 1.0 && p < static_cast<double> (read.n - 2)))
            return false;
        const int i = static_cast<int> (p);
        t[k] = static_cast<float> (p - static_cast<double> (i));
        first[0][k] = read.ch[0] + (i - 1);
        first[1][k] = read.stereo ? read.ch[1] + (i - 1) : first[0][k];
        return true;
    }
    inline void get (bool stereo, float32x4_t& l, float32x4_t& r) const noexcept
    {
        const float32x4_t vt = vld1q_f32 (t);
        l = hermite4 (first[0], vt);
        r = stereo ? hermite4 (first[1], vt) : l;
    }
};

constexpr int kRunGroups = 4;
constexpr double kRunMaxStep = 7.0;   // frames per sample: a run of 32 samples stays inside the 256 frames of the 8.24 position

/** 8 * `groups` samples (groups <= kRunGroups) of a plain grain, every tap inside the data (the caller checked). The position counts in 2^-24 frames from the lowest frame of the run, in
    integers: no double per sample and nothing moves between the register files. `w0`: the window at the first sample (used and moved on in a grain with lines, `line`: GranularVoice::Grain::windowLine). */
template <bool Stereo>
void plainRun (const GrainRead& read, double pos, double step, const GrainWindow& win, int age, int line, float gl, float gr, int groups, float& w0, float* left, float* right) noexcept
{
    const int base = static_cast<int> (step < 0.0 ? pos + step * (8 * groups) : pos);
    uint32_t at = static_cast<uint32_t> ((pos - base) * 16777216.0);
    const uint32_t by = static_cast<uint32_t> (static_cast<int32_t> (step * 16777216.0 + (step < 0.0 ? -0.5 : 0.5)));
    const uint32_t first[8] = { at, at + by, at + 2u * by, at + 3u * by, at + 4u * by, at + 5u * by, at + 6u * by, at + 7u * by };
    uint32x4_t phase[2] = { vld1q_u32 (first), vld1q_u32 (first + 4) };
    const uint32x4_t by8 = vdupq_n_u32 (8u * by), fraction = vdupq_n_u32 (0x00FFFFFFu);
    const float* const l = read.ch[0] + (base - 1);
    const ptrdiff_t other = Stereo ? read.ch[1] - read.ch[0] : 0;

    static constexpr float kIota[8] = { 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f };
    const float32x4_t iota[2] = { vld1q_f32 (kIota), vld1q_f32 (kIota + 4) };
    const bool lines = line > 0, longLine = line == 32;
    float corner[kRunGroups];
    float32x4_t w[2], rise8 = vdupq_n_f32 (0.0f);
    if (longLine)
    {
        const float w1 = windowKernel (win, static_cast<float> (age + 8 * groups) * win.invLength), slope = (w1 - w0) * (groups == kRunGroups ? 1.0f / (8 * kRunGroups) : 1.0f / static_cast<float> (8 * groups));
        const float32x4_t from = vdupq_n_f32 (w0), rise = vdupq_n_f32 (slope);
        w[0] = neon::madd (from, rise, iota[0]);
        w[1] = neon::madd (from, rise, iota[1]);
        rise8 = vdupq_n_f32 (8.0f * slope);
        w0 = w1;
    }
    else if (lines)
    {
        float32x4_t c;
        windowKernelN<1> (win, age + 8, 8, &c);
        vst1q_f32 (corner, c);
    }
    for (int g = 0; g < groups; ++g, left += 8, right += 8)
    {
        if (! longLine)
        {
            if (lines)
            {
                const float32x4_t from = vdupq_n_f32 (w0), rise = vdupq_n_f32 ((corner[g] - w0) * 0.125f);
                w[0] = neon::madd (from, rise, iota[0]);
                w[1] = neon::madd (from, rise, iota[1]);
                w0 = corner[g];
            }
            else
                windowKernelN<2> (win, age + 8 * g, 1, w);
        }
        const float* q[8];
        for (int k = 0; k < 8; ++k, at += by)
            q[k] = l + (at >> 24);
        const float32x4_t t[2] = { vcvtq_n_f32_u32 (vandq_u32 (phase[0], fraction), 24), vcvtq_n_f32_u32 (vandq_u32 (phase[1], fraction), 24) };
        phase[0] = vaddq_u32 (phase[0], by8);
        phase[1] = vaddq_u32 (phase[1], by8);
        float32x4_t sl[2], sr[2];
        hermite8 (q, t, sl);
        sl[0] = vmulq_f32 (sl[0], w[0]);
        sl[1] = vmulq_f32 (sl[1], w[1]);
        if (Stereo)
        {
            for (int k = 0; k < 8; ++k)
                q[k] += other;
            hermite8 (q, t, sr);
            sr[0] = vmulq_f32 (sr[0], w[0]);
            sr[1] = vmulq_f32 (sr[1], w[1]);
        }
        else
            sr[0] = sl[0], sr[1] = sl[1];
        if (longLine)
        {
            w[0] = vaddq_f32 (w[0], rise8);
            w[1] = vaddq_f32 (w[1], rise8);
        }
        const float32x4_t l0 = neon::maddN (vld1q_f32 (left), sl[0], gl), l1 = neon::maddN (vld1q_f32 (left + 4), sl[1], gl);
        const float32x4_t r0 = neon::maddN (vld1q_f32 (right), sr[0], gr), r1 = neon::maddN (vld1q_f32 (right + 4), sr[1], gr);
        vst1q_f32 (left, l0);
        vst1q_f32 (left + 4, l1);
        vst1q_f32 (right, r0);
        vst1q_f32 (right + 4, r1);
    }
    // the grains lie all over the file: what this one reads in the next control period is fetched while the others play
    const float* const next = l + (at >> 24);
    __builtin_prefetch (next);
    __builtin_prefetch (next + (step < 0.0 ? -16 : 16));
}
#endif
} // namespace

bool GranularVoice::renderGrains (Grain* grains, int count, const GrainParams& p, float* left, float* right, int numFrames, const float* stepMod) noexcept
{
    const LoopXFadePlan lp = computeLoopXfade (p, static_cast<double> (sample_->numFrames), isLooping (p));
    const double lg0 = lp.lg0, lg1 = lp.lg1;
    const bool wrap = lp.wrap;
    const LoopXFade fwdMode = lp.fwdMode, revMode = lp.revMode;
    const double fwdXf = lp.fwdXf, revXf = lp.revXf;
    const SampleView& smp = *sample_;
    // a pointwise warp plays only where a slot has a type and an amount (the engine hands the function over always)
    const bool shaped = p.shapeFn != nullptr && ((p.shapeType[0] >= 0 && p.shapeAmount[0] > 0.0f) || (p.shapeType[1] >= 0 && p.shapeAmount[1] > 0.0f));
#if SB_GRAIN_NEON
    // the plain read: no rate modulation and no pointwise warp
    const bool plainOk = vectors_ && stepMod == nullptr && p.shift == nullptr && ! shaped;
#endif

    const bool xfadeActive = fwdMode != LoopXFade::none || revMode != LoopXFade::none;
    bool any = false;
    for (int gi = 0; gi < count; ++gi)
    {
        Grain& g = grains[gi];
        if (! g.active)
            continue;
        any = true;
        const int start = std::max (0, g.delay);
        g.delay = 0;

        const int avail = g.length - g.age;
        if (avail <= 0)
        {
            g.active = false;
            continue;
        }
        const int end = std::min (numFrames, start + avail);
        if (start >= end)
            continue;

        // a grain between two mip levels plays twice, each level at its share
        const int passes = stepMod == nullptr && g.mipUpper > 0.0f ? 2 : 1;
        const double startPos = g.pos, startInc = g.inc;
        const int startAge = g.age;
        for (int pass = 0; pass < passes; ++pass)
        {
        g.pos = startPos;
        g.inc = startInc;
        g.age = startAge;
        g.active = true;
        const float share = passes == 1 ? 1.0f : (pass == 0 ? 1.0f - g.mipUpper : g.mipUpper);
        int i = start;

        // the window of this grain
        const GrainWindow& win = g.window;

        // the read: one mip level for the whole block unless the rate modulation changes the rate per sample
        double step0 = g.inc;
        const double rate0 = std::fabs (step0);
        GrainRead read;
        int curMip = -1;
        if (stepMod == nullptr)
        {
            curMip = g.mip + pass;
            read.set (smp, curMip);
        }
        const int nRead = read.n;
        double gPos = g.pos;
        int gAge = g.age;
        const float gl = g.gl * share, gr = g.gr * share;

        // Fast-skip grains that have already played completely past the sample boundaries (output is guaranteed 0.0f).
        if (! wrap && stepMod == nullptr && p.shift == nullptr && ! shaped)
        {
            const double startSc = read.scaled ? gPos * read.invScale : gPos;
            if ((step0 >= 0.0 && startSc >= static_cast<double> (nRead + 1)) || (step0 <= 0.0 && startSc < -2.0))
            {
                const int skip = end - i;
                gPos += step0 * static_cast<double> (skip);
                gAge += skip;
                g.pos = gPos;
                g.age = gAge;
                if (gAge >= g.length)
                    g.active = false;
                continue;
            }
        }

#if SB_GRAIN_NEON
        // the part of the block that is a multiple of eight, where no tap leaves the data and the grain reaches neither the wrap of its loop nor a crossfade; the rest sample by sample
        const int groups = plainOk ? (end - i) / 8 : 0;
        if (groups > 0)
        {
            const double endPos = gPos + static_cast<double> (8 * groups) * step0;
            const double lo = std::min (gPos, endPos), hi = std::max (gPos, endPos);
            bool inside = lo * read.invScale >= 1.0 + 1.0e-6 && hi * read.invScale + 3.0 < static_cast<double> (nRead);
            if (wrap)   // the run reaches neither the marker the grain runs towards nor a crossfade
                inside = inside && (step0 >= 0.0 ? hi < lg1 - (fwdMode == LoopXFade::beforeWrap ? fwdXf : 0.0) && (fwdMode != LoopXFade::afterWrap || lo >= lg0 + fwdXf)
                                                 : lo >= lg0 + (revMode == LoopXFade::beforeWrap ? revXf : 0.0) && (revMode != LoopXFade::afterWrap || hi < lg1 - revXf));
            if (wrap)
                inside = inside && (! lp.mirrorFwd || lo >= lg0 + lp.fwdXf) && (! lp.mirrorRev || hi < lg1 - lp.revXf);
            const double step = step0 * read.invScale;
            if (inside && std::fabs (step) <= kRunMaxStep)
            {
                const auto run = read.stereo ? plainRun<true> : plainRun<false>;
                float w0 = 0.0f;
                if (g.windowLine > 0)   // the value the last run ended with, when the grain played on from there
                    w0 = g.windowAge == gAge ? g.windowAt : windowKernel (win, static_cast<float> (gAge) * win.invLength);
                for (int done = 0; done < groups; done += kRunGroups)
                {
                    const int now = std::min (kRunGroups, groups - done);
                    run (read, gPos * read.invScale, step, win, gAge, g.windowLine, gl, gr, now, w0, left + i, right + i);
                    gPos += static_cast<double> (8 * now) * step0;
                    gAge += 8 * now;
                    i += 8 * now;
                }
                g.windowAt = w0;
                g.windowAge = gAge;
            }
        }
#endif

#if SB_GRAIN_NEON
        // Four samples of a grain that the kernel above does not take (rate modulation, phase distortion, pointwise warp, loop wrap or crossfade): the operations of the loop below,
        // four lanes at a time. The positions stay one after the other; false where the four do not share the mip level and the direction or a tap leaves the data: nothing is written then.
        double rateLo = 1.0, rateHi = 0.0;   // the rates that have the mip level rateMip (none before the first is looked up)
        int rateMip = 0;
        const auto four = [&] () noexcept
        {
            double q = gPos, at[4];
            int mip = curMip, direction = 0;
            for (int k = 0; k < 4; ++k)
            {
                double step = step0;
                if (stepMod != nullptr)
                {
                    step += static_cast<double> (stepMod[i + k]);
                    const double rate = std::fabs (step);
                    int m = rateMip;
                    if (! (rate > rateLo && rate <= rateHi))
                    {
                        m = mipFor (smp, rate);
                        if (k == 0)
                        {
                            rateMip = m;
                            rateLo = m > 0 ? static_cast<double> (1 << (m - 1)) : -1.0;
                            rateHi = m >= smp.numMipLevels - 1 ? std::numeric_limits<double>::infinity() : static_cast<double> (1 << m);
                        }
                    }
                    if (k == 0)
                        mip = m;
                    else if (m != mip)
                        return false;
                }
                const int way = step > 0.0 ? 1 : (step < 0.0 ? -1 : 0);
                if (k == 0)
                    direction = way;
                else if (xfadeActive && way != direction)
                    return false;
                if (wrap && foldAtMarker (lp, step0, step, q))
                    return false;   // the grain turns round: sample by sample
                at[k] = q;
                q += step;
            }
            if (mip != curMip)
            {
                curMip = mip;
                read.set (smp, curMip);
            }
            FourReads main, other;
            float a[4], b[4];
            uint32_t fading[4] = { 0, 0, 0, 0 };
            bool fade = false;
            const bool mayFade = (direction > 0 ? fwdMode : (direction < 0 ? revMode : LoopXFade::none)) != LoopXFade::none
                || (direction < 0 ? lp.mirrorFwd : (direction > 0 && lp.mirrorRev));
            bool before = false;
            for (int k = 0; k < 4; ++k)
            {
                const double shift = p.shift != nullptr ? p.shift[i + k] : 0.0;
                if (! main.set (read, k, shift + at[k]))
                    return false;
                double second = shift + at[k];
                a[k] = b[k] = 0.0f;
                if (mayFade)
                {
                    const LoopFade f = loopFadeAt (lp, direction, at[k]);
                    before = f.beforeWrap;
                    if (f.on)
                    {
                        a[k] = f.own;
                        b[k] = f.other;
                        fading[k] = 0xffffffffu;
                        fade = true;
                        second = shift + at[k] + f.offset;
                    }
                }
                if (mayFade && ! other.set (read, k, second))
                    return false;
            }
            float32x4_t w, sl, sr;
            windowKernelN<1> (win, gAge, 1, &w);
            main.get (read.stereo, sl, sr);
            if (fade)
            {
                float32x4_t al, ar;
                other.get (read.stereo, al, ar);
                const float32x4_t va = vld1q_f32 (a), vb = vld1q_f32 (b);
                const uint32x4_t in = vld1q_u32 (fading);
                // beforeWrap: the grain's own read fades out; afterWrap: it fades in
                const float32x4_t ml = before ? vaddq_f32 (vmulq_f32 (sl, va), vmulq_f32 (al, vb)) : vaddq_f32 (vmulq_f32 (al, va), vmulq_f32 (sl, vb));
                const float32x4_t mr = before ? vaddq_f32 (vmulq_f32 (sr, va), vmulq_f32 (ar, vb)) : vaddq_f32 (vmulq_f32 (ar, va), vmulq_f32 (sr, vb));
                sl = vbslq_f32 (in, ml, sl);
                sr = vbslq_f32 (in, mr, sr);
            }
            if (shaped)
            {
                float l[4], rr[4];
                vst1q_f32 (l, sl);
                vst1q_f32 (rr, sr);
                for (int sIdx = 0; sIdx < 2; ++sIdx)
                    if (p.shapeType[sIdx] >= 0 && p.shapeAmount[sIdx] > 0.0f)
                        for (int k = 0; k < 4; ++k)
                        {
                            l[k] = p.shapeFn (p.shapeType[sIdx], l[k], g.warpAmount[sIdx]);
                            rr[k] = p.shapeFn (p.shapeType[sIdx], rr[k], g.warpAmount[sIdx]);
                        }
                sl = vld1q_f32 (l);
                sr = vld1q_f32 (rr);
            }
            vst1q_f32 (left + i, vaddq_f32 (vld1q_f32 (left + i), vmulq_n_f32 (vmulq_f32 (sl, w), gl)));
            vst1q_f32 (right + i, vaddq_f32 (vld1q_f32 (right + i), vmulq_n_f32 (vmulq_f32 (sr, w), gr)));
            gPos = q;
            gAge += 4;
            i += 4;
            return true;
        };
#endif

        while (i < end)
        {
#if SB_GRAIN_NEON
            if (vectors_ && end - i >= 4 && four())
                continue;
#endif
            const float x = static_cast<float> (gAge) * win.invLength;
            const float w = windowKernel (win, x);
            double step = step0;
            double rate = rate0;
            if (stepMod != nullptr)
            {
                step += static_cast<double> (stepMod[i]);
                rate = std::fabs (step);
                const int newMip = mipFor (smp, rate);
                if (newMip != curMip)
                {
                    curMip = newMip;
                    read.set (smp, curMip);
                }
            }
            if (wrap && foldAtMarker (lp, step0, step, gPos))
            {
                step0 = -step0;
                step = stepMod != nullptr ? step0 + static_cast<double> (stepMod[i]) : step0;
            }
            const double shift = p.shift != nullptr ? p.shift[i] : 0.0;
            float sl, sr;
            read.read (shift + gPos, sl, sr);
            if (xfadeActive)
            {
                const LoopFade fade = loopFadeAt (lp, step > 0.0 ? 1 : (step < 0.0 ? -1 : 0), gPos);
                if (fade.on)
                {
                    float al, ar;
                    read.read (shift + gPos + fade.offset, al, ar);
                    sl = fade.mix (sl, al);
                    sr = fade.mix (sr, ar);
                }
            }
            if (shaped)
                for (int sIdx = 0; sIdx < 2; ++sIdx)
                    if (p.shapeType[sIdx] >= 0 && p.shapeAmount[sIdx] > 0.0f)
                    {
                        sl = p.shapeFn (p.shapeType[sIdx], sl, g.warpAmount[sIdx]);
                        sr = p.shapeFn (p.shapeType[sIdx], sr, g.warpAmount[sIdx]);
                    }
            left[i] += sl * w * gl;
            right[i] += sr * w * gr;
            gPos += step;
            ++gAge;
            ++i;
        }
        g.pos = gPos;
        g.inc = step0;
        g.age = gAge;
        if (gAge >= g.length)
            g.active = false;
        }
    }
    return any;
}

void clampFinite (float* a, int n, bool neon) noexcept
{
    int i = 0;
#if SB_GRAIN_NEON
    if (neon)
    {
        const float32x4_t vhi = vdupq_n_f32 (16.0f), vlo = vdupq_n_f32 (-16.0f);
        for (; i + 4 <= n; i += 4)
        {
            const float32x4_t x = vld1q_f32 (a + i);
            const uint32x4_t finite = neoncmp::absLt (x, std::numeric_limits<float>::infinity());   // false for infinity and NaN
            const float32x4_t c = vminq_f32 (vmaxq_f32 (x, vlo), vhi);
            vst1q_f32 (a + i, vreinterpretq_f32_u32 (vandq_u32 (vreinterpretq_u32_f32 (c), finite)));
        }
    }
#else
    (void) neon;
#endif
    // Bit-pattern fast path (0x41800000 == 16.0f): bit-identical for all 2^32 floats, skips VFP flag stalls and redundant stores in normal range.
    for (; i < n; ++i)
    {
        uint32_t u;
        std::memcpy (&u, a + i, 4);
        const uint32_t mag = u & 0x7fffffffu;
        if (mag <= 0x41800000u)
            continue;
        a[i] = (mag < 0x7f800000u) ? ((u >> 31) != 0u ? -16.0f : 16.0f) : 0.0f;
    }
}

void GranularVoice::process (const GrainParams& p, float* left, float* right, int numFrames, const float* stepMod, float* tapLeft, float* tapRight) noexcept
{
    if (numFrames <= 0 || left == nullptr || right == nullptr)
        return;
    std::fill (left, left + numFrames, 0.0f);
    std::fill (right, right + numFrames, 0.0f);
    const bool tap = tapLeft != nullptr && tapRight != nullptr;
    if (tap)
    {
        std::fill (tapLeft, tapLeft + numFrames, 0.0f);
        std::fill (tapRight, tapRight + numFrames, 0.0f);
    }
    if (! active_ || sample_ == nullptr || ! sample_->isValid())
    {
        active_ = false;
        return;
    }

    const double period = std::floor (std::max (1.0, sampleRate_ / std::max (0.01, static_cast<double> (p.densityHz))));
    if (p.manual && ! reference_)
    {
        // the head does not move: the spawns are found from the timer (it falls by exactly 1 per sample, so a spawn comes at the sample where it reaches 0) instead of one test per sample
        head_ = std::min (p.regionLo, p.regionHi) + std::fabs (static_cast<double> (p.regionHi) - static_cast<double> (p.regionLo)) * clamp01 (p.position);
        int i = 0;
        while (i < numFrames)
        {
            const double left = spawnTimer_ - static_cast<double> (numFrames - i);
            if (left > 0.0)
            {
                spawnTimer_ = left;
                break;
            }
            const int at = spawnTimer_ <= 1.0 ? 0 : static_cast<int> (std::ceil (spawnTimer_)) - 1;   // the sample (counted from i) at which the timer has fallen to 0 or below
            spawnTimer_ -= static_cast<double> (at + 1);
            spawn (p, i + at, 0, head_);
            spawnTimer_ += period;
            i += at + 1;
        }
    }
    else if (p.manual || ! headDone_)
    {
        HeadStep hs;   // (nothing it reads changes while the block runs)
        if (! p.manual)
            hs = headStep (p);
        for (int i = 0; i < numFrames; ++i)
        {
            if (p.manual)
                head_ = std::min (p.regionLo, p.regionHi) + std::fabs (static_cast<double> (p.regionHi) - static_cast<double> (p.regionLo)) * clamp01 (p.position);
            else
                advanceHead (p, hs);
            if (headDone_ && ! p.manual)
                break;
            spawnTimer_ -= 1.0;
            if (spawnTimer_ <= 0.0)
            {
                spawn (p, i, 0, head_);
                spawnTimer_ += period;
            }
        }
    }

    const auto render = reference_ || sample_->numFrames > (int64_t { 1 } << 29)   // (the kernel counts frames with 32 bit integers)
        ? &GranularVoice::renderGrainsReference : &GranularVoice::renderGrains;
    if (tap && followed_ >= 0)
    {
        Grain one = grains_[followed_];   // a copy: the cloud itself plays on from where it is
        one.gl = one.tapL;
        one.gr = one.tapR;
        (this->*render) (&one, 1, p, tapLeft, tapRight, numFrames, stepMod);
    }
    const bool any = (this->*render) (grains_, kMaxGrains, p, left, right, numFrames, stepMod);

    if (any)
    {
        clampFinite (left, numFrames, SB_GRAIN_NEON != 0);
        clampFinite (right, numFrames, SB_GRAIN_NEON != 0);
    }
    if (! any && headDone_ && ! p.manual)
        active_ = false;
}
} // namespace granular
} // namespace synthyboy
