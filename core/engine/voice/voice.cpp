// SynthyBoy - engine: the voice.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "voice.h"
#include "synthyboy/mixer_routing.h"
#include "synthyboy/env_curve.h"
#include "filter_span.h"
#include "filter_setup.h"
#include "osc_options.h"
#include "../env_lfo/lfo_eval.h"
#include "../dsp/simd.h"
#include "../dsp/section_timing.h"

#include <cstring>

namespace synthyboy
{
namespace synth
{
namespace
{

// Wavetable gain measured on a constant cycle before the unity-DC output filter.
constexpr float wavetableLevelGain = 1.00667108f;

/** The whole steps a modulation of `depth` (1 = the full range) adds to a stepped knob of the values 0 .. last that stands at `own`: the knob is at own / last of its range, and the moved place x is
    read back as min (last, floor ((last + 1) x)), the conversion of the VST 3 stepped parameters (docs/dsp-knowledge/voice-control.md). */
inline float steppedMove (float own, float depth, float last) noexcept
{
    const float n = std::clamp (own, 0.0f, last), x = std::clamp (n / last + depth, 0.0f, 1.0f);
    return std::min (last, std::floor ((last + 1.0f) * x)) - n;
}

/** The transpose with its octave and its semitone modulation (10 = the full range: -4 .. 4 octaves, -12 .. 12 semitones). */
inline float movedTranspose (float transpose, float octaves, float semitones) noexcept
{
    if (octaves == 0.0f && semitones == 0.0f)
        return transpose;
    const float octave = std::trunc (transpose * (1.0f / 12.0f));
    return transpose + (octaves != 0.0f ? 12.0f * steppedMove (octave + 4.0f, octaves * 0.1f, 8.0f) : 0.0f)
         + (semitones != 0.0f ? steppedMove (transpose - 12.0f * octave + 12.0f, semitones * 0.1f, 24.0f) : 0.0f);
}

/** The unison voices of a wavetable oscillator under the cap of the tier. With keepParity an oscillator keeps its parity when capped above two: even counts
    stay even (paired stereo voices with intra-channel beating at wide spread) and odd counts stay odd (preserving the centre voice without extra CPU under cap 4). */
inline int cappedUnisonVoices (int raw, int maxUnison, bool keepParity) noexcept
{
    int v = std::clamp (raw, 1, std::max (1, maxUnison));
    if (keepParity && v < raw && v > 2 && ((raw ^ v) & 1) != 0)
        --v;
    return v;
}

/** The groups of keys whose derived settings the voice keeps (bit k of Voice::touchedGroups () = group k): the envelopes, the LFOs, the random LFOs, the oscillators, the
    noise and the filters; 0 = every other key. */
enum ParamGroup : int { kGroupOther = 0, kGroupEnv = 1, kGroupLfo = 7, kGroupRlfo = 17, kGroupOsc = 21, kGroupNoise = 25, kGroupFilter = 26, kGroupRlfoHigh = 28, kNumGroups = 29 };   // kGroupRlfoHigh: the random LFOs 5 .. 10 together
static_assert (kNumGroups <= 32, "the groups are bits of a 32 bit mask");

constexpr int rlfoGroup (int r) noexcept { return r < 4 ? kGroupRlfo + r : kGroupRlfoHigh; }

/** The index of a group in TickGlobals::controlEpochs: the envelopes, LFOs and random LFOs, then the shared one of the random LFOs 5 .. 10. */
constexpr int epochSlot (int group) noexcept { return group == kGroupRlfoHigh ? kGroupOsc - kGroupEnv : group - kGroupEnv; }

/** The group of every parameter index, built once (Voice::prepare: never on the audio thread). The index structs of param_index.h hold only `int` fields. */
const uint8_t* paramGroups() noexcept
{
    static const std::vector<uint8_t> table = []
    {
        std::vector<uint8_t> t (paramCount(), static_cast<uint8_t> (kGroupOther));
        auto mark = [&t] (const void* idxStruct, size_t bytes, int group)
        {
            const int* f = static_cast<const int*> (idxStruct);
            for (size_t i = 0; i < bytes / sizeof (int); ++i)
                if (f[i] >= 0 && static_cast<size_t> (f[i]) < t.size())
                    t[static_cast<size_t> (f[i])] = static_cast<uint8_t> (group);
        };
        static_assert (sizeof (EnvIdx) % sizeof (int) == 0 && sizeof (LfoIdx) % sizeof (int) == 0 && sizeof (RlfoIdx) % sizeof (int) == 0 && sizeof (OscIdx) % sizeof (int) == 0
                       && sizeof (NoiseIdx) % sizeof (int) == 0 && sizeof (FilterIdx) % sizeof (int) == 0, "int fields only");
        const ParamIndex& pi = paramIndex();
        for (int e = 0; e < 6; ++e)
            mark (&pi.env[e], sizeof (EnvIdx), kGroupEnv + e);
        for (int l = 0; l < 10; ++l)
            mark (&pi.lfo[l], sizeof (LfoIdx), kGroupLfo + l);
        for (int r = 0; r < kNumRlfos; ++r)
            mark (&pi.rlfo[r], sizeof (RlfoIdx), rlfoGroup (r));
        for (int o = 0; o < 4; ++o)
        {
            mark (&pi.osc[o], sizeof (OscIdx), kGroupOsc + o);
            mark (libKeys (o).idx, sizeof (LibKeys::idx), kGroupOsc + o);
        }
        mark (&pi.noise, sizeof (NoiseIdx), kGroupNoise);
        const int noiseFilter = findParamIndex (hashKey ("noise.filter"));
        mark (&noiseFilter, sizeof (int), kGroupNoise);
        for (int f = 0; f < 2; ++f)
            mark (&pi.filter[f], sizeof (FilterIdx), kGroupFilter + f);
        return t;
    }();
    return table.data();
}

inline uint32_t controlEpoch (const TickGlobals& g, int group) noexcept
{
    const auto epoch = g.controlEpochs[epochSlot (group)];
    return epoch != 0 ? epoch : g.baseEpoch;
}
} // namespace

void TickGlobals::invalidateAllControls() noexcept
{
    for (auto& epoch : controlEpochs)
        if (++epoch == 0)
            ++epoch;
}

void TickGlobals::invalidateControl (size_t parameter) noexcept
{
    static_assert (sizeof (controlEpochs) / sizeof (uint32_t) == kGroupOsc - kGroupEnv + 1);
    {
        const int group = paramGroups()[parameter];
        if ((group >= kGroupEnv && group < kGroupOsc) || group == kGroupRlfoHigh)
        {
            auto& epoch = controlEpochs[epochSlot (group)];
            if (++epoch == 0)
                ++epoch;
        }
    }
}

/** Per parameter index, the OscField groups its value reaches. 0 for a key of an oscillator that fillOscPart () does not read (the period reads it itself); kOfAll for a key of an
    oscillator that no group claims, so that a key added later without a group refreshes everything instead of nothing. Built once (Voice::prepare: never on the audio thread). */
const uint16_t* oscFieldMasks() noexcept
{
    static const std::vector<uint16_t> table = []
    {
        const ParamIndex& pi = paramIndex();
        std::vector<uint16_t> assigned (paramCount(), 0), t (paramCount(), 0);
        auto add = [&assigned] (int idx, uint32_t m)
        {
            if (idx >= 0 && static_cast<size_t> (idx) < assigned.size())
                assigned[static_cast<size_t> (idx)] = static_cast<uint16_t> (assigned[static_cast<size_t> (idx)] | m);
        };
        std::vector<int> ignored;
        for (int o = 0; o < 4; ++o)
        {
            const OscIdx& oi = pi.osc[o];
            const LibKeys& lk = libKeys (o);
            for (int idx : { oi.destination, oi.filterBlend, oi.bus1Send, oi.bus2Send, oi.env })
                add (idx, kOfRoute);
            add (oi.wavetable, kOfWt);
            for (int idx : { oi.pitchTrack, oi.bendTrack, oi.fixedPitch, oi.pitchCoarse, oi.octaveMod, oi.semitoneMod, oi.transposeSnap, oi.transpose, oi.tune, lk.idx[lk_pitchMode], lk.idx[lk_ratioSrc] })
                add (idx, kOfPitch);
            for (int idx : { oi.frame, oi.frameSpread })
                add (idx, kOfFrame);
            for (int idx : { oi.level, oi.pan })
                add (idx, kOfLevel);
            for (int idx : { oi.uniVoices, oi.uniDetune, oi.uniRange, oi.uniCurve, oi.uniStack, oi.uniStackRepeat, oi.uniMode, oi.uniSpread, oi.uniBlend })
                add (idx, kOfUni);
            for (int idx : { oi.warpType, oi.warpAmount, oi.warpPhase, oi.warpSpread, oi.warp2Type, oi.warp2Amount, oi.warp2Phase, oi.warp2Spread })
                add (idx, kOfWarp);
            for (int k : { lk_morphType, lk_morphAmount, lk_morphSpread, lk_smooth, lk_remapOn, lk_remapSlot, lk_remapRise, lk_remapFall })
                add (lk.idx[k], kOfMorph);
            for (int i = 0; i < kLibKeyCount; ++i)
                add (lk.idx[i], kOfLib);
            // the keys the part does not read (the period reads them itself, with the delta of the period)
            for (int idx : { oi.on, oi.type, oi.phase, oi.randomPhase, oi.keyLow, oi.keyHigh, oi.velLow, oi.velHigh, oi.keyFold, oi.keyWarp, oi.phaseMemory, oi.lowestOnly })
                ignored.push_back (idx);
            // every other key of the oscillator: the whole part
            const int* f = reinterpret_cast<const int*> (&oi);
            for (size_t i = 0; i < sizeof (OscIdx) / sizeof (int); ++i)
                if (f[i] >= 0 && static_cast<size_t> (f[i]) < t.size())
                    t[static_cast<size_t> (f[i])] = static_cast<uint16_t> (kOfAll);
            for (int i = 0; i < kLibKeyCount; ++i)
                if (lk.idx[i] >= 0 && static_cast<size_t> (lk.idx[i]) < t.size())
                    t[static_cast<size_t> (lk.idx[i])] = static_cast<uint16_t> (kOfAll);
        }
        for (int idx : ignored)
            if (idx >= 0 && static_cast<size_t> (idx) < t.size())
                t[static_cast<size_t> (idx)] = 0;
        for (size_t i = 0; i < t.size(); ++i)
            if (assigned[i] != 0)
                t[i] = assigned[i];
        return t;
    }();
    return table.data();
}

/** Bit k: some slot of the last evaluation touched a key of group k (the list of touched keys, and the pad pressure layer on the Filter 1 cutoff). A full list (it cannot be: one entry
    per slot) counts as every group. */
uint32_t Voice::touchedGroups() const noexcept
{
    if (numTouched >= kNumModSlots)
        return ~0u;
    uint32_t m = padCutTouched ? (1u << kGroupFilter) : 0u;
    for (int i = 0; i < numTouched; ++i)
        m |= 1u << groupOf[touched[i]];
    return m;
}

void Voice::prepare (double sampleRate, int maxUnison, MorphScratch* sharedMorph, bool deferPoolAllocs)
{
    for (auto& ls : lfoSet)
        ls.ok = false;
    rlfo.resize (kNumRlfos);
    rlfoR.resize (kNumRlfos);
    rlfoSet.assign (kNumRlfos, RlfoSettings {});
    for (auto& op : oscPart)
        op.ok = false;
    sr = sampleRate;
    noiseColourK = makeNoiseColour (sampleRate); // the constants of the noise colours for this rate (dsp/noise_coeff.h)
    groupOf = paramGroups();
    oscFieldMask = oscFieldMasks();   // built here, never on the audio thread
    pidx = &paramIndex();
    for (int o = 0; o < 4; ++o)
        libk[o] = &libKeys (o);
    laws = &destLawOf (0);
    infos = paramTable();
    noiseFilterKey = findParamIndex (hashKey ("noise.filter"));
    mod.assign (paramCount(), 0.0f);
    modR.assign (paramCount(), 0.0f);
    modP = mod.data();
    modRP = modR.data();
    filt[0].prepare (sampleRate, !deferPoolAllocs, !deferPoolAllocs, !deferPoolAllocs);
    filt[1].prepare (sampleRate, !deferPoolAllocs, !deferPoolAllocs, !deferPoolAllocs);
    if (sharedMorph != nullptr)
        voiceMorphScratch.reset();
    else if (!voiceMorphScratch)
        voiceMorphScratch = std::make_unique<MorphScratch>();
    MorphScratch* const morphScratch = sharedMorph != nullptr ? sharedMorph : voiceMorphScratch.get();
    for (int o = 0; o < 4; ++o)
    {
        osc[o].prepareMorph (morphScratch, maxUnison, !deferPoolAllocs);
        if (lib[o])
            lib[o]->prepare (sampleRate, maxUnison, deferPoolAllocs ? 0 : LibOsc::kAllTypesMask);
        else if (!deferPoolAllocs)
        {
            lib[o] = std::make_unique<LibOsc>();
            lib[o]->prepare (sampleRate, maxUnison, LibOsc::kAllTypesMask);
        }
    }
    noiseSv.prepare (sampleRate, 64);
}

void Voice::ensureLibType (int oscIdx, int type, double sampleRate, int maxUnison)
{
    const uint8_t bit = LibOsc::typeBit (type);
    if (bit == 0)
        return;
    if (!lib[oscIdx])
    {
        lib[oscIdx] = std::make_unique<LibOsc>();
        lib[oscIdx]->prepare (sampleRate, maxUnison, bit);
    }
    else if (!lib[oscIdx]->hasType (type))
    {
        lib[oscIdx]->prepareTypes (bit);
    }
}

void Voice::adoptLib (int oscIdx, std::unique_ptr<LibOsc>&& slot) noexcept
{
    if (!lib[oscIdx] && slot)
        lib[oscIdx] = std::move (slot);
}

void Voice::adoptLibPayload (int oscIdx, LibOsc::TypePayload&& p) noexcept
{
    if (lib[oscIdx])
        lib[oscIdx]->adoptTypePayload (std::move (p));
}

void Voice::ensureFilterResources (int f, bool needComb, bool needDelays, bool needModels)
{
    if (needModels && !filt[f].hasModels())
        filt[f].adoptModels (FilterUnit::makeModels (sr));
    if (needComb && !filt[f].hasCoreComb())
        filt[f].ensureCoreComb();
    if (needDelays && !filt[f].hasDelays())
        filt[f].adoptDelays (FilterUnit::makeDelays());
}

namespace
{
/** The sources with a value per stereo lane. */
const SourceMask kLaneInputs = []
{
    SourceMask m;
    m.set (kSrcStereo);
    for (int l = 0; l < 10; ++l)
        m.set (static_cast<size_t> (srcLfo (l))).set (static_cast<size_t> (srcLfoY (l)));
    for (int r = 0; r < kNumRlfos; ++r)
        m.set (static_cast<size_t> (srcRlfo (r))).set (static_cast<size_t> (srcRlfoY (r)));
    return m;
}();

inline bool lfoRead (const TickGlobals& g, int l) noexcept { return g.usedSources.test (static_cast<size_t> (srcLfo (l))) || g.usedSources.test (static_cast<size_t> (srcLfoY (l))); }
} // namespace

/** A random LFO of the voice at the first tick of a note. Retrigger starts it anew. With Free-run the steps fall on the shared clock and the values are the voice's own: they go on over the
    notes and the silence between them, so an attractor makes up for the time since it last ran (at most two cycles: its place after a long silence is arbitrary). */
void Voice::startRandomLfo (int r, int style, int syncType, const TickGlobals& g) noexcept
{
    const bool freeRun = syncType == 1, attractor = style == 3 || style == 4;
    const double now = g.rlfoCycles != nullptr ? g.rlfoCycles[r] : 0.0;
    if (!freeRun || !rlfoStarted[r])
    {
        const float units = freeRun && attractor ? freeAttractorStartAt (style, g.rlfoUnits, r) : 0.0f;
        rlfo[r].seed (noteSerial * 101u + static_cast<uint32_t> (r) * 13u + 3u);
        rlfoR[r].seed (noteSerial * 211u + static_cast<uint32_t> (r) * 29u + 7u);
        rlfo[r].setAttractorClock (units, 0.0f);
        rlfoR[r].setAttractorClock (units, 0.0f);
    }
    else if (attractor)
        for (float left = static_cast<float> (std::clamp (now - rlfoSeen[r], 0.0, 2.0)); left > 0.0f; left -= 0.25f)
        {
            rlfo[r].advance (style, std::min (left, 0.25f));
            if (rlfoSet[r].stereo)
                rlfoR[r].advance (style, std::min (left, 0.25f));
        }
    if (freeRun && !attractor)
    {
        const float at = static_cast<float> (now - std::floor (now));
        rlfo[r].startAt (at);
        rlfoR[r].startAt (at);
    }
    rlfoStarted[r] = true;
}

void Voice::reset() noexcept
{
    std::fill (std::begin (rlfoStarted), std::end (rlfoStarted), false);
    setActive (false);
    released = false;
    ampPreFiltered = false;
    voiceZeroOutput = false;
    for (auto& e : env)
        e.kill();
    filt[0].reset();
    filt[1].reset();
    clearMod();
    outL = outR = 0.0f;
    for (int tg = 0; tg < 4; ++tg)
    {
        lastBusL[tg] = 0.0f;
        lastBusR[tg] = 0.0f;
        declickL[tg] = 0.0f;
        declickR[tg] = 0.0f;
    }
    declickPos = 0;
    killFading = false;
    killElapsed = 0.0f;
    renderedSinceStart_ = false;
    lastLevel = 0.0f;
    for (auto& l : lib)
        if (l)
            l->invalidatePeriod();
}

void Voice::clearMod() noexcept
{
    for (int i = 0; i < numTouched; ++i)
    {
        mod[static_cast<size_t> (touched[i])] = 0.0f;
        modR[static_cast<size_t> (touched[i])] = 0.0f;
    }
    numTouched = 0;
    if (padCutTouched) // the pad pressure layer is kept out of `touched`: the envelope cache reads that list as "the patch is modulated"
    {
        mod[static_cast<size_t> (padCutIdx)] = 0.0f;
        modR[static_cast<size_t> (padCutIdx)] = 0.0f;
        padCutTouched = false;
    }
}

/** The gain of a level knob (percent): its square, 75 % is -5 dB. */
static inline float levelGain (float percent) noexcept
{
    const float k = std::max (0.0f, percent * 0.01f);
    return k * k;
}

/** The gain of a bus send knob (percent): its cube. */
static inline float sendGain (float percent) noexcept
{
    const float k = std::max (0.0f, percent * 0.01f);
    return k * k * k;
}

float Voice::modulatedSlow (int idx, float b, float d) const noexcept
{
    const auto& filters = pidx->filter;
    {
        // the levels (oscillators, noise) and the bus sends stop at the end of the knob
        bool stops = idx == pidx->noise.level || idx == pidx->noise.bus1Send || idx == pidx->noise.bus2Send;
        for (int o = 0; o < 4 && !stops; ++o)
            stops = idx == pidx->osc[o].level || idx == pidx->osc[o].bus1Send || idx == pidx->osc[o].bus2Send;
        for (int f = 0; f < 2 && !stops; ++f)
            stops = idx == filters[f].bus1Send || idx == filters[f].bus2Send;
        if (stops)
        {
            const float knob = std::max (b * 0.01f, 0.0f);
            return 100.0f * std::max (0.0f, std::min (knob + d, std::max (knob, 1.0f)));
        }
        // the portamento time is the fifth root of its fraction of the 8 s range (measured: a slot at 1 .. 40 percent on a base of 0.7 s gives 0.76 .. 8 s); the sum of the knob and its modulation stops at the knob ends
        if (idx == pidx->master.portTime)
        {
            const float top = infos[idx].max;
            const float knob = std::pow (std::clamp (b / top, 0.0f, 1.0f), 0.2f);
            return top * std::pow (clamp01 (knob + d), 5.0f);
        }
        // the Fine knob of an oscillator is a +-100 cent knob: the sum of the knob and its modulation stops at the knob end (unipolar 100 percent of a half scale source reaches +100 cents)
        for (int o = 0; o < 4; ++o)
            if (idx == pidx->osc[o].tune)
                return std::clamp (modMemo.value (idx, infos[idx], laws[idx], b, d, (gl->economy & kEconomyMath) != 0), infos[idx].min, infos[idx].max);
        // the unison detune is the square of its knob, and the modulation moves the knob
        for (int o = 0; o < 4; ++o)
            if (idx == pidx->osc[o].uniDetune)
            {
                const float c = clamp01 (std::sqrt (std::max (b * 0.01f, 0.0f)) + d * 0.1f);
                return 100.0f * c * c;
            }
    }
    if (idx == filters[0].level || idx == filters[1].level)
    {
        const auto& info = infos[idx];
        const float knob = b <= info.min ? 0.0f : 0.5f * std::pow (10.0f, b / 40.0f);
        const float moved = clamp01 (knob + d);
        return moved > 0.0f ? std::clamp (40.0f * std::log10 (2.0f * moved), info.min, info.max) : info.min;
    }
    return modMemo.value (idx, infos[idx], laws[idx], b, d, (gl->economy & kEconomyMath) != 0);
}

/** A source through its curve; with `glide` (curve.velocity.legato / curve.note.legato) a change of the target after a legato note-on moves to it with the one pole time constant
    master.portamento.time (coefficient 1 - exp (-dt / time)); a new note starts at the target. */
float Voice::curvedSource (float x, const CompiledModCurve* curve, float& state, bool glide, float dt, float portSeconds) noexcept
{
    float target = x;
    if (curve != nullptr && curve->present)
        target = std::clamp (shapes::ShapeData::evaluateTable (curve->table.data(), curve->table.size(), clamp01 (x)), 0.0f, 1.0f);
    if (!glide || curveFresh || portSeconds <= 1.0e-4f)
        state = target;
    else
    {
        if (curveCoefDt != dt || curveCoefPort != portSeconds)
        {
            curveCoefDt = dt;
            curveCoefPort = portSeconds;
            curveCoef = 1.0f - std::exp (-dt / portSeconds);
        }
        state += (target - state) * curveCoef;
    }
    return state;
}

void Voice::captureNoisePlayback (NoisePlayback& playback) const noexcept
{
    if (!noiseUseSample)
        return;
    playback.loop = noiseSv.loopPlayback();
}

void Voice::continueNoisePlayback (const NoisePlayback& playback) noexcept
{
    if (noiseUseSample)
        noiseSv.continueLoop (playback.loop);
}

void Voice::start (const NoteStart& n, float lastOutL, float lastOutR) noexcept
{
    float carriedEnv[6] = {};
    // the voice of a mono patch goes on under a new note: its envelopes attack from where they are, its filters keep their state, and nothing is faded out
    const bool goesOn = n.envFromCurrent && active;
    if (goesOn)
        for (int i = 0; i < 6; ++i)
            carriedEnv[i] = env[i].current();
    setActive (true);
    released = false;
    ampPreFiltered = false;
    killFading = false;
    killElapsed = 0.0f;
    renderedSinceStart_ = false;
    keyNum = n.key;
    played = n.playedKey >= 0 ? n.playedKey : n.key;
    tunedKey = tuneTrack = n.tunedNote;
    chan = n.channel;
    id = n.noteId;
    noteSerial = n.serial;
    vel = n.velocity;
    curveFresh = true;
    releaseVel = 0.0f;
    tuneExpr = 0.0f;
    polyPressure = 0.0f;
    smoothedPressure = 0.0f;
    slide = 0.0f;
    exprX = 0.0f;
    rng.seed (n.serial * 31u + static_cast<uint32_t> (n.key) * 7u + 1u);
    noiseRng.seed (n.serial * 17u + 5u);
    sequence = n.sequence;
    {
        Rng vr;
        int i = 0;
        const auto draw = [&] () noexcept { vr.seed (n.sequence * 2654435761u + static_cast<uint32_t> (i++) * 40503u + 17u); return vr.bi(); };
        for (auto& v : vcRand.pan) v = draw();
        for (auto& v : vcRand.detune) v = draw();
        for (auto& v : vcRand.env) v = draw();
        for (auto& v : vcRand.cutoff) v = 0.5f * draw() - 0.5f;   // only ever closes the filter
    }
    randomPerNote = rng.uni();
    rand2 = rng.uni();
    randDiscrete = static_cast<float> (rng.next() % 8u) / 7.0f;
    altParity = static_cast<int16_t> (~n.serial & 1u); // the first note has Alternate 1 on (measured)
    glideOffset = n.glide ? n.glideFromSemis - n.tunedNote : 0.0f;
    glideTime = -1.0f; // set at the first tick from the portamento parameters
    glideElapsed = 0.0f;
    lastSemis = n.tunedNote;
    for (int i = 0; i < kNumRlfos; ++i)
    {
        rlfoOut[i] = 0.0f;   // (the random LFOs start at the first tick: startRandomLfo)
    }
    retrigHigh = 0;
    for (int l = 0; l < 10; ++l)
    {
        lfoCore[l].restart();
        lfoAge[l] = 0.0f;
        lfoReadPos[l] = 0.0f;
        lfoSmoothL[l] = lfoSmoothR[l] = 0.0f;
        lfoSmoothYL[l] = lfoSmoothYR[l] = 0.0f;
        lfoOutY[l] = lfoOutYR[l] = 0.0f;
    }
    for (auto& g : noiseState)
        for (auto& x : g)
            x = 0.0f;
    for (auto& g : noiseFilt)
        for (auto& x : g)
            x = 0.0f;
    for (auto& g : noiseLp)
        for (auto& x : g)
            x = 0.0f;
    for (auto& e : env)
        e.noteOn();
    if (n.envFromCurrent)
        for (int i = 0; i < 6; ++i)
            env[i].noteOn (carriedEnv[i]);
    clearMod();
    for (auto& st : slotState)
        st = SlotState();
    voiceAge = 0.0f;
    syncedDelayTime = 0.0;
    tickCount = 0;
    envCacheValid = false;
    vcCacheValid = false;
    // A stolen voice may already have read this period's snapshot. Keep only the
    // keyed LFO and oscillator settings. The new note resets phases and modulation.
    for (bool& ok : envSetOk)
        ok = false;
    lfoSkipped = 0;
    ampPrev = ampCur = 0.0f;
    velGainPrev = velGain = 0.0f;
    std::fill (std::begin (srcLevel), std::end (srcLevel), 0.0f);
    declickL[0] = lastOutL;
    declickR[0] = lastOutR;
    for (int tg = 1; tg < 4; ++tg)
    {
        declickL[tg] = lastBusL[tg];
        declickR[tg] = lastBusR[tg];
    }
    bool anyDeclick = false;
    for (int tg = 0; tg < 4; ++tg)
        if (!goesOn && (declickL[tg] != 0.0f || declickR[tg] != 0.0f))
            anyDeclick = true;
    declickPos = anyDeclick ? 64 : 0;
    for (int o = 0; o < 4; ++o)
    {
        oscOutScalePrev[o] = oscOutScale[o] = 1.0f;
        ringNoiseAmount[o] = -1.0f;
        std::fill (std::begin (oscMod[o]), std::end (oscMod[o]), 0.0f);
        std::fill (std::begin (oscMono[o]), std::end (oscMono[o]), 0.0f);
    }
    for (auto& mono : extMono)
        std::fill (std::begin (mono), std::end (mono), 0.0f);
    for (auto& mod : extMod)
        std::fill (std::begin (mod), std::end (mod), 0.0f);
    // The fresh tick resets both filters after setting the new targets, before the first render (a mono voice that goes on keeps them).
    keepFilters = goesOn;
    if (! goesOn)   // the phases of a mono voice run on, so what its oscillators keep of the last samples runs on too: without it the output would drop to zero for the length of their filter
        for (auto& o : osc)
            o.clearState();
    for (auto& l : lib)
        if (l)
            l->resetForNote (goesOn);
    noiseBound = nullptr;
    for (int i = 0; i < 4; ++i)
        pitchTapOn[i] = false;
    voiceZeroOutput = false;
    fresh = true;
    startsCold = ! goesOn;
    startGlide = false;
    startAge = 0;
    std::fill (&startRest[0][0], &startRest[0][0] + 10, 0.0f);
}

/** Starts the sources of the fired retrigger inputs again: an envelope attacks from where it is (held again also after the key), an LFO that runs for the voice goes back to its
    start (not a free running or a shared mono one). Returns the oscillators (bit 0 .. 3) and the noise (bit 4) to restart in this period. */
unsigned Voice::retrigger (uint32_t fired, const TickGlobals& g) noexcept
{
    for (int e = 0; e < 6; ++e)
        if ((fired >> (kRetrigEnv1 + e) & 1u) != 0)
            env[e].noteOn (env[e].current());
    for (int l = 0; l < 10; ++l)
        if ((fired >> (kRetrigLfo1 + l) & 1u) != 0)
        {
            const LfoIdx& li = pidx->lfo[l];
            if (static_cast<int> (g.base[li.syncType] + 0.5f) == 1 || (li.mono >= 0 && g.base[li.mono] >= 0.5f))
                continue;
            lfoCore[l].restart();
            lfoAge[l] = 0.0f;
        }
    for (int r = 0; r < kNumRlfos; ++r)
        if ((fired >> (kRetrigRlfo1 + r) & 1u) != 0 && static_cast<int> (g.base[pidx->rlfo[r].syncType] + 0.5f) != 1)
            rlfoStarted[r] = false;
    return fired & 31u;
}

void Voice::legatoTo (const NoteStart& n) noexcept
{
    sequence = n.sequence;
    vcCacheValid = false;
    // the step of the voice control (vc.envFactor) follows `sequence`, which the all envelope cache key (epoch, tempo, nothing touched) does not hold: the next tick must
    // derive the settings again (the per envelope cache is keyed on the factor itself). The same for the code of the reference switch, which uses the same test.
    envCacheValid = false;
    glideOffset = (lastSemis - n.tunedNote);
    glideElapsed = 0.0f;
    glideTime = -1.0f;
    keyNum = n.key;
    played = n.playedKey >= 0 ? n.playedKey : n.key;
    tunedKey = tuneTrack = n.tunedNote;
    // envelopes with Retrigger listen to every note: they restart from their current value
    for (int i = 0; i < 6; ++i)
        if (envRetrig[i])
            env[i].noteOn (env[i].current());
    chan = n.channel;
    id = n.noteId;
    noteSerial = n.serial;
    if (!n.keepVelocity)
        vel = n.velocity;
    released = false;
}

void Voice::setAmpRampEnd (float stageLength) noexcept
{
    const double samplesLeft = std::max (0.0, stageLength - env[0].stageSeconds()) * gl->sampleRate;
    ampRampEnd = spanEnd;
    if (samplesLeft < spanEnd - ampRampStart)
        ampRampEnd = static_cast<uint8_t> (ampRampStart + static_cast<int> (std::lround (samplesLeft)));
}

void Voice::cutShort() noexcept
{
    release (0.0f);
    env[0].cutRelease (envCache[0].release);
}

void Voice::release (float velocity) noexcept
{
    if (!active || released)
        return;
    released = true;
    releaseVel = velocity;
    polyPressure = 0.0f;
    // tick() has calculated the envelope at the end of the period. On a
    // timed note-off, release from the level actually reached at
    // this sample and replace only the unrendered part of the amplitude ramp.
    if (gl != nullptr && !killFading
        && env[0].held() && nextControlSample < spanEnd)
    {
        if (nextControlSample >= ampRampEnd)
            ampPrev = ampCur;
        else
        {
            const float fraction = static_cast<float> (nextControlSample - ampRampStart) / static_cast<float> (ampRampEnd - ampRampStart);
            ampPrev = lerp (ampPrev, ampCur, fraction);
        }
        ampRampStart = nextControlSample;
        env[0].noteOff (ampPrev);
        setAmpRampEnd (env[0].releaseLength (envCache[0].release));
        ampCur = env[0].advance (envCache[0], (spanEnd - ampRampStart) / gl->sampleRate);
    }
    else
        env[0].noteOff();
    for (int i = 1; i < 6; ++i)
        env[i].noteOff();
    if (gl != nullptr)
        for (int o = 0; o < 4; ++o)
        {
            const int loopExitIdx = libk[o]->idx[lk_sLoopExit];
            if (lib[o])
                lib[o]->noteOff (loopExitIdx >= 0 && P (loopExitIdx) >= 0.5f);
        }
}

void Voice::kill() noexcept
{
    setActive (false);
    released = true;
    voiceZeroOutput = false;
    for (auto& e : env)
        e.kill();
    clearMod();
    outL = outR = 0.0f;
    std::fill (std::begin (lastBusL), std::end (lastBusL), 0.0f);
    std::fill (std::begin (lastBusR), std::end (lastBusR), 0.0f);
    lastLevel = 0.0f;
}

namespace
{
inline float evalLfoShapeFallback (int shape, float u, bool wrap, float swing, int dir, const CompiledShape* custom, const float* src, uint32_t seed) noexcept
{
    shapes::ShapeData local;
    return lfoShapeAt (shape, u, wrap, swing, dir, custom, src, local, seed);
}
} // namespace

float Voice::customShape (const CompiledShape& cs, float u) noexcept
{
    if (gl != nullptr && gl->shapeScratch != nullptr)
        return evaluateCustomShape (cs, src, *gl->shapeScratch, u);
    shapes::ShapeData local;
    return evaluateCustomShape (cs, src, local, u);
}

/** An LFO on a filter cutoff that jumps within this period (the middle of the period is not on the line between its ends) keeps its value at every sample for runFilter (): a ramp over the period
    would round the jump off. `pos` = the position at the end of the period, `step` = the cycles since its start, `value` = the value at the end, `plain` = neither smoothed nor fading. */
template <class ShapeAt>
void Voice::traceLfoJump (int l, const TickGlobals& g, float pos, float step, int frames, float value, bool wrap, bool plain, const ShapeAt& shapeAt) noexcept
{
    float moved = pos - lfoTracePos[l];
    lfoTracePos[l] = pos;
    if (! plain || fresh || g.matrix == nullptr || ((g.matrix->lfoToFilterCutoff() >> l) & 1u) == 0u || lfoTraces >= kLfoTraces || step <= 0.0f || step >= 1.0f)
        return;
    if (wrap)
        moved -= ffloor (moved);
    if (std::fabs (moved - step) >= 0.02f * step + 1.0e-5f)   // the position was set, or stands at the end of an envelope
        return;
    const auto at = [&] (float back) { return 2.0f * shapeAt (pos - back, wrap) - 1.0f; };
    const float start = at (step);
    if (std::fabs (at (0.5f * step) - 0.5f * (start + value)) <= 0.01f)
        return;
    float* const trace = lfoTrace[lfoTraces];
    trace[0] = start;
    const float part = step / static_cast<float> (frames);
    for (int k = 1; k < frames; ++k)
        trace[k] = at (part * static_cast<float> (frames - k));
    trace[frames] = value;
    lfoTraceOf[l] = static_cast<int8_t> (lfoTraces++);
    lfoJumps |= 1u << l;
}

float Voice::lfoValue (int l, const TickGlobals& g, float& valueRight, int steps, bool advanceOnly) noexcept
{
    // V3: the code of lfoValueReference () with the settings of the LFO kept while their inputs are the same (the same expressions of the same values)
    LfoSettings& st = lfoSet[l];
    uint32_t factorBits, concertABits;
    std::memcpy (&factorBits, &vc.lfoFactor, 4);
    std::memcpy (&concertABits, &g.concertA, 4);
    if (!(st.ok && g.baseEpoch != 0 && st.epoch == controlEpoch (g, kGroupLfo + l) && (lastTouchedGroups & (1u << (kGroupLfo + l))) == 0 && st.bpm == g.bpm && st.factorBits == factorBits
          && st.concertABits == concertABits && st.sampleRate == g.sampleRate && st.content == g.lfoContent && st.monoCore == g.monoCore))
    {
        const LfoIdx& li = pidx->lfo[l];
        st.shape = static_cast<int> (P (li.shape) + 0.5f);
        st.sync = static_cast<int> (P (li.sync) + 0.5f);
        st.syncType = std::clamp (static_cast<int> (P (li.syncType) + 0.5f), 0, 5);
        st.rateKnob = P (li.rate);
        st.division = static_cast<int> (P (li.division) + 0.5f);
        st.keyTranspose = P (li.keyTranspose);
        st.keyTune = P (li.keyTune);
        // Key sync derives the rate from the live pitch below on every tick.
        if (st.sync != kLfoKey)
        {
            const float rateModNorm = (li.rate >= 0 && modP[li.rate] != 0.0f && laws[li.rate].width > 0.0f) ? modP[li.rate] / laws[li.rate].width : 0.0f;
            st.rate = vc.lfoFactor * lfoRateHzModulated (st.sync, st.rateKnob, st.division, g.base[li.rate], rateModNorm, g.bpm, g.concertA, lastSemis, st.keyTranspose, st.keyTune);
        }
        st.knob = P (li.phase) * (1.0f / 360.0f);
        st.delay = P (li.delay) * 0.001f;
        st.fade = P (li.fadeIn) * 0.001f;
        st.stereo = P (li.stereo) * (1.0f / 720.0f);
        st.mono = st.syncType >= 2 && li.mono >= 0 && g.base[li.mono] >= 0.5f && g.monoCore != nullptr;
        st.host = li.host >= 0 && g.base[li.host] >= 0.5f;
        st.smooth = P (li.smooth) >= 0.5f;
        st.swing = li.swing >= 0 ? clamp01 (P (li.swing) * 0.01f) : 0.0f;
        st.dir = static_cast<int> (P (li.direction) + 0.5f);
        st.custom = (st.shape == 12 && g.lfoContent != nullptr && g.lfoContent->lfo[static_cast<size_t> (l)].present) ? &g.lfoContent->lfo[static_cast<size_t> (l)] : nullptr;
        const float half = st.smooth ? lfoSmoothHalfLife (P (li.smoothTime)) : 0.0f;
        const float period = static_cast<float> (kControlPeriod / g.sampleRate);
        // Only the half life and tick duration enter the two smoothing coefficients.
        if (half != st.half || period != st.dt)
        {
            st.half = half;
            st.dt = period;
            for (int k = 0; k < 2; ++k)
            {
                const float dt = (k == 0 ? 1 : 4) * st.dt;
                st.coef[k] = st.half >= 0.0002f ? 1.0f - std::exp2 (-dt / st.half) : 0.0f;
            }
        }
        st.ok = !g.referenceControl && (lastTouchedGroups & (1u << (kGroupLfo + l))) == 0;
        st.epoch = controlEpoch (g, kGroupLfo + l);
        st.bpm = g.bpm;
        st.factorBits = factorBits;
        st.concertABits = concertABits;
        st.sampleRate = g.sampleRate;
        st.content = g.lfoContent;
        st.monoCore = g.monoCore;
    }
    const int ki = steps == 4 ? 1 : 0;
    const int frames = steps * (spanEnd - spanStart);
    const bool cached = frames == steps * kControlPeriod;
    const float dt = cached ? steps * st.dt : static_cast<float> (frames / g.sampleRate);
    const int shape = st.shape;
    const int sync = st.sync;
    const int syncType = st.syncType;
    const float rate = sync == kLfoKey ? vc.lfoFactor * lfoRateHz (sync, st.rateKnob, st.division, g.bpm, g.concertA, lastSemis, st.keyTranspose, st.keyTune) : st.rate;
    const float knob = st.knob;
    const float delay = st.delay, fade = st.fade;
    const float delayScale = lfoDelayClockScale (sync, g.bpm);
    const float stereo = st.stereo;
    const bool mono = st.mono;
    const bool host = st.host;

    float pos, pos0;
    if (syncType == 1)
    {
        // free-run: every voice reads the same clock (the engine's, or the host song position with the HOST lock)
        float clock;
        if (host && g.playing && sync != kLfoKey)
        {
            const double c = static_cast<double> (rate) * g.songSeconds;
            clock = static_cast<float> (c - std::floor (c));
        }
        else if (sync == kLfoKey)
        {
            lfoCore[l].advance (0, 0.0f, rate, 0.0f, dt, true);
            clock = lfoCore[l].offset;
        }
        else if (g.lfoPhase != nullptr)
        {
            // the free LFO of a voice starts ahead of the global clock by the rest of the block of its note on
            if (g.freeLfoAhead > 0.0f && lfoAge[l] == 0.0f)
                lfoCore[l].offset = g.freeLfoAhead * rate;
            clock = g.lfoPhase[l] + lfoCore[l].offset;
        }
        else
            clock = lfoCore[l].offset;
        pos = clock + knob;
        pos -= ffloor (pos);
        pos0 = knob - ffloor (knob);
        lfoReadPos[l] = clock - ffloor (clock); // display only: the free-running clock (the offset of the core does not move for it)
    }
    else
    {
        if (mono)
        {
            pos = g.monoCore[l].position (syncType, knob);
        }
        else
        {
            lfoCore[l].advance (syncType, knob, rate, delay, dt, !released, delayScale);
            pos = lfoCore[l].position (syncType, knob);
        }
        pos0 = syncType == 0 ? knob - ffloor (knob) : (syncType == 2 ? std::min (knob, 1.0f) : 0.0f);
        const float rawRead = mono ? g.monoCore[l].offset : lfoCore[l].offset;
        lfoReadPos[l] = syncType <= 1 ? (rawRead - ffloor (rawRead)) : clamp01 (rawRead); // display only
    }
    const bool firstEval = (lfoAge[l] == 0.0f);
    const float gateAge = lfoGateAge (lfoAge[l], delay, delayScale, dt);
    if (advanceOnly)
    {
        lfoSkipped = static_cast<uint16_t> (lfoSkipped | (1u << l));
        return 0.0f;
    }
    const bool seedSmooth = ((lfoSkipped >> l) & 1u) != 0 || firstEval; // the first evaluation starts smoothing at v
    lfoSkipped = static_cast<uint16_t> (lfoSkipped & ~(1u << l));
    const bool smooth = st.smooth;
    float fadeAmount = 1.0f; // the delay holds the start value, the fade leads from it to the shape
    if (gateAge < delay)
        fadeAmount = 0.0f;
    else if (fade > 0.0f)
        fadeAmount = clamp01 ((gateAge - delay) / fade);
    const float swing = st.swing;
    const int dir = st.dir;
    const CompiledShape* custom = st.custom;
    pos = lfoEnvelopeHoldPosition (pos, syncType, custom);
    pos0 = lfoEnvelopeHoldPosition (pos0, syncType, custom);
    const CompiledShape* read = custom; // the shape of the output being read: X, then the Y output of a path
    auto shapeAt = [&] (float u, bool wrap) -> float // 0 .. 1
    {
        if (g.shapeScratch != nullptr)
            return lfoShapeAt (shape, u, wrap, swing, dir, read, src, *g.shapeScratch, noteSerial + static_cast<uint32_t> (l));
        return evalLfoShapeFallback (shape, u, wrap, swing, dir, read, src, noteSerial + static_cast<uint32_t> (l));
    };
    const bool holdPoint0 = custom != nullptr && dir == 0;
    const bool wrap = syncType <= 1;
    const bool smoothStep = smooth && st.half >= 0.0002f;
    const float coef = cached ? st.coef[ki] : (smoothStep ? 1.0f - std::exp2 (-dt / st.half) : 0.0f);
    auto lane = [&] (float sign, float& smoothed) -> float
    {
        float v = 2.0f * shapeAt (pos + sign * stereo, wrap) - 1.0f;
        if (smooth)
        {
            if (smoothStep && !seedSmooth)
                smoothed += (v - smoothed) * coef;
            else
                smoothed = v;
            v = smoothed;
        }
        else
            smoothed = v;
        if (fadeAmount < 1.0f)
        {
            const float u0Raw = pos0 + sign * stereo;
            const float u0Phase = lfoShapePhase (wrap ? u0Raw - ffloor (u0Raw) : clamp01 (u0Raw), swing, dir);
            const float s0 = (holdPoint0 && u0Phase <= 0.0f) ? evaluateCustomStartY (*read, src) : shapeAt (u0Raw, wrap);
            v = lerp (2.0f * s0 - 1.0f, v, fadeAmount);
        }
        return v;
    };
    const float left = lane (1.0f, lfoSmoothL[l]);
    valueRight = stereo != 0.0f ? lane (-1.0f, lfoSmoothR[l]) : left;
    if (stereo == 0.0f)
        lfoSmoothR[l] = lfoSmoothL[l];
    if (custom != nullptr && custom->path && g.usedSources.test (srcLfoY (l)))
    {
        read = &g.lfoContent->lfoY[static_cast<size_t> (l)];
        lfoOutY[l] = 0.5f + 0.5f * lane (1.0f, lfoSmoothYL[l]);
        lfoOutYR[l] = stereo != 0.0f ? 0.5f + 0.5f * lane (-1.0f, lfoSmoothYR[l]) : lfoOutY[l];
        if (stereo == 0.0f)
            lfoSmoothYR[l] = lfoSmoothYL[l];
        read = custom;
    }
    else
        lfoOutY[l] = lfoOutYR[l] = 0.0f;
    if (steps == 1)
        traceLfoJump (l, g, pos, rate * dt, frames, left, wrap, !smooth && !seedSmooth && fadeAmount >= 1.0f && stereo == 0.0f, shapeAt);
    return left;
}

float Voice::lfoValueReference (int l, const TickGlobals& g, float& valueRight, int steps) noexcept
{
    const LfoIdx& li = paramIndex().lfo[l];
    const float dt = static_cast<float> (steps * (spanEnd - spanStart) / g.sampleRate);
    const int shape = static_cast<int> (P (li.shape) + 0.5f);
    const int sync = static_cast<int> (P (li.sync) + 0.5f);
    const int syncType = std::clamp (static_cast<int> (P (li.syncType) + 0.5f), 0, 5);
    const int division = static_cast<int> (P (li.division) + 0.5f);
    const float rateModNorm = (li.rate >= 0 && modP[li.rate] != 0.0f && laws[li.rate].width > 0.0f) ? modP[li.rate] / laws[li.rate].width : 0.0f;
    const float rate = vc.lfoFactor * lfoRateHzModulated (sync, P (li.rate), division, g.base[li.rate], rateModNorm, g.bpm, g.concertA, lastSemis, P (li.keyTranspose), P (li.keyTune));
    const float knob = P (li.phase) * (1.0f / 360.0f);
    const float delay = P (li.delay) * 0.001f, fade = P (li.fadeIn) * 0.001f;
    const float delayScale = lfoDelayClockScale (sync, g.bpm);
    const float stereo = P (li.stereo) * (1.0f / 720.0f);
    const bool mono = syncType >= 2 && li.mono >= 0 && g.base[li.mono] >= 0.5f && g.monoCore != nullptr;
    const bool host = li.host >= 0 && g.base[li.host] >= 0.5f;

    float pos, pos0;
    if (syncType == 1)
    {
        // free-run: every voice reads the same clock (the engine's, or the host song position with the HOST lock)
        float clock;
        if (host && g.playing && sync != kLfoKey)
        {
            const double c = static_cast<double> (rate) * g.songSeconds;
            clock = static_cast<float> (c - std::floor (c));
        }
        else if (sync == kLfoKey)
        {
            lfoCore[l].advance (0, 0.0f, rate, 0.0f, dt, true);
            clock = lfoCore[l].offset;
        }
        else if (g.lfoPhase != nullptr)
        {
            // the free LFO of a voice starts ahead of the global clock by the rest of the block of its note on
            if (g.freeLfoAhead > 0.0f && lfoAge[l] == 0.0f)
                lfoCore[l].offset = g.freeLfoAhead * rate;
            clock = g.lfoPhase[l] + lfoCore[l].offset;
        }
        else
            clock = lfoCore[l].offset;
        pos = clock + knob;
        pos -= ffloor (pos);
        pos0 = knob - ffloor (knob);
        lfoReadPos[l] = clock - ffloor (clock); // display only: the free-running clock (the offset of the core does not move for it)
    }
    else
    {
        if (mono)
        {
            pos = g.monoCore[l].position (syncType, knob);
        }
        else
        {
            lfoCore[l].advance (syncType, knob, rate, delay, dt, !released, delayScale);
            pos = lfoCore[l].position (syncType, knob);
        }
        pos0 = syncType == 0 ? knob - ffloor (knob) : (syncType == 2 ? std::min (knob, 1.0f) : 0.0f);
        const float rawRead = mono ? g.monoCore[l].offset : lfoCore[l].offset;
        lfoReadPos[l] = syncType <= 1 ? (rawRead - ffloor (rawRead)) : clamp01 (rawRead); // display only
    }
    const bool firstEval = (lfoAge[l] == 0.0f);
    const float gateAge = lfoGateAge (lfoAge[l], delay, delayScale, dt);
    const bool seedSmooth = firstEval;
    const bool smooth = P (li.smooth) >= 0.5f;
    float fadeAmount = 1.0f; // the delay holds the start value, the fade leads from it to the shape
    if (gateAge < delay)
        fadeAmount = 0.0f;
    else if (fade > 0.0f)
        fadeAmount = clamp01 ((gateAge - delay) / fade);
    const float swing = li.swing >= 0 ? clamp01 (P (li.swing) * 0.01f) : 0.0f;
    const int dir = static_cast<int> (P (li.direction) + 0.5f);
    const CompiledShape* custom = (shape == 12 && g.lfoContent != nullptr && g.lfoContent->lfo[static_cast<size_t> (l)].present) ? &g.lfoContent->lfo[static_cast<size_t> (l)] : nullptr;
    pos = lfoEnvelopeHoldPosition (pos, syncType, custom);
    pos0 = lfoEnvelopeHoldPosition (pos0, syncType, custom);
    const CompiledShape* read = custom; // the shape of the output being read: X, then the Y output of a path
    auto shapeAt = [&] (float u, bool wrap) -> float // 0 .. 1
    {
        if (g.shapeScratch != nullptr)
            return lfoShapeAt (shape, u, wrap, swing, dir, read, src, *g.shapeScratch, noteSerial + static_cast<uint32_t> (l));
        return evalLfoShapeFallback (shape, u, wrap, swing, dir, read, src, noteSerial + static_cast<uint32_t> (l));
    };
    const bool holdPoint0 = custom != nullptr && dir == 0;
    const bool wrap = syncType <= 1;
    auto lane = [&] (float sign, float& smoothed) -> float
    {
        float v = 2.0f * shapeAt (pos + sign * stereo, wrap) - 1.0f;
        if (smooth)
        {
            const float half = lfoSmoothHalfLife (P (li.smoothTime)); // half life of the one pole
            if (half >= 0.0002f && !seedSmooth)
                smoothed += (v - smoothed) * (1.0f - std::exp2 (-dt / half));
            else
                smoothed = v;
            v = smoothed;
        }
        else
            smoothed = v;
        if (fadeAmount < 1.0f)
        {
            const float u0Raw = pos0 + sign * stereo;
            const float u0Phase = lfoShapePhase (wrap ? u0Raw - ffloor (u0Raw) : clamp01 (u0Raw), swing, dir);
            const float s0 = (holdPoint0 && u0Phase <= 0.0f) ? evaluateCustomStartY (*read, src) : shapeAt (u0Raw, wrap);
            v = lerp (2.0f * s0 - 1.0f, v, fadeAmount);
        }
        return v;
    };
    const float left = lane (1.0f, lfoSmoothL[l]);
    valueRight = stereo != 0.0f ? lane (-1.0f, lfoSmoothR[l]) : left;
    if (stereo == 0.0f)
        lfoSmoothR[l] = lfoSmoothL[l];
    if (custom != nullptr && custom->path && g.usedSources.test (srcLfoY (l)))
    {
        read = &g.lfoContent->lfoY[static_cast<size_t> (l)];
        lfoOutY[l] = 0.5f + 0.5f * lane (1.0f, lfoSmoothYL[l]);
        lfoOutYR[l] = stereo != 0.0f ? 0.5f + 0.5f * lane (-1.0f, lfoSmoothYR[l]) : lfoOutY[l];
        if (stereo == 0.0f)
            lfoSmoothYR[l] = lfoSmoothYL[l];
        read = custom;
    }
    else
        lfoOutY[l] = lfoOutYR[l] = 0.0f;
    if (steps == 1)
        traceLfoJump (l, g, pos, rate * dt, spanEnd - spanStart, left, wrap, !smooth && !seedSmooth && fadeAmount >= 1.0f && stereo == 0.0f, shapeAt);
    return left;
}

void Voice::fillOscPart (int o, OscPart& op, uint32_t fields) noexcept
{
    // the expressions of Voice::tick as they were, on the keys of oscillator o (and the stereo spread of the master, a plain value), one block per OscField group: a field reads only the keys
    // of its own group (the table of oscFieldMasks () lists them)
    const OscIdx& oi = pidx->osc[o];
    const LibKeys& lk = *libk[o];
    if ((fields & kOfRoute) != 0)
    {
        op.dest = static_cast<int> (P (oi.destination) + 0.5f);
        op.blend = oi.filterBlend >= 0 ? clamp01 (P (oi.filterBlend) * 0.01f) : 0.0f;
        op.send[0] = oi.bus1Send >= 0 ? sendGain (P (oi.bus1Send)) : 0.0f;
        op.send[1] = oi.bus2Send >= 0 ? sendGain (P (oi.bus2Send)) : 0.0f;
        op.envSel = std::clamp (static_cast<int> (P (oi.env) + 0.5f), 0, 4);
    }
    if ((fields & kOfWt) != 0)
        op.wtChoice = std::clamp (static_cast<int> (P (oi.wavetable) + 0.5f), 0, kNumWavetableChoices - 1);
    if ((fields & kOfPitch) != 0)
    {
        op.track = P (oi.pitchTrack) >= 0.5f;
        op.bendTrack = P (oi.bendTrack) >= 0.5f;
        op.fixedNote = P (oi.fixedPitch);
        op.pmode = static_cast<int> (P (lk.idx[lk_pitchMode]) + 0.5f);
        const float coarse = P (oi.pitchCoarse);
        op.rawCoarseSemis = coarse;
        float coarseSemis = coarse;
        if (op.pmode == 1)
        {
            // Ratio mode: the coarse is the ratio r minus 1 in the knob domain of the source (a modulation adds to r): r >= 1 plays r times the note, r < 1 plays 2^(r - 1), r floored at -1
            const float r = std::max (coarse + 1.0f, -1.0f);
            coarseSemis = r >= 1.0f ? 12.0f * std::log2 (r) : 12.0f * (r - 1.0f);
        }
        op.coarseSemis = coarseSemis;
        op.ratioSrc = op.pmode == 1 ? static_cast<int> (P (lk.idx[lk_ratioSrc]) + 0.5f) - 1 : -1;
        op.transposeSnap = static_cast<int> (P (oi.transposeSnap) + 0.5f);
        op.transpose = movedTranspose (P (oi.transpose), P (oi.octaveMod), P (oi.semitoneMod));
        op.tune001 = P (oi.tune) * 0.01f;
    }
    if ((fields & kOfFrame) != 0)
    {
        op.frame = clamp01 (P (oi.frame) * 0.01f);
        op.frameSpread = std::clamp (P (oi.frameSpread) * 0.01f, -1.0f, 1.0f);
    }
    if ((fields & kOfLevel) != 0)
    {
        op.level = levelGain (std::min (P (oi.level), 100.0f));
        op.pan = P (oi.pan) * 0.01f;
        op.panRight = PR (oi.pan) * 0.01f;
    }
    if ((fields & kOfUni) != 0)
    {
        op.voicesRaw = static_cast<int> (P (oi.uniVoices) + 0.5f);
        op.detuneSemis = unison::detuneSemis (P (oi.uniDetune), P (oi.uniRange));
        op.curve = P (oi.uniCurve);
        op.stack = static_cast<int> (P (oi.uniStack) + 0.5f);
        op.stackRepeat = static_cast<int> (P (oi.uniStackRepeat) + 0.5f);
        op.mode = static_cast<int> (P (oi.uniMode) + 0.5f);
        op.spread = unison::stereoWidth (P (oi.uniSpread), gl->base[pidx->master.stereoSpread]);
        op.uniBlend = clamp01 (P (oi.uniBlend) * 0.01f);
    }
    if ((fields & kOfWarp) != 0)
    {
        op.warp[0] = static_cast<int> (P (oi.warpType) + 0.5f);
        op.warpAmount[0] = clamp01 (P (oi.warpAmount) * 0.01f);
        op.warpPhase[0] = P (oi.warpPhase) * 0.01f;
        op.warpSpread[0] = std::clamp (P (oi.warpSpread) * 0.01f, -1.0f, 1.0f);
        op.warp[1] = static_cast<int> (P (oi.warp2Type) + 0.5f);
        op.warpAmount[1] = clamp01 (P (oi.warp2Amount) * 0.01f);
        op.warpPhase[1] = P (oi.warp2Phase) * 0.01f;
        op.warpSpread[1] = std::clamp (P (oi.warp2Spread) * 0.01f, -1.0f, 1.0f);
    }
    if ((fields & kOfMorph) != 0)
    {
        op.morphType = static_cast<int> (P (lk.idx[lk_morphType]) + 0.5f);
        op.morphAmount = clamp01 (P (lk.idx[lk_morphAmount]) * 0.01f);
        op.morphSpread = std::clamp (P (lk.idx[lk_morphSpread]) * 0.01f, -1.0f, 1.0f);
        op.smooth = P (lk.idx[lk_smooth]) >= 0.5f;
        op.remapOn = P (lk.idx[lk_remapOn]) >= 0.5f;
        op.remapSlot = std::clamp (static_cast<int> (P (lk.idx[lk_remapSlot]) + 0.5f), 0, kNumRemapSlots - 1);
        op.remapRise = P (lk.idx[lk_remapRise]);
        op.remapFall = P (lk.idx[lk_remapFall]);
    }
    if ((fields & kOfLib) != 0)
        op.libValid = false;
}

void Voice::evaluateVoiceControl (const TickGlobals& g) noexcept
{
    const VoiceCtlIdx& v = pidx->vctl;
    if (v.length < 0)
        return;
    if (! v.enabled (g.base))
    {
        vc = VoiceCtl {};
        vcStep = -1;
        src[kSrcVoiceIndex] = src[kSrcVoiceMod1] = src[kSrcVoiceMod2] = 0.0f;
        return;
    }
    const int length = std::clamp (static_cast<int> (g.base[v.length] + 0.5f), 1, 8);
    const int step = static_cast<int> ((sequence - 1u) % static_cast<uint32_t> (length));
    vcStep = step;
    auto val = [&] (int k) { return g.base[v.step[step][k]]; };
    // The measured ranges (docs/dsp-knowledge/voice-control.md): pan twice the value (50 % is a hard side), random detune in cents, half of the cutoff knob,
    // the envelope times half to double. Every oscillator, envelope and filter has a draw of its own.
    const float rp = g.base[v.randPan] * 0.02f, rc = g.base[v.randCutoff] * 0.01f, re = g.base[v.randEnv] * 0.01f;
    const float rd = g.base[v.randDetune] * 0.01f; // cents to semitones
    for (int k = 0; k < 5; ++k)
    {
        vc.pan[k] = std::clamp (val (0) * 0.02f + vcRand.pan[k] * rp, -1.0f, 1.0f);
        vc.detuneSemis[k] = val (1) * 0.01f + vcRand.detune[k] * rd;
    }
    for (int f = 0; f < 2; ++f)
        vc.cutoffSemis[f] = (val (2) * 0.01f + vcRand.cutoff[f] * rc) * 67.5f;
    vc.mod1 = val (4) * 0.01f;
    vc.mod2 = val (5) * 0.01f;
    vc.index = length > 1 ? static_cast<float> (step) / static_cast<float> (length - 1) : 0.0f;
    for (int k = 0; k < 5; ++k)
        vc.mask[k] = g.base[v.osc[k]] >= 0.5f;
    for (int e = 0; e < 6; ++e)
        vc.envStep[e] = std::exp2 (val (3) * 0.01f + vcRand.env[e] * re);
}

// A routed BeatSync LFO can leave its initial hold between two matrix ticks.
// Split only this voice, at the nearest audio frame. Track time from the actual
// note-on, in musical units, so host block boundaries and tempo changes do not
// move the deadline. Several gates in one period are visited in order.
void Voice::planLfoSpan (const TickGlobals& g, int periodPos) noexcept
{
    spanStart = periodPos == spanEnd ? static_cast<uint8_t> (periodPos) : 0;
    spanEnd = kControlPeriod;
    const double scale = g.bpm / 120.0;
    if (scale <= 0.0)
        return;
    unsigned lanes = 0;
    for (int l = 0; l < 10; ++l)
        if (lfoRead (g, l))
            lanes |= 1u << l;
    while (lanes != 0)
    {
        const int l = __builtin_ctz (lanes);
        lanes &= lanes - 1;
        const LfoIdx& li = pidx->lfo[l];
        const float delayMs = P (li.delay);
        const int sync = static_cast<int> (P (li.sync) + 0.5f);
        if (delayMs <= 0.0f || sync != kLfoTempo)
            continue;
        spanStart = static_cast<uint8_t> (periodPos);
        const float delay = delayMs * 0.001f;
        const double left = (delayMs * 0.001 - syncedDelayTime) * g.sampleRate / scale;
        if (left < 0.5)
        {
            // The chosen sample may round to just before the floating-point deadline.
            lfoAge[l] = std::max (lfoAge[l], delay);
            lfoCore[l].age = std::max (lfoCore[l].age, delay);
        }
        else
        {
            // Derive the waiting clock from the note, including a partial first
            // tick. Repeated float additions can drift by a sample on long waits.
            lfoCore[l].age = lfoAge[l] = static_cast<float> (syncedDelayTime);
            if (left < spanEnd - periodPos)
                spanEnd = static_cast<uint8_t> (periodPos + std::lround (left));
        }
    }
    syncedDelayTime += (spanEnd - periodPos) * scale / g.sampleRate;
}

void Voice::tick (const TickGlobals& g, int voiceIndex, int periodPos) noexcept
{
    SB_SECTION (sections::tickOther);
    for (auto& l : lib)
        if (l)
            l->invalidatePeriod();
    nextControlSample = static_cast<uint8_t> (periodPos);
    gl = &g;
    index = voiceIndex;
    auto* const readout = g.voiceReadout != nullptr ? &g.voiceReadout[index] : nullptr;
    const ParamIndex& pi = *pidx;
    planLfoSpan (g, periodPos);
    ampRampStart = fresh ? nextControlSample : spanStart;
    ampRampEnd = spanEnd;
    const double dt = (spanEnd - spanStart) / g.sampleRate;
    const float fdt = static_cast<float> (dt);
    // the parameter reads of this function with the snapshot and the delta arrays in locals: a call between two reads (modulatedSlow, an oscillator
    // update) no longer forces this->modP and gl->base to be loaded again. These hide the members P () and PR () inside tick (); the same values.
    const float* const pBase = g.base;
    const float* const pMod = modP;
    const float* const pModR = modRP;
    const auto P = [this, pBase, pMod] (int idx) noexcept { return readParam (pBase, pMod, idx); };
    const auto PR = [this, pBase, pModR] (int idx) noexcept { return readParam (pBase, pModR, idx); };
    // the Fade In of a random LFO (a Rise): its output grows linearly from the bottom of its range (the unipolar value is scaled by the fade) over the fade time, counted from the start of the note
    const auto rlfoFade = [this, &pi, &P] (int r) noexcept -> float
    {
        const int fi = pi.rlfo[r].fadeIn;
        const float t = fi >= 0 ? P (fi) * 0.001f : 0.0f;
        return t > 0.0f ? std::clamp (voiceAge / t, 0.0f, 1.0f) : 1.0f;
    };

    // ---- pitch of the note
    const MasterIdx& mi = pi.master;
    bool glideStarted = false;
    if (glideTime < 0.0f)
    {
        float t = P (mi.portTime) * 0.001f; // the modulated time (the first period of a note reads it once more after its matrix, below)
        if (g.base[mi.portScaled] >= 0.5f)
            t *= std::min(std::fabs (glideOffset) / 12.0f, 4.0f);
        glideTime = t;
        glideSlope = envCurveOfKnob (50.0f - 0.5f * g.base[mi.portSlope]); // the law of the release curve
        glideElapsed = 0.0f;
        if (! (t > 0.0f) && ! fresh) // a new note reads its time again after its matrix: a slot can give a time of 0 a length
            glideOffset = 0.0f;
        else
        {
            glideStart = glideOffset;
            glideStarted = glideOffset != 0.0f;
        }
    }
    if (glideOffset != 0.0f && glideTime > 0.0f)
    {
        glideElapsed += fdt;
        const float x = clamp01 (glideElapsed / glideTime);
        glideOffset = glideStart * (1.0f - powerShape (x, -glideSlope));
        if (x >= 1.0f)
            glideOffset = 0.0f;
    }
    const float bend = g.channelBendSemis != nullptr ? g.channelBendSemis[chan & 15] : 0.0f;
    // the tuned note follows the tuning (A4, scale) with a 20 ms one pole: a retuned note glides, a new note starts on its value
    if (g.tunedNotes != nullptr)
    {
        const float target = g.tunedNotes[keyNum & 127];
        if (target == target)
            {
                if (tuneCoefDt != fdt)
                {
                    tuneCoefDt = fdt;
                    tuneCoef = 1.0f - std::exp (-fdt / 0.02f); // the same value every period
                }
                tuneTrack += (target - tuneTrack) * tuneCoef;
            }
    }
    // the master transpose and tune are added after the matrix of this period (noteSemis below): a slot on master.tune moves the pitch like one on an oscillator tune
    float noteSemisKnobless = tuneTrack + glideOffset + bend + tuneExpr;
    lastSemis = tuneTrack + glideOffset;

    if (g.baseEpoch == 0 || !vcCacheValid || vcCacheEpoch != g.baseEpoch || vcCacheSequence != sequence) // epoch 0: the caller gives no epoch, nothing is kept
    {
        evaluateVoiceControl (g);
        vcCacheValid = true;
        vcCacheEpoch = g.baseEpoch;
        vcCacheSequence = sequence;
    }
    // the scalings (10 .. 1000 %, modulated on that logarithmic scale): the envelope times follow the percentage, the LFO rates its inverse
    const auto applyScalings = [&] () noexcept
    {
        const VoiceCtlIdx& v = pi.vctl;
        if (v.length < 0 || ! v.enabled (g.base))
            return;   // (the factors of a panel that is off are 1)
        const float scale = P (v.scaleEnv) * 0.01f;
        for (int e = 0; e < 6; ++e)
            vc.envFactor[e] = vc.envStep[e] * scale;
        vc.lfoFactor = v.lfoFactor (g.base, P (v.scaleLfo));
    };
    auto envSettings = [&] (int e, EnvSettings& s, bool finalise)
    {
        const EnvIdx& ei = pi.env[e];
        envRetrig[e] = ei.retrig >= 0 && g.base[ei.retrig] >= 0.5f;
        if (ei.units >= 0 && g.base[ei.units] >= 0.5f) // beat units: the times follow the host tempo
        {
            const float spb = 60.0f / static_cast<float> (std::max (g.bpm, 1.0));
            s.delay = P (ei.delayBeats) * spb;
            s.attack = P (ei.attackBeats) * spb;
            s.hold = P (ei.holdBeats) * spb;
            s.decay = P (ei.decayBeats) * spb;
            s.release = P (ei.releaseBeats) * spb;
        }
        else
        {
            s.delay = P (ei.delay) * 0.001f;
            s.attack = P (ei.attack) * 0.001f;
            s.hold = P (ei.hold) * 0.001f;
            s.decay = P (ei.decay) * 0.001f;
            s.release = P (ei.release) * 0.001f;
        }
        s.sustain = clamp01 (P (ei.sustain) * 0.01f);
        s.sustain *= s.sustain;
        s.start = ei.start >= 0 ? clamp01 (P (ei.start) * 0.01f) : 0.0f;
        s.end = ei.end >= 0 ? clamp01 (P (ei.end) * 0.01f) : 0.0f;
        s.attackCurve = envCurveOfKnob (P (ei.attackCurve));
        s.decayCurve = envCurveOfKnob (P (ei.decayCurve));
        s.releaseCurve = envCurveOfKnob (P (ei.releaseCurve));
        if (finalise)
            envLen[e][0] = s.attack + s.delay, envLen[e][1] = s.hold, envLen[e][2] = s.decay, envLen[e][3] = s.release, envLen[e][4] = s.attack, envLen[e][5] = s.delay;
        s.delay *= vc.envFactor[e];
        s.attack *= vc.envFactor[e];
        s.hold *= vc.envFactor[e];
        s.decay *= vc.envFactor[e];
        s.release *= vc.envFactor[e];
        if (e == 0)
        {
            // The amplitude segments count whole samples. The named
            // 1 ms attack spans 44, 47 and 95 samples at 44.1, 48 and 96 kHz.
            const auto wholeSamples = [&g] (float seconds)
            {
                return static_cast<float> (std::floor (std::nextafter (seconds, 0.0f) * g.sampleRate) / g.sampleRate);
            };
            s.attack = wholeSamples (s.attack);
            s.release = wholeSamples (s.release);
        }
    };
    // the velocity and note sources read through their curves (content.curves); with curve.velocity.legato / curve.note.legato a legato transition glides with master.portamento.time
    const CompiledVelocityCurve* velCurve = g.lfoContent != nullptr ? &g.lfoContent->velocityCurve : nullptr;
    const float velocityTarget = velocityThroughCurve (vel, velCurve);
    const CompiledModCurve* noteCurve = g.lfoContent != nullptr ? &g.lfoContent->noteCurve : nullptr;
    const bool velGlide = mi.curveVelLegato >= 0 && g.base[mi.curveVelLegato] >= 0.5f, noteGlide = mi.curveNoteLegato >= 0 && g.base[mi.curveNoteLegato] >= 0.5f;
    const float portSeconds = g.base[mi.portTime] * 0.001f;
    // ---- a note starts with its constant sources already in the matrix (the interpolation of a voice is reset to the new value at a note
    //      start), so an envelope time that a macro or the velocity modulates is read modulated at the very first period
    if (fresh)
    {
        clearMod();
        std::fill (std::begin (src), std::end (src), 0.0f);
        fillStaticModSources (g, bend, velocityTarget, noteCurve, velGlide, noteGlide, fdt, portSeconds);
        EvalContext ctx;
        ctx.src = src;
        // Both preview passes read identical lanes. A null srcR follows src, including the envelope preview.
        ctx.global = false;
        if (vcStep < 0) ctx.sourceMask = voiceControlBypassMask();
        ctx.delta = mod.data();
        ctx.deltaRight = modR.data();
        ctx.touched = touched;
        ctx.numTouched = &numTouched;
        ctx.maxTouched = kNumModSlots;
        ctx.state = slotState;
        ctx.dt = 0.0f;
        ctx.bpm = g.bpm;
        ctx.voiceAge = voiceAge;
        ctx.reference = g.referenceControl;
        { SB_SECTION (sections::tickMatrix); g.matrix->evaluate (ctx); }
        // Only a matrix source or a custom LFO point can read the preview before
        // the real envelope advance below. The compiled mask includes both.
        applyScalings();
        const auto sources = g.matrix->sourceMask();
        for (int e = 0; e < 6; ++e)
        {
            if (!g.referenceControl && !sources.test (srcEnv (e)))
                continue;
            Envelope tmp = env[e];
            EnvSettings es;
            envSettings (e, es, false);
            const float v = tmp.advance (es, dt);
            src[srcEnv (e)] = v;
        }
        clearMod();
        { SB_SECTION (sections::tickMatrix); g.matrix->evaluate (ctx); }
        if (glideStarted && glideStart != 0.0f) // the portamento time of a new note is read modulated (a slot on master.portamento.time: velocity, a macro, the wheel)
        {
            float t = P (mi.portTime) * 0.001f;
            if (g.base[mi.portScaled] >= 0.5f)
                t *= std::min (std::fabs (glideStart) / 12.0f, 4.0f);
            if (t != glideTime || ! (t > 0.0f))
            {
                const float before = glideOffset;
                glideTime = t;
                glideOffset = t > 0.0f ? glideStart * (1.0f - powerShape (clamp01 (glideElapsed / t), -glideSlope)) : 0.0f;
                noteSemisKnobless += glideOffset - before; // the pitch of this first period follows the modulated time too
                lastSemis += glideOffset - before;
            }
        }
    }
    const bool extendedSources = (g.usedSources >> kSrcLfo1Y).any(); // the LFO Y outputs and the random LFOs 5 .. 10: nothing is done for them unless a slot or a point reads one
    const int numRlfos = extendedSources ? kNumRlfos : 4;
    // ---- envelopes (times read with last period's modulation)
    applyScalings();
    {
    SB_SECTION (sections::tickEnvLfo);
    const bool envFromCache = g.baseEpoch != 0 && envCacheValid && envCacheEpoch == g.baseEpoch && envCacheBpm == g.bpm && numTouched == 0 && !fresh;
    // V1: an envelope none of whose keys a slot touched keeps the settings it derived from the parameters alone (the keys of the other groups may be modulated). A legato note
    // (Voice::legatoTo) clears envCacheValid, because the key of envFromCache has no note sequence (test_voice_legato_env.cpp); the per envelope cache below is used only
    // where envFromCache is not, and is keyed on the factor itself.
    lastTouchedGroups = g.referenceControl ? ~0u : touchedGroups();
    const uint32_t envTouched = lastTouchedGroups;
    const uint32_t envTick = periodPos != 0 && !fresh ? tickCount - 1 : tickCount;
    // the amplitude envelope of every powered source: bit s = Env s; Env 2 .. Env 4 that gate a source run every period
    int gateMask = 0;
    {
        const auto gate = [&] (int on, int env) noexcept
        {
            if (P (on) >= 0.5f)
                gateMask |= 1 << std::clamp (static_cast<int> (P (env) + 0.5f), 0, 4);
        };
        for (int o = 0; o < 4; ++o)
            gate (pi.osc[o].on, pi.osc[o].env);
        gate (pi.noise.on, pi.noise.env);
        gateMask &= ~3;
    }
    gateEnvMask = gateMask;
    for (int e = 0; e < 6; ++e)
    {
        // tier low: an envelope (not the amplitude envelope) that no slot reads is advanced every fourth period (staggered) by four periods
        const bool decimated = (g.economy & kEconomyControl) != 0 && !fresh && e > 0 && (gateMask & (2 << e)) == 0 && !g.usedSources.test (srcEnv (e));
        const bool skipped = decimated && ((envTick + static_cast<uint32_t> (e)) & 3u) != 0u; // envOut keeps its last value
        EnvSettings& s = envCache[e];
        if (!envFromCache)
        {
            const bool envUntouched = (envTouched & (1u << (kGroupEnv + e))) == 0;
            uint32_t setFactorBits, envFactorBits;
            std::memcpy (&setFactorBits, &envSetFactor[e], 4);
            std::memcpy (&envFactorBits, &vc.envFactor[e], 4);
            const bool reuse = !fresh && envUntouched && envSetOk[e] && g.baseEpoch != 0 && envSetEpoch[e] == controlEpoch (g, kGroupEnv + e)
                               && envSetBpm[e] == g.bpm && setFactorBits == envFactorBits;
            if (!reuse)
            {
                // envSettings rewrites every segment but leaves the curve denominators intact.
                const float attack = s.attackCurve, decay = s.decayCurve, release = s.releaseCurve;
                envSettings (e, s, true);
                envSetOk[e] = !fresh && envUntouched;
                if (!envSetOk[e])
                    s.dens = false;
                else if (!s.dens || s.attackCurve != attack || s.decayCurve != decay || s.releaseCurve != release)
                    s.fillDens();
                envSetEpoch[e] = controlEpoch (g, kGroupEnv + e);
                envSetBpm[e] = g.bpm;
                envSetFactor[e] = vc.envFactor[e];
            }
        }
        if (skipped)
            continue;
        if (fresh)
        {
            envFirst[e] = env[e].advance (s, 0.0); // the level at the note's first sample: 0, or the top without an attack
            if (e == 0)
                envStart = envFirst[0];
        }
        const double stepDt = e == 0 && ampRampStart > 0 ? (spanEnd - ampRampStart) / g.sampleRate
            : (decimated ? 4.0 * dt : dt);
        if (e == 0 && !killFading)
        {
            if (env[e].fineStage() == Envelope::release)
                setAmpRampEnd (env[0].releaseLength (s.release));
            else if (env[e].fineStage() == Envelope::attack && s.sustain == 1.0f)
                setAmpRampEnd (s.attack);
        }
        const float v = env[e].advance (s, stepDt);
        envOut[e] = v;
    }
    if (!envFromCache)
    {
        envCacheValid = numTouched == 0 && !fresh; // settings read with modulation are not the ones of the parameters alone
        envCacheEpoch = g.baseEpoch;
        envCacheBpm = g.bpm;
    }
    // ---- LFOs
    // Economy group Control (tier low): an LFO that no slot reads only feeds the display, so it is evaluated every fourth period (staggered) over four periods' time
    // instead of every period: the phase and the fade keep their pace, the display gets a value 1.4 ms old at most.
    if (periodPos == 0 || fresh)
        ++tickCount;
    // An LFO no slot reads feeds only the display, which reads the newest voice: the other voices advance its clock and its age (the audio of an LFO that is used later starts from the
    // right phase) and skip the shape and the smoothing; the first evaluation after that starts the smoothing at the value. A voice that starts evaluates everything.
    lfoTraces = 0;
    lfoJumps = 0;
    const bool displayOnlyNewest = g.lfoDisplaySkip && !g.referenceControl && !fresh && noteSerial != g.newestSerial;
    for (int l = 0; l < 10; ++l)
    {
        if ((g.economy & kEconomyControl) != 0 && !fresh && !lfoRead (g, l))
        {
            if (((tickCount + static_cast<uint32_t> (l)) & 3u) != 0u)
                continue; // lfoOut / lfoOutR keep their last values
            if (displayOnlyNewest)
                lfoValue (l, g, lfoOutR[l], 4, true);
            else
                lfoOut[l] = g.referenceControl ? lfoValueReference (l, g, lfoOutR[l], 4) : lfoValue (l, g, lfoOutR[l], 4);
            continue;
        }
        if (displayOnlyNewest && !lfoRead (g, l))
        {
            lfoValue (l, g, lfoOutR[l], 1, true);
            continue;
        }
        lfoOut[l] = g.referenceControl ? lfoValueReference (l, g, lfoOutR[l]) : lfoValue (l, g, lfoOutR[l]);
    }
    for (int r = 0; r < numRlfos; ++r)
    {
        if (r >= 4 && !g.usedSources.test (srcRlfo (r)) && !g.usedSources.test (srcRlfoY (r)))
            continue;
        // tier low: a random LFO that no slot reads is stepped every fourth period (staggered) by four periods' worth of cycles
        int steps = 1;
        if ((g.economy & kEconomyControl) != 0 && !fresh && !g.usedSources.test (srcRlfo (r)) && !g.usedSources.test (srcRlfoY (r)))
        {
            if (((tickCount + static_cast<uint32_t> (r)) & 3u) != 0u)
                continue; // rlfoOut / rlfoOutR keep their last values
            steps = 4;
        }
        const float fdtS = fdt * static_cast<float> (steps);
        const RlfoIdx& ri = pi.rlfo[r];
        if (g.referenceControl)
        {
            const int syncType = static_cast<int> (P (ri.syncType) + 0.5f);
            if (static_cast<int> (P (ri.voices) + 0.5f) == kRlfoMono && g.rlfoValue != nullptr)   // Mono: one LFO for every voice
            {
                rlfoOut[r] = rlfoOutR[r] = g.rlfoValue[r];
                rlfoOutY[r] = rlfoOutYR[r] = g.rlfoValueY != nullptr ? g.rlfoValueY[r] : -1.0f;
            }
            else
            {
                const int sync = static_cast<int> (P (ri.sync) + 0.5f);
                const float rate = vc.lfoFactor * lfoRateHz (sync, P (ri.rate), static_cast<int> (P (ri.division) + 0.5f), g.bpm, g.concertA, lastSemis, P (ri.keyTranspose), P (ri.keyTune));
                const int style = static_cast<int> (P (ri.style) + 0.5f);
                if (fresh || !rlfoStarted[r])
                    startRandomLfo (r, style, syncType, g);
                rlfoSeen[r] = g.rlfoCycles != nullptr ? g.rlfoCycles[r] : 0.0;
                const float smoothFraction = ri.smooth >= 0 ? 0.01f * P (ri.smooth) : 0.0f;
                rlfo[r].setSmooth (smoothFraction);
                rlfoR[r].setSmooth (smoothFraction);
                rlfoOut[r] = rlfo[r].advance (style, rate * fdtS);
                rlfoOutY[r] = rlfo[r].yOutput();
                // stereo: the right lane has random numbers of its own
                const bool stereoLfo = static_cast<int> (g.base[ri.voices] + 0.5f) == kRlfoStereo;
                rlfoOutR[r] = stereoLfo ? rlfoR[r].advance (style, rate * fdtS) : rlfoOut[r];
                rlfoOutYR[r] = stereoLfo ? rlfoR[r].yOutput() : rlfoOutY[r];
            }
            continue;
        }
        // V3: the same with the keys and the rate of the random LFO kept while their inputs are the same and no slot touched its keys
        RlfoSettings& rs = rlfoSet[r];
        uint32_t factorBits, concertABits;
        std::memcpy (&factorBits, &vc.lfoFactor, 4);
        std::memcpy (&concertABits, &g.concertA, 4);
        const bool untouched = (lastTouchedGroups & (1u << rlfoGroup (r))) == 0;
        if (!(rs.ok && untouched && g.baseEpoch != 0 && rs.epoch == controlEpoch (g, rlfoGroup (r)) && rs.bpm == g.bpm && rs.factorBits == factorBits && rs.concertABits == concertABits))
        {
            rs.syncType = static_cast<int> (P (ri.syncType) + 0.5f);
            rs.mono = static_cast<int> (P (ri.voices) + 0.5f) == kRlfoMono;
            rs.sync = static_cast<int> (P (ri.sync) + 0.5f);
            rs.rateKnob = P (ri.rate);
            rs.division = static_cast<int> (P (ri.division) + 0.5f);
            rs.keyTranspose = P (ri.keyTranspose);
            rs.keyTune = P (ri.keyTune);
            if (rs.sync != kLfoKey)
                rs.rate = vc.lfoFactor * lfoRateHz (rs.sync, rs.rateKnob, rs.division, g.bpm, g.concertA, lastSemis, rs.keyTranspose, rs.keyTune);
            rs.style = static_cast<int> (P (ri.style) + 0.5f);
            rs.stereo = static_cast<int> (g.base[ri.voices] + 0.5f) == kRlfoStereo;
            rs.ok = untouched;
            rs.epoch = controlEpoch (g, rlfoGroup (r));
            rs.bpm = g.bpm;
            rs.factorBits = factorBits;
            rs.concertABits = concertABits;
        }
        if (rs.mono && g.rlfoValue != nullptr)
        {
            rlfoOut[r] = rlfoOutR[r] = g.rlfoValue[r];
            rlfoOutY[r] = rlfoOutYR[r] = g.rlfoValueY != nullptr ? g.rlfoValueY[r] : -1.0f;
        }
        else
        {
            const float rate = rs.sync == kLfoKey ? vc.lfoFactor * lfoRateHz (rs.sync, rs.rateKnob, rs.division, g.bpm, g.concertA, lastSemis, rs.keyTranspose, rs.keyTune) : rs.rate;
            if (fresh || !rlfoStarted[r])
                startRandomLfo (r, rs.style, rs.syncType, g);
            rlfoSeen[r] = g.rlfoCycles != nullptr ? g.rlfoCycles[r] : 0.0;
            const float smoothFraction = ri.smooth >= 0 ? 0.01f * P (ri.smooth) : 0.0f;
            rlfo[r].setSmooth (smoothFraction);
            rlfoR[r].setSmooth (smoothFraction);
            rlfoOut[r] = rlfo[r].advance (rs.style, rate * fdtS);
            rlfoOutY[r] = rlfo[r].yOutput();
            // stereo: the right lane has random numbers of its own
            rlfoOutR[r] = rs.stereo ? rlfoR[r].advance (rs.style, rate * fdtS) : rlfoOut[r];
            rlfoOutYR[r] = rs.stereo ? rlfoR[r].yOutput() : rlfoOutY[r];
        }
    }

    }
    // ---- sources
    {
    SB_SECTION (sections::tickSources);
    // Every named source is assigned below. Only the sentinel needs clearing.
    static_assert (kSrcMacro9 + kNumMacros - 8 == kSrcLfo1Y && kSrcRlfo5Y + kNumRlfos - 4 == kNumSourceIds);
    src[kSrcNone] = 0.0f;
    for (int e = 0; e < 6; ++e)
        src[srcEnv (e)] = envOut[e];
    for (int l = 0; l < 10; ++l)
        src[srcLfo (l)] = 0.5f + 0.5f * lfoOut[l];
    if (extendedSources)
        for (int l = 0; l < 10; ++l)
            src[srcLfoY (l)] = lfoOutY[l];
    for (int r = 0; r < numRlfos; ++r)
    {
        const float fade = rlfoFade (r);
        src[srcRlfo (r)] = (0.5f + 0.5f * rlfoOut[r]) * fade;
        src[srcRlfoY (r)] = (0.5f + 0.5f * rlfoOutY[r]) * fade;
    }
    fillStaticModSources (g, bend, velocityTarget, noteCurve, velGlide, noteGlide, fdt, portSeconds);
    curveFresh = false;
    src[kSrcOscA] = srcLevel[0];
    src[kSrcOscB] = srcLevel[1];
    src[kSrcOscC] = srcLevel[2];
    src[kSrcOscD] = srcLevel[3];
    src[kSrcNoise] = srcLevel[4];
    src[kSrcFilter1] = srcLevel[5];
    src[kSrcFilter2] = srcLevel[6];
    }

    // ---- matrix
    unsigned retrigOsc = 0; // bit 0 .. 3 oscillators, 4 noise: retriggered in this period
    clearMod();
    {
        // A right source buffer is needed only for lane-specific inputs. The compiled
        // mask includes auxiliary sources and amount routes. Stereo inversion and
        // independent slot state still run inside the matrix.
        EvalContext ctx;
        ctx.src = src;
        if ((g.matrix->sourceMask() & kLaneInputs).any())
        {
            std::copy (std::begin (src), std::end (src), std::begin (srcR));
            for (int l = 0; l < 10; ++l)
                srcR[srcLfo (l)] = 0.5f + 0.5f * lfoOutR[l];
            if (extendedSources)
                for (int l = 0; l < 10; ++l)
                    srcR[srcLfoY (l)] = lfoOutYR[l];
            for (int r = 0; r < numRlfos; ++r)
            {
                const float fade = rlfoFade (r);
                srcR[srcRlfo (r)] = (0.5f + 0.5f * rlfoOutR[r]) * fade;
                srcR[srcRlfoY (r)] = (0.5f + 0.5f * rlfoOutYR[r]) * fade;
            }
            srcR[kSrcStereo] = 0.0f;
            ctx.srcR = srcR;
        }
        voiceAge += fdt;
        ctx.global = false;
        if (vcStep < 0) ctx.sourceMask = voiceControlBypassMask();
        ctx.delta = mod.data();
        ctx.deltaRight = modR.data();
        ctx.touched = touched;
        ctx.numTouched = &numTouched;
        ctx.maxTouched = kNumModSlots;
        ctx.state = slotState;
        AudioCutoffState* const audioCut = audioCutState();
        if (audioCut != nullptr)
            audioCut->count = 0;
        if (readout != nullptr)
        {
            readout->modSlots = 0;
            readout->audioModSlots[0] = readout->audioModSlots[1] = 0;
            ctx.activeSlots = &readout->modSlots;
        }
        ctx.audioCut = audioCut != nullptr && (lfoJumps != 0 || g.matrix->hasAudioToFilterCutoff()) ? audioCut : nullptr;
        ctx.lfoJumps = lfoJumps;
        ctx.dt = fdt;
        ctx.bpm = g.bpm;
        ctx.voiceAge = voiceAge;
        ctx.reference = g.referenceControl;
        if (fresh)
        {
            // Where the note starts from. Level, pan, Voice Amp and the wavetable position come from the values in front of the note: the envelopes at 0, a drawn LFO on its first point
            // (also when the shape jumps there). The smoothing of the warps starts at the first sample of the note, where an envelope without an attack is up already.
            SB_SECTION (sections::tickMatrix);
            EvalContext start = ctx;
            start.audioCut = nullptr;
            start.activeSlots = nullptr;
            start.dt = 0.0f;
            bool moved = false;
            for (int e = 0; e < 6; ++e)
            {
                src[srcEnv (e)] = srcR[srcEnv (e)] = 0.0f;
                moved |= envFirst[e] != 0.0f && g.usedSources.test (srcEnv (e));
            }
            float lfoNow[10], lfoNowR[10];
            for (int l = 0; l < 10; ++l)
            {
                lfoNow[l] = src[srcLfo (l)];
                lfoNowR[l] = srcR[srcLfo (l)];
                float first = 0.0f;
                if (g.usedSources.test (srcLfo (l)) && lfoFirstPoint (l, g, first) && first != lfoNow[l])
                {
                    src[srcLfo (l)] = srcR[srcLfo (l)] = first;
                    moved = true;
                }
            }
            g.matrix->evaluate (start);
            startAmp = mi.volume >= 0 ? std::clamp (1.0f + mod[static_cast<size_t> (mi.volume)], -1.0f, 3.0f) : 1.0f;
            for (int o = 0; o < 5; ++o)
            {
                const int level = o < 4 ? pidx->osc[o].level : pidx->noise.level, pan = o < 4 ? pidx->osc[o].pan : pidx->noise.pan;
                startLevel[o] = levelGain (std::min (P (level), 100.0f));
                startPan[o] = P (pan) * 0.01f;
                if (o < 4)
                    startFrame[o] = clamp01 (P (pidx->osc[o].frame) * 0.01f);
            }
            if (moved)
            {
                clearMod();
                for (int e = 0; e < 6; ++e)
                    src[srcEnv (e)] = srcR[srcEnv (e)] = envFirst[e];
                for (int l = 0; l < 10; ++l)
                {
                    src[srcLfo (l)] = lfoNow[l];
                    srcR[srcLfo (l)] = lfoNowR[l];
                }
                g.matrix->evaluate (start);
            }
            for (int o = 0; o < 4; ++o)
            {
                warpCur[o][0] = clamp01 (P (pidx->osc[o].warpAmount) * 0.01f);
                warpCur[o][1] = clamp01 (P (pidx->osc[o].warp2Amount) * 0.01f);
            }
            clearMod();
            for (int e = 0; e < 6; ++e)
                src[srcEnv (e)] = srcR[srcEnv (e)] = envOut[e];
        }
        { SB_SECTION (sections::tickMatrix); g.matrix->evaluate (ctx); }
        // the retrigger inputs: a source starts again when its input reaches 100 % (a value that stays there does not repeat it)
        if (const uint32_t targets = g.matrix->retrigTargets(); (targets | retrigHigh) != 0)
        {
            uint32_t high = 0;
            for (uint32_t m = targets; m != 0; m &= m - 1)
                if (const int k = __builtin_ctz (m); P (pi.retrig[0] + k) >= 99.99f)
                    high |= 1u << k;
            const uint32_t fired = fresh ? 0u : high & ~retrigHigh;
            retrigHigh = high;
            if (fired != 0)
                retrigOsc = retrigger (fired, g);
        }
        // MPC shell: the poly aftertouch of a pad goes to the Filter 1 cutoff (a layer over the patch: the knob and the matrix slots are not touched). One pole smoothing
        // (time constant kPadPressureSeconds) of the ~170 / s stream; the delta is in semitones, the control domain of the cutoff. Off: nothing is computed.
        // If the preset's modulation matrix already has a Poly Aftertouch -> Filter 1 Cutoff route, the layer does not add to that voice (no doubling).
        if (g.padPressureToCutoff > 0.0f)
        {
            if (fresh)
                smoothedPressure = polyPressure;
            else
            {
                if (padCoefDt != fdt)
                {
                    padCoefDt = fdt;
                    padCoef = 1.0f - std::exp (-fdt / kPadPressureSeconds);
                }
                smoothedPressure += (polyPressure - smoothedPressure) * padCoef;
            }
            const bool matrixHandlesCutoff = g.matrix != nullptr && g.matrix->hasPolyAftertouchToFilter1Cutoff();
            const float deltaCutoff = matrixHandlesCutoff ? 0.0f : g.padPressureToCutoff * smoothedPressure * kPadPressureSemitones;
            padCutIdx = pi.filter[0].cutoff;
            if (deltaCutoff != 0.0f && padCutIdx >= 0)
            {
                mod[static_cast<size_t> (padCutIdx)] += deltaCutoff;
                modR[static_cast<size_t> (padCutIdx)] += deltaCutoff;
                padCutTouched = true;
            }
        }
        else
            smoothedPressure = polyPressure;
    }
    // the pitch of the note with the modulated master transpose and tune; the readers of the pitch are all below this line
    const float noteSemis = noteSemisKnobless + P (mi.transpose) + P (mi.tune) * 0.01f;

    // ---- amplitude: envelope 1, velocity
    const bool outputTail = ampPreFiltered && env[0].finished() && std::any_of (std::begin (osc), std::end (osc),
        [] (const WtOsc& wt) { return wt.hasHalfbandTail(); });
    // A multisample routed around Env 1 keeps its own SFZ release after the voice envelope ends.
    bool layerTail = false;
    if (released && env[0].finished())
        for (int o = 0; o < 4 && !layerTail; ++o)
            layerTail = lib[o] && P (pi.osc[o].on) >= 0.5f && static_cast<int> (P (pi.osc[o].env) + 0.5f) != 1 && lib[o]->hasLayerTail();
    float voiceAmp = 1.0f;
    {
    SB_SECTION (sections::tickAmp);
    float killGain = 1.0f;
    if (killFading)
    {
        killElapsed += fdt;
        killGain = std::max (0.0f, 1.0f - killElapsed * (1.0f / g.killSeconds)); // linear fade of the envelope value in 50 ms (tier low: shorter)
    }
    ampPrev = ampCur;
    // the envelope value is the amplitude and the gate of a source, as the matrix reads it
    ampCur = env[0].finished() ? 0.0f : envOut[0] * killGain * killGain;
    noiseEnvSel = P (pi.noise.on) >= 0.5f ? std::clamp (static_cast<int> (P (pi.noise.env) + 0.5f), 0, 4) : 0;
    for (int k = 2; k <= 4; ++k)
    {
        envGatePrev[k] = envGateCur[k];
        envGateCur[k] = (gateEnvMask >> k & 1) != 0 && !env[k - 1].finished() ? envOut[k - 1] * killGain * killGain : 0.0f;
    }
    velGainPrev = velGain;
    {
        const float track = g.base[mi.velocityTrack] * 0.01f;
        const float v2 = vel * vel;
        velGain = track >= 0.0f ? lerp (1.0f, v2, track) : lerp (1.0f, 1.0f - v2, -track);
        if (mi.volume >= 0)
            voiceAmp = std::clamp (1.0f + mod[static_cast<size_t> (mi.volume)], -1.0f, 3.0f); // measured: a unipolar source at 100 % reaches gain 3, a negative sum inverts the voice
    }
    if (fresh)
    {
        // a note starts at its sample at the level of its envelope: no ramp from zero across the first period (an attack of 0 ms is instant)
        ampPrev = envStart;
        for (int k = 2; k <= 4; ++k)
            envGatePrev[k] = envGateCur[k];
        velGainPrev = velGain;
    }
    if (env[0].finished() || killFading)
    {
        // the voice ends when the amplitude envelope is done (the last period still fades to zero); a voice also waits for the releases of envelopes 2 and 3, which keep
        // the source voice alive and gate what the amplitude envelope does not reach (a Sample oscillator, an envelope driven level)
        const bool otherEnvelopesDone = env[1].finished() && env[2].finished();
        bool noiseEnvDone = true;   // a source gated by Env 2 .. Env 4 keeps the voice until that envelope is done
        for (int k = 2; k <= 4; ++k)
            if ((gateEnvMask >> k & 1) != 0 && !(env[k - 1].finished() && envGateCur[k] <= 0.0f && envGatePrev[k] <= 0.0f))
                noiseEnvDone = false;
        if ((ampCur <= 0.0f && ampPrev <= 0.0f && otherEnvelopesDone && noiseEnvDone && !outputTail && !layerTail) || (killFading && killGain <= 0.0f && ampPrev <= 0.0f))
        {
            setActive (false);
            voiceZeroOutput = false;
            outL = outR = 0.0f;
            lastLevel = 0.0f;
            return;
        }
    }

    }

    // ---- zero-volume voice skip: skip DSP render when output is guaranteed zero while keeping envelopes/LFOs/phases exact
    constexpr uint64_t kAudioSrcMask = ((uint64_t (1) << 7) - 1u) << kSrcOscA;
    const bool wasZeroOutput = voiceZeroOutput;
    const bool ampZero = ampCur <= 0.0f && ampPrev <= 0.0f;
    const bool velZero = velGain <= 0.0f && velGainPrev <= 0.0f;
    bool canSkipVoice = !outputTail && !layerTail && g.zeroVoiceSkip && !g.referenceControl && !fresh && !g.needSourceMeters
                        && declickPos == 0 && (g.usedSources & SourceMask (kAudioSrcMask)).none() && (velZero || ampZero);
    if (canSkipVoice && !velZero)
    {
        const bool f0Env1 = P (pi.filter[0].env1) >= 0.5f;
        const bool f1Env1 = P (pi.filter[1].env1) >= 0.5f;
        const int r = static_cast<int> (g.base[pi.filterRouting] + 0.5f);
        const bool f0Through = f0Env1 && (r != 1 || f1Env1);
        const bool f1Through = f1Env1 && (r != 2 || f0Env1);
        auto srcGated = [&] (int destIdx, bool env1, int bus1Idx, int bus2Idx) noexcept
        {
            const int dest = static_cast<int> (P (destIdx) + 0.5f);
            if (!env1)
            {
                if (dest == 3 || dest == 4)
                    return false;
                if (bus1Idx >= 0 && P (bus1Idx) > 0.0f)
                    return false;
                if (bus2Idx >= 0 && P (bus2Idx) > 0.0f)
                    return false;
            }
            if ((dest == 0 || dest == 2 || dest == 5) && !f0Through)
                return false;
            if ((dest == 1 || dest == 2 || dest == 5) && !f1Through)
                return false;
            return true;
        };
        bool allEnv1 = true;
        for (int o = 0; o < 4 && allEnv1; ++o)
            if (P (pi.osc[o].on) >= 0.5f)
                allEnv1 = srcGated (pi.osc[o].destination, static_cast<int> (P (pi.osc[o].env) + 0.5f) == 1, pi.osc[o].bus1Send, pi.osc[o].bus2Send);
        if (allEnv1 && (noiseCh.on || noiseGain > 0.0f || noiseGainPrev > 0.0f || P (pi.noise.on) >= 0.5f))
            allEnv1 = srcGated (pi.noise.destination, noiseEnvSel == 1, pi.noise.bus1Send, pi.noise.bus2Send);
        canSkipVoice = allEnv1;
    }
    voiceZeroOutput = canSkipVoice;
    const bool wakingFromZero = wasZeroOutput && !voiceZeroOutput;
    if (voiceZeroOutput && !wasZeroOutput)
    {
        filt[0].reset();
        filt[1].reset();
        filtStale[0] = true;
        filtStale[1] = true;
        for (int o = 0; o < 4; ++o)
        {
            osc[o].resetDspState();
            oscPart[o].ok = false;
        }
    }
    // ---- oscillators
    // the groups of keys this period's matrix touched (V7; the pad pressure layer on the Filter 1 cutoff among them): what the oscillators, the sub and the filters read now
    const uint32_t nowTouched = g.referenceControl ? ~0u : touchedGroups();
    if (fresh || (retrigOsc & 15u) != 0)
    {
        for (int o = 0; o < 4; ++o)
        {
            if (!fresh && (retrigOsc >> o & 1u) == 0)
                continue;
            const OscIdx& oi = pi.osc[o];
            const int type = static_cast<int> (P (oi.type) + 0.5f);
            const float startPhase = P (oi.phase) * (1.0f / 360.0f);
            const float randomPhase = type == kOscTypeSub ? 0.0f : clamp01 (P (oi.randomPhase) * 0.01f);
            osc[o].goOn (keepFilters || !fresh);
            osc[o].drawDetune (noteSerial * 16u + static_cast<uint32_t> (o) + 1u);
            if (type == kOscTypeWavetable && randomPhase > 0.0f)
            {
                const int voices = cappedUnisonVoices (static_cast<int> (P (oi.uniVoices) + 0.5f), g.maxUnison, true);
                osc[o].startRandomPhase (startPhase, randomPhase, rng, noteSerial, o, voices);
            }
            else
                osc[o].start (startPhase, randomPhase, rng);
            osc[o].setMorphStagger (WtOsc::morphStaggerSeed (noteSerial, o)); // the morph rebuilds of a chord's voices fall in different periods (WtOsc::setMorphStagger)
        }
    }
    // the field groups of each oscillator part that a slot touched in this period (V7, refresh by group); the reference reads the whole part and needs none
    uint32_t oscFieldsNow[4] = {};
    if (!g.referenceControl && (nowTouched & (15u << kGroupOsc)) != 0)
    {
        if (numTouched >= kNumModSlots) // a full list counts as every key
            oscFieldsNow[0] = oscFieldsNow[1] = oscFieldsNow[2] = oscFieldsNow[3] = kOfAll;
        else
        {
            const uint16_t* masks = oscFieldMask;
            for (int i = 0; i < numTouched; ++i)
            {
                const int gi = static_cast<int> (groupOf[touched[i]]) - kGroupOsc;
                if (gi >= 0 && gi < 4)
                    oscFieldsNow[gi] |= masks[touched[i]];
            }
        }
    }
    std::fill_n (oscCrossPreFader, 4, false);
    noiseRead = g.matrix != nullptr && g.matrix->sourceMask().test (kSrcNoise);
    {
        const SourceMask mSrc = g.matrix != nullptr ? g.matrix->sourceMask() : SourceMask{};
        for (int srcOsc = 0; srcOsc < 4; ++srcOsc)
        {
            const OscIdx& soi = pi.osc[srcOsc];
            if (P (soi.on) < 0.5f)
                continue;
            if (mSrc.test (kSrcOscA + srcOsc))
                oscCrossPreFader[srcOsc] = true;
            const int w[2] = { soi.warpType >= 0 ? static_cast<int> (P (soi.warpType) + 0.5f) : 0,
                               soi.warp2Type >= 0 ? static_cast<int> (P (soi.warp2Type) + 0.5f) : 0 };
            for (int k = 0; k < 2; ++k)
            {
                const int cs = std::max (warpCrossSource (w[k]), spectralCrossSource (w[k]));
                noiseRead = noiseRead || cs == 2;
                if (cs == 0 || cs == 1)
                {
                    int c = 0;
                    for (int j = 0; j < 4; ++j)
                        if (j != srcOsc && c++ == cs)
                        {
                            oscCrossPreFader[j] = true;
                            break;
                        }
                }
                else if (cs == 3)
                {
                    oscCrossPreFader[srcOsc == 3 ? 2 : 3] = true;
                }
            }
        }
    }
    // a content set that replaced the one a sample-type player reads stops that player
    for (int o = 0; o < 4; ++o)
    {
        SB_SECTION (sections::tickOscParams);
        const OscIdx& oi = pi.osc[o];
        const LibKeys& lk = *libk[o];
        const int declaredType = std::clamp (static_cast<int> (P (oi.type) + 0.5f), 0, kOscTypeSub);
        // docs/ARCHITECTURE.md section 5: the plugin tolerates absence of content (built-in tables) and flags it. A Sample, Granular, Spectral or Multisample oscillator whose file is
        // not there plays its built-in wavetable (oscN.wavetable) instead of silence; missingMask () tells the instance view (bit 0..2/8: oscillator 1..4 has no file). Content present: the type as set.
        const bool fileMissing = declaredType >= kOscTypeSample && declaredType <= kOscTypeMultisample
                                 && (g.content == nullptr || (declaredType == kOscTypeMultisample ? g.content->instrument[o] == nullptr : !g.content->sample[o].valid));
        const int type = fileMissing ? kOscTypeWavetable : declaredType;
        const uint32_t missBit = o < 3 ? (1u << o) : (1u << 8);
        if (fileMissing && P (oi.on) >= 0.5f)
            missingBits |= missBit;
        else
            missingBits &= ~missBit;
        const bool isSub = (type == kOscTypeSub);
        const int targetLibType = isSub ? kOscTypeWavetable : type;
        const bool restarted = (retrigOsc >> o & 1u) != 0;
        if (lib[o])
        {
            if (restarted)
                lib[o]->resetForNote (true);
            lib[o]->setType (targetLibType, fresh || restarted);
        }
        const bool fadingFromWt = lib[o] ? lib[o]->fadingFromWavetable() : false;
        oscOn[o] = P (oi.on) >= 0.5f;
        oscWarpOnly[o] = false;
        float foldSemis = 0.0f;   // Key Fold: the notes outside the key range are played as the note an octave (or more) away that is inside
        if (oscOn[o])
        {
            const int kl = static_cast<int> (g.base[oi.keyLow] + 0.5f), kh = static_cast<int> (g.base[oi.keyHigh] + 0.5f);
            const int vl = static_cast<int> (g.base[oi.velLow] + 0.5f), vh = static_cast<int> (g.base[oi.velHigh] + 0.5f);
            const int v127 = static_cast<int> (vel * 127.0f + 0.5f);
            int key = keyNum;
            if (declaredType == kOscTypeWavetable && (key < kl || key > kh) && g.base[oi.keyFold] >= 0.5f)
            {
                key = foldKey (key, kl, kh);
                foldSemis = static_cast<float> (key - keyNum);
            }
            if (key < kl || key > kh || v127 < vl || v127 > vh)
            {
                // outside the ranges: silent; with Key Warp the oscillator keeps running as the source of the warps of the others (it is not routed, see the sources below)
                if (g.base[oi.keyWarp] >= 0.5f)
                    oscWarpOnly[o] = true;
                else
                    oscOn[o] = false;
            }
        }
        OscTick& t = oscTick[o];
        t.jump = g.noSmoothing;
        t.active = oscOn[o];
        const int tapIdx = o;
        if (!oscOn[o])
        {
            // an oscillator that is off: no routing parameters are read (nothing routes it), and no update beyond the minimum
            t.level = 0.0f;
            {
                SB_SECTION (sections::tickOscUpdate);
                // (a silent tick is applied with the next one that is not: WtOsc::deferSilent)
                if (!osc[o].deferSilent (t, g.sampleRate, false, false))
                    osc[o].update (t, g.sampleRate, rng);
                pitchTapOn[tapIdx] = false;
                if (lib[o])
                    lib[o]->updateOff (g.content);
            }
            continue;
        }
        // V7: the part of the oscillator that depends on its keys alone, kept while the epoch is the same. A period in which a slot touched keys of the oscillator reads only the field
        // groups of those keys, and of the keys touched in the period before (they fall back to their knob); the reference (referenceControl) reads the whole part every period.
        OscPart& op = oscPart[o];
        {
            uint32_t fields = kOfAll;
            if (!g.referenceControl && op.ok && g.baseEpoch != 0 && op.epoch == g.baseEpoch)
                fields = oscFieldsNow[o] | op.modFields;
            if (fields != 0)
                fillOscPart (o, op, fields);
            op.modFields = oscFieldsNow[o];
            op.ok = !g.referenceControl;
            op.epoch = g.baseEpoch;
        }
        oscDest[o] = static_cast<int8_t> (op.dest);
        oscBlend[o] = op.blend;
        oscSend[o][0] = op.send[0];
        oscSend[o][1] = op.send[1];
        oscEnvSel[o] = static_cast<int8_t> (op.envSel);
        const ContentSet* cs = g.content;
        const bool vcApplies = vc.mask[o];
        const float vcPan = vcApplies ? vc.pan[o] : 0.0f;
        float subShapeGain = 0.0f;
        if (isSub)
        {
            t.wt = builtinWavetableIfReady (kWavetableSub);
            if (t.wt == nullptr)
                t.wt = builtinWavetableIfReady (kWavetableSaw);
            const float octSemis = static_cast<float> ((static_cast<int> (std::round (op.transpose)) / 12) * 12);
            // without key tracking the sub plays the fixed note (the oscillator's own C3) at every key, as the other oscillators do
            const float subNote = ! op.track ? (op.fixedNote >= 0.5f ? op.fixedNote : 60.0f) : noteSemis + foldSemis;
            // the page of a Sub shows no FIN: only what a route adds to TUNE counts, never a value left from another oscillator type
            const float routedTune = op.tune001 - g.base[static_cast<size_t> (oi.tune)] * 0.01f;
            t.semis = subNote + octSemis + op.rawCoarseSemis + routedTune + (vcApplies ? vc.detuneSemis[o] : 0.0f);
            pitchTap[tapIdx] = t.semis;
            pitchTapOn[tapIdx] = true;
            const int subWf = oi.frame >= 0 ? std::clamp (static_cast<int> (std::round (op.frame * 5.0f)), 0, 5) : 0;
            t.frame = static_cast<float> (subWf) * 0.2f;
            t.frameSpread = 0.0f;
            const float lowestGate = (oi.lowestOnly >= 0 && g.base[static_cast<size_t> (oi.lowestOnly)] >= 0.5f && tunedKey > g.lowestNote + 0.5f) ? 0.0f : 1.0f;
            // Source RMS per shape relative to the six native frames at equal level.
            // Two level/pitch pairs establish the gains; the center of the range is held out.
            constexpr float sourceShapeGain[] = { 0.46753f, 0.47134f, 0.56976f, 0.63096f, 0.37493f, 0.41252f };
            subShapeGain = sourceShapeGain[subWf];
            levelUnit[o] = lowestGate * subShapeGain;
            t.level = op.level * levelUnit[o];
            t.pan = std::clamp (op.pan + vcPan, -1.0f, 1.0f);
            t.panRight = std::clamp (op.panRight + vcPan, -1.0f, 1.0f);
            t.voices = 1;
            t.detuneSemis = 0.0f;
            t.curve = 0.0f;
            t.stack = 0;
            t.stackRepeat = 0;
            t.mode = 0;
            t.spread = 0.0f;
            t.blend = 1.0f;
            t.sub = true;
            t.warp[0] = t.warp[1] = 0;
            t.warpAmount[0] = t.warpAmount[1] = warpCur[o][0] = warpCur[o][1] = 0.0f;
            t.warpPhase[0] = t.warpPhase[1] = 0.0f;
            t.warpSpread[0] = t.warpSpread[1] = 0.0f;
            t.morphType = kMorphNone;
            t.morphAmount = 0.0f;
            t.morphSpread = 0.0f;
            t.smooth = false;
            t.exactBand = ! g.oversample && (synthyboy::measure::off() & synthyboy::measure::kExactBand) == 0;   // the shapes with a jump reach up to 20 kHz, as the wavetables do
            remapInit[o] = false;
            t.oversample = g.oversample;
            t.lowMorph = (g.economy & kEconomyMorph) != 0;
            t.fastMath = (g.economy & kEconomyMath) != 0;
            t.scalarWarp = g.scalarWarp;
            t.blendLevels = g.quality >= 2 && (synthyboy::measure::off() & synthyboy::measure::kLevelBlend) == 0; // tier high: the band limit levels of the plain table read are cross-faded (WtOsc::mipBlend)
            t.shareMorph = g.lowShareMorph;
            t.remap = nullptr;
        }
        else
        {
            const int wtChoice = op.wtChoice;
            // audio thread: the engine resolved the table of this block (a built-in choice: the chosen one when built, else the one the oscillator had, never a substitute; the preset table: the
            // user table of the content) and hands over one table switch at a time (SynthEngine::tableSwitchHold); without an engine the voice looks the choice up itself
            if (g.wtResolved != nullptr)
                t.wt = g.wtResolved[o];
            else
                t.wt = wtChoice == kWavetablePresetTable ? (cs != nullptr ? cs->userTable[o].get() : nullptr) : builtinWavetableIfReady (wtChoice);
            if (t.wt == nullptr)
                t.wt = builtinWavetableIfReady (kWavetableSaw); // the preset table needs its content (a missing file: the saw): the original meaning of the fallback
            // ---- pitch: the coarse term of the pitch mode and the Ratio source
            const bool track = op.track;
            const bool bendTrack = op.bendTrack;
            const float fixedNote = op.fixedNote;   // Fixed Pitch: the note an oscillator without pitch tracking plays; 0 (the default) is the oscillator's own C3
            // an oscillator without pitch tracking and without a fixed note plays from MIDI note 0 (8.18 Hz) plus octave, pitch and coarse
            float base = track ? noteSemis + foldSemis - (bendTrack ? 0.0f : bend) : (fixedNote >= 0.5f ? fixedNote : 0.0f);
            const int pmode = op.pmode;
            const float coarseSemis = op.coarseSemis;
            if (pmode == 1)
            {
                // Ratio SRC: the pitch of another source (as of the last period) replaces the note; a loop, itself or a source that is off is the note
                const int srcIdx = op.ratioSrc; // 0 .. 3 oscillators 1 .. 4
                bool ok = srcIdx >= 0 && srcIdx != tapIdx && srcIdx < 4 && pitchTapOn[srcIdx];
                for (int s = srcIdx, hops = 0; ok && s < 4; ++hops)
                {
                    if (hops >= 4)
                        ok = false;
                    else if (g.base[libk[s]->idx[lk_pitchMode]] < 0.5f)
                        break; // the chain ends at a source that plays its own note
                    else
                    {
                        const int next = static_cast<int> (g.base[libk[s]->idx[lk_ratioSrc]] + 0.5f) - 1;
                        if (next < 0 || next >= 4)
                            break;
                        if (next == tapIdx)
                            ok = false;
                        s = next;
                    }
                }
                if (ok)
                    base = pitchTap[srcIdx];
            }
            t.semis = base + snapTranspose (op.transposeSnap, base, op.transpose) + op.tune001 + coarseSemis + (vcApplies && track ? vc.detuneSemis[o] : 0.0f);
            pitchTap[tapIdx] = t.semis;
            pitchTapOn[tapIdx] = true;
            t.frame = op.frame;
            t.frameSpread = op.frameSpread;
            levelUnit[o] = wavetableLevelGain;
            t.startPhase = P (oi.phase) * (1.0f / 360.0f);
            t.pan = std::clamp (op.pan + vcPan, -1.0f, 1.0f);
            t.panRight = std::clamp (op.panRight + vcPan, -1.0f, 1.0f);
            t.voices = cappedUnisonVoices (op.voicesRaw, g.maxUnison, true);
            t.detuneSemis = op.detuneSemis;
            t.curve = op.curve;
            t.stack = op.stack;
            t.stackRepeat = op.stackRepeat;
            t.mode = op.mode;
            t.spread = op.spread;
            t.blend = op.uniBlend;
            t.sub = false;
            // A tier cap below the voice count of the preset: the capped oscillator takes the gain of the uncapped law (the power ratio of its voice gains)
            if (op.voicesRaw > t.voices)
                levelUnit[o] *= unisonlaw::capGain (op.voicesRaw, t.voices, op.uniBlend, op.spread, type == kOscTypeMultisample);
            t.level = op.level * levelUnit[o];
            if (warpCoefDt != fdt)
            {
                warpCoefDt = fdt;
                warpCoef = 1.0f - std::exp (-fdt / kWarpSmoothSeconds);
            }
            for (int k = 0; k < 2; ++k)
            {
                t.warpSpread[k] = op.warpSpread[k];
                const int from = warpSourceOscillator (o, op.warp[k]);
                const float target = op.warpAmount[k];
                float& now = warpCur[o][k];
                if (from >= 0 && from < 3 && P (pi.osc[from].on) < 0.5f)
                    now = t.warpSpread[k] = 0.0f;   // a warp whose source, Osc 1 .. 3, is off does nothing; a Sub that is off counts as silence (RM lowers the level)
                else
                    now = smoothWarpAmount (op.warp[k], now, target, warpCoef);
            }
            t.warp[0] = op.warp[0];
            t.warpAmount[0] = noiseWarpAmount (op.warp[0], warpCur[o][0]);
            t.warpPhase[0] = op.warpPhase[0];
            t.warp[1] = op.warp[1];
            t.warpAmount[1] = noiseWarpAmount (op.warp[1], warpCur[o][1]);
            t.warpPhase[1] = op.warpPhase[1];
            t.morphType = op.morphType;
            t.morphAmount = op.morphAmount;
            t.morphSpread = op.morphSpread;
            if (t.morphType != kMorphNone && t.wt != nullptr && ! t.wt->spectrumReady() && g.lazySpectra)
            {
                if (wtChoice == kWavetablePresetTable && cs != nullptr && cs->userTable[o] != nullptr)
                {
                    if (g.userSpecSlot != nullptr)
                        requestUserWavetableSpectrum (g.userSpecSlot[o]);
                }
                else
                    requestBuiltinWavetableSpectrum (wtChoice == kWavetablePresetTable ? kWavetableSaw : wtChoice);
            }
            t.smooth = op.smooth;
            if (op.remapOn)
            {
                // frame position remap (02 6.7): the drawn curve of the slot, then a one pole slew with RISE (up) / FALL (down)
                const int rslot = op.remapSlot;
                float target = t.frame;
                if (cs != nullptr && cs->remap[o][rslot].size() == 257)
                {
                    const float xx = clamp01 (t.frame) * 256.0f;
                    const int ci = std::min (static_cast<int> (xx), 255);
                    target = lerp (cs->remap[o][rslot][static_cast<size_t> (ci)], cs->remap[o][rslot][static_cast<size_t> (ci) + 1], xx - static_cast<float> (ci));
                }
                const float ms = target > remapCur[o] ? op.remapRise : op.remapFall;
                if (fresh || !remapInit[o] || ms <= 0.0f)
                    remapCur[o] = target;
                else
                {
                    if (remapCoefMs[o] != ms || remapCoefDt[o] != fdt)
                    {
                        remapCoefMs[o] = ms;
                        remapCoefDt[o] = fdt;
                        remapCoef[o] = 1.0f - std::exp (-fdt * 1000.0f / ms);
                    }
                    remapCur[o] += (target - remapCur[o]) * remapCoef[o];
                }
                remapInit[o] = true;
                t.frame = clamp01 (remapCur[o]);
            }
            else
                remapInit[o] = false;
            t.oversample = g.oversample;
            t.modulator = oscCrossPreFader[o] && !isSub; // a modulator is read in front of the output filter, at the higher rate
            t.lowMorph = (g.economy & kEconomyMorph) != 0;
            t.fastMath = (g.economy & kEconomyMath) != 0;
            t.scalarWarp = g.scalarWarp;
            t.blendLevels = g.quality >= 2 && (synthyboy::measure::off() & synthyboy::measure::kLevelBlend) == 0; // tier high: the band limit levels of the plain table read are cross-faded (WtOsc::mipBlend)
            t.shareMorph = g.lowShareMorph;
            // A single-voice plain table uses the same band limit at every tier. The resource mask
            // already reserves its cycle buffer; multiple unison lanes use the tier policy.
            t.exactBand = (t.blendLevels || op.voicesRaw == 1) && ! t.sub && t.morphType == kMorphNone && t.frameSpread == 0.0f && !t.oversample
                && (synthyboy::measure::off() & synthyboy::measure::kExactBand) == 0;
            t.remap = nullptr;
            if (cs != nullptr)
            {
                const int slot = op.remapSlot;
                if (cs->remap[o][slot].size() == 257)
                    t.remap = cs->remap[o][slot].data();
            }
        }
        oscOutScalePrev[o] = oscOutScale[o];
        if (oscCrossPreFader[o])
        {
            // The sub has WtOsc gain sa + sb = sqrt(2). A warp that reads it gets the shape with its own gain, the sine 0.23 dB below unit peak (m-1261).
            const float crossUnity = isSub ? 0.7071067811865475f * 2.0810f * subShapeGain : 1.0f;
            oscOutScale[o] = t.level / crossUnity;
            t.level = crossUnity;
        }
        else
        {
            oscOutScale[o] = 1.0f;
        }
        oscOutScale[o] *= voiceAmp;
        if (fresh)
        {
            oscOutScalePrev[o] = oscOutScale[o];
            if (startsCold && ! g.noSmoothing)
            {
                setStartGlide (o, op.level, op.pan, op.panRight, voiceAmp, vcPan);
                if (type == kOscTypeWavetable && ! isSub && ! op.remapOn)
                    t.frame = startFrame[o];   // the first period plays the position in front of the note, the change of the frame follows with its cross-fade
            }
        }
        const bool wtRuns = type == kOscTypeWavetable || isSub || fadingFromWt;
        if (wtRuns)
        {
            // the cross modulation entries of the list name the other two oscillators in order
            SB_SECTION (sections::tickOscUpdate);
            osc[o].setSimpleFast (g.simpleOsc);
            osc[o].setSubFilter (isSub);
            const bool deferred = voiceZeroOutput
                ? (t.level > 0.0f && t.wt != nullptr ? osc[o].deferSilentVoice (t, g.sampleRate, true) : osc[o].deferSilent (t, g.sampleRate, true, fresh))
                : osc[o].deferSilent (t, g.sampleRate, true, fresh);
            if (!deferred) // level 0 of this period: the render is exactly zero, the update waits for the next period that is not
            {
                osc[o].update (t, g.sampleRate, rng);
                if (t.morphType != kMorphNone || t.exactBand || osc[o].isMorphActive())
                    osc[o].updateMorph (g.sampleRate, fresh, g.morphCache);
                else
                    osc[o].clearMorphInactive();
            }
        }
        else
        {
            t.active = false;
        }
        if (lib[o] && ((type != kOscTypeWavetable && ! isSub) || lib[o]->libraryRunning()))
        {
            LibParams lp;
            if (!op.libValid)
            {
                for (int i = 0; i < kLibKeyCount; ++i)
                    op.libV[i] = lk.idx[i] >= 0 ? P (lk.idx[i]) : 0.0f;
                op.libValid = op.ok;
            }
            std::copy (std::begin (op.libV), std::end (op.libV), std::begin (lp.v));
            lp.type = type;
            lp.noteSemis = noteSemis;
            lp.noteRaw = static_cast<float> (keyNum);
            lp.transposeTune = op.transpose + op.tune001 + op.coarseSemis;
            lp.zoneTranspose = op.transpose + (mi.transpose >= 0 ? g.base[mi.transpose] : 0.0f); // the key moves by the transpose with its octave and semitone routes, and by the master transpose, before the zone lookup
            lp.pitchTrack = op.track;
            lp.bendTrack = op.bendTrack;
            lp.velocity = velocityTarget;
            lp.bpm = static_cast<float> (g.bpm);
            lp.hostRate = g.sampleRate;
            lp.quality = g.quality;
            lp.grainsPerCloud = g.grainsPerCloud;
            lp.key = keyNum;
            lp.serial = noteSerial;
            lp.switchKey = g.switchKey != nullptr ? g.switchKey[o] : -1;
            lp.scratch = g.spectralScratch;
            lp.referenceKernels = g.scalarContent;
            lp.chokeLatest = g.chokeLatest != nullptr ? g.chokeLatest + o * 256 : nullptr;
            lp.chokeCounter = g.chokeCounter != nullptr ? g.chokeCounter + o : nullptr;
            SB_SECTION (sections::tickOscUpdate);
            lib[o]->update (t, lp, cs, o);
        }
    }

    orderSources();

    // ---- noise
    if (!noiseCh.on && noiseGain == 0.0f && noiseGainPrev == 0.0f && P (pi.noise.on) < 0.5f)
    {
        // off and settled: the rest of the block only prepares what an active noise source needs, and it does all of it again in the period in which the source is switched on
    }
    else
    {
        const NoiseIdx& ni = pi.noise;
        // the key zone of the noise source (KEY RANGE; by default the whole keyboard)
        const bool noiseInZone = ni.keyLow < 0 || (keyNum >= static_cast<int> (P (ni.keyLow) + 0.5f) && keyNum <= static_cast<int> (P (ni.keyHigh) + 0.5f));
        noiseCh.on = P (ni.on) >= 0.5f && noiseInZone;
        noiseCh.dest = static_cast<int> (P (ni.destination) + 0.5f);
        noiseBlend = ni.filterBlend >= 0 ? clamp01 (P (ni.filterBlend) * 0.01f) : 0.0f;
        noiseSend[0] = ni.bus1Send >= 0 ? sendGain (P (ni.bus1Send)) : 0.0f;
        noiseSend[1] = ni.bus2Send >= 0 ? sendGain (P (ni.bus2Send)) : 0.0f;
        noiseGainPrev = noiseGain;
        noiseGain = (noiseCh.on ? levelGain (P (ni.level)) : 0.0f) * voiceAmp;
        noisePan = std::clamp (P (ni.pan) * 0.01f + (vc.mask[4] ? vc.pan[4] : 0.0f), -1.0f, 1.0f);
        {
            uint32_t npBits;
            std::memcpy (&npBits, &noisePan, sizeof npBits);
            if (npBits != noisePanKey)
            {
                noisePanL = unisonlaw::panLeft (noisePan);
                noisePanR = unisonlaw::panRight (noisePan);
                noisePanKey = npBits;
            }
        }
        if (fresh && startsCold && noiseCh.on && ! g.noSmoothing)
            setStartGlide (4, levelGain (P (ni.level)), P (ni.pan) * 0.01f, P (ni.pan) * 0.01f, voiceAmp, vc.mask[4] ? vc.pan[4] : 0.0f);
        noiseStereo = clamp01 (P (ni.stereo) * 0.01f);
        noiseColour = std::clamp (static_cast<int> (P (ni.sample) + 0.5f), 0, 8);
        const float nf = noiseFilterKey >= 0 ? P (noiseFilterKey) : 0.0f;
        noiseFilterAmount = noiseFilterKey >= 0 ? clamp01 (std::fabs (nf * 0.01f)) * (nf < 0.0f ? -1.0f : 1.0f) : 0.0f;
        // noise.type = Sample: a content sample is the source (a missing file plays the generator)
        const ContentSet* ncs = g.content;
        noiseUseSample = noiseCh.on && ni.type >= 0 && P (ni.type) >= 0.5f && ncs != nullptr && ncs->sample[4].valid;
        // Key tracking moves a sample only (its own rate at C5); the generators sound the same at every key.
        // Voice DETUNE is an added tuning offset, independent of keyboard tracking.
        noisePitchSemis = P (ni.pitch) + P (ni.fine) * 0.01f + (noiseUseSample && P (ni.keytrack) >= 0.5f ? noteSemis - 72.0f : 0.0f)
                          + (vc.mask[4] ? vc.detuneSemis[4] : 0.0f);
        // The source plays one noise buffer from its start at every note on (without random phase), so notes that start together carry the same noise: every voice
        // starts its generator from the same seed.
        const bool noiseRestarts = (retrigOsc >> 4 & 1u) != 0;
        if (noiseRestarts)
            noiseBound = nullptr;
        if ((fresh || noiseRestarts) && ! noiseUseSample && P (ni.randomPhase) < 0.5f)
            noiseRng.seed (5u);
        if (noiseUseSample)
        {
            sampleosc::SampleOscParams sp;
            const int loop = static_cast<int> (P (ni.loopMode) + 0.5f);
            sp.loopMode = loop == 2 ? sampleosc::LoopMode::pingPong : (loop == 1 ? sampleosc::LoopMode::forward : sampleosc::LoopMode::none);
            sp.startOffset = clamp01 (P (ni.phase) * 0.01f);
            sp.endOffset = 1.0f;
            sp.loopStart = 0.0f;
            sp.loopEnd = 1.0f;
            sp.fullFileLoop = true;
            sp.doubleRead = true;
            if (fresh || noiseBound != ncs)
            {
                noiseBound = ncs;
                noiseSv.reset();
                if (P (ni.randomPhase) >= 0.5f)
                    sp.startOffset = noiseRng.uni();
                noiseSv.noteOn (60, 1.0f, &ncs->sample[4].view, sp);
            }
            noiseSv.setParams (sp);
            // the Color knob of a sample is its playback rate: 192 semitones down to its left end, 48 up to its right end; with key tracking 64 whole semitones either way
            const bool tracked = P (ni.keytrack) >= 0.5f;
            noiseSv.setSemitoneOffset (noisePitchSemis + (tracked ? std::round (noiseFilterAmount * 64.0f) : noiseFilterAmount * (noiseFilterAmount < 0.0f ? 192.0f : 48.0f)), true);
        }
        else
            noiseBound = nullptr;
    }
    if (wakingFromZero || fresh) // a new note has its own noise level from the first sample, not a ramp from the note this voice played before
        noiseGainPrev = noiseGain;
    // ---- filters
    routing = static_cast<int8_t> (g.base[pi.filterRouting] + 0.5f);
    for (int f = 0; f < 2; ++f)
    {
        if (voiceZeroOutput)
        {
            filtStale[f] = true;
            continue;
        }
        SB_SECTION (sections::tickFilterParams);
        const FilterIdx& fi = pi.filter[f];
        filtOn[f] = P (fi.on) >= 0.5f;
        filtEnv1[f] = P (fi.env1) >= 0.5f;
        filtDest[f] = static_cast<int8_t> (P (fi.destination) + 0.5f);
        filtSend[f][0] = fi.bus1Send >= 0 ? sendGain (P (fi.bus1Send)) : 0.0f;
        filtSend[f][1] = fi.bus2Send >= 0 ? sendGain (P (fi.bus2Send)) : 0.0f;
        const float outputDb = filtOn[f] ? P (fi.level) : 0.0f;   // a filter that is off passes the signal at unity
        // a filter that is off (and was not just started with the note) is not configured: nothing reads its settings, and when it is switched on the settings
        // of that period are taken twice (the smoothing starts at them, as at a note start)
        if (!filtOn[f] && !fresh)
            filtStale[f] = true;
        else
        {
            FilterSettings& s = filtSet[f];
            fillFilterSettings (s, fi, P, PR, fi.cleanMode >= 0 && g.base[fi.cleanMode] >= 0.5f,
                                static_cast<float> (keyNum) + glideOffset, vc.cutoffSemis[f], (g.economy & kEconomyMath) != 0, g.referenceControl ? nullptr : &filtMemo[f]);
            s.scalarOnly = g.scalarFilters;
            s.noSmoothing = g.noSmoothing;
            cutDeltaPrev[f][0] = cutDelta[f][0];
            cutDeltaPrev[f][1] = cutDelta[f][1];
            cutDelta[f][0] = pMod[fi.cutoff];
            cutDelta[f][1] = pModR[fi.cutoff];
            filt[f].draw (g.content != nullptr ? &g.content->filterGraphs[f] : nullptr);
            if (readout != nullptr)
                readout->filterCutoff[f] = s.cutoffHz;
            filt[f].set (s);
            if (fresh && !keepFilters)
                filt[f].reset(); // the smoothers start at the targets of this note, not at the ones of the note this voice played before
            else if (g.noSmoothing)
                filt[f].snapControls();
            if (filtStale[f])
            {
                filt[f].set (s);
                filtStale[f] = false;
            }
        }
        filtLevelPrev[f] = filtLevel[f];
        {
            uint32_t levelBits;
            std::memcpy (&levelBits, &outputDb, sizeof levelBits);
            if (g.referenceControl)
                filtLevel[f] = filterLevelGain (outputDb);
            else
            {
                if (levelBits != lvlKey[f])
                {
                    lvlGain[f] = filterLevelGain (outputDb);
                    lvlKey[f] = levelBits;
                }
                filtLevel[f] = lvlGain[f];
            }
        }
        if (fresh || g.noSmoothing || wakingFromZero)
            filtLevelPrev[f] = filtLevel[f];
    }
    fresh = false;
}

namespace
{
/** The first write into a routing buffer: d[k] = 0.0f + a[k] * g, lane by lane the operations of simd::addScaled on a buffer of +0 (the same +0 + product, so a
    product of -0 gives +0 as before; NEON: the same vmulq / vaddq). */
inline void firstScaled (float* d, const float* a, float g, int n) noexcept
{
    if (n <= 0)
        return;
#if SB_NEON
    const float32x4_t vg = vdupq_n_f32 (g), zero = vdupq_n_f32 (0.0f);
    const int tail = n % 4;
    const int vectorEnd = n - tail;
    for (int k = 0; k < vectorEnd; k += 4)
        vst1q_f32 (d + k, neon::madd (zero, vld1q_f32 (a + k), vg));
    d += vectorEnd;
    a += vectorEnd;
    for (int k = 0; k < tail; ++k)
        d[k] = 0.0f + a[k] * g;
#else
    for (int k = 0; k < n; ++k)
        d[k] = 0.0f + a[k] * g;
#endif
}
/** The same for simd::addTo: d[k] = 0.0f + b[k]. */
inline void firstAdd (float* d, const float* b, int n) noexcept
{
    int k = 0;
#if SB_NEON
    const float32x4_t zero = vdupq_n_f32 (0.0f);
    for (; k + 4 <= n; k += 4)
        vst1q_f32 (d + k, vaddq_f32 (zero, vld1q_f32 (b + k)));
#endif
    for (; k < n; ++k)
        d[k] = 0.0f + b[k];
}
} // namespace

/** The sources that do not depend on the envelopes, the LFOs or the audio: read by the preview pass of a fresh note and by every period. */
void Voice::fillStaticModSources (const TickGlobals& g, float bend, float velocityTarget, const CompiledModCurve* noteCurve, bool velGlide, bool noteGlide, float fdt, float portSeconds) noexcept
{
    for (int m = 0; m < kNumMacros; ++m)
        src[srcMacro (m)] = g.macro[m];
    src[kSrcVelocity] = curvedSource (velocityTarget, nullptr, velCurved, velGlide, fdt, portSeconds);
    src[kSrcNote] = curvedSource (std::clamp ((lastSemis + bend) * (1.0f / 127.0f), 0.0f, 1.0f), noteCurve, noteCurved, noteGlide, fdt, portSeconds);
    src[kSrcAftertouch] = g.channelAftertouch != nullptr ? g.channelAftertouch[chan & 15] : 0.0f;
    src[kSrcPitchWheel] = 0.5f + 0.5f * (g.channelWheel != nullptr ? g.channelWheel[chan & 15] : 0.0f);
    src[kSrcModWheel] = g.channelModWheel != nullptr ? g.channelModWheel[chan & 15] : 0.0f;
    src[kSrcRandom] = randomPerNote;
    src[kSrcReleaseVelocity] = released ? releaseVel : 0.5f;
    src[kSrcSlide] = slide;
    { const float n12 = (lastSemis + bend) * (1.0f / 12.0f); src[kSrcOctNote] = n12 - ffloor (n12); }
    src[kSrcPolyAftertouch] = polyPressure;
    src[kSrcVoiceIndex] = vc.index;
    src[kSrcVoiceMod1] = vcStep >= 0 ? 0.5f + 0.5f * vc.mod1 : 0.0f;
    src[kSrcVoiceMod2] = vcStep >= 0 ? 0.5f + 0.5f * vc.mod2 : 0.0f;
    src[kSrcStereo] = 1.0f;
    src[kSrcActiveVoices] = static_cast<float> (g.activeVoices) * (1.0f / 32.0f);
    src[kSrcNoteOnAlt] = altParity ? 1.0f : 0.0f;
    src[kSrcNoteOnRand2] = rand2;
    src[kSrcNoteOnRandDiscrete] = randDiscrete;
    src[kSrcExpressionX] = 0.5f + 0.5f * exprX;
    src[kSrcFixed] = 1.0f;
}

/** The order in which the oscillators are rendered: one that another reads as its warp modulator (the _OSC, _OSC2 and Sub entries) comes before its reader, which then hears the
    modulator's current samples. A warp of amount 0 reads nothing. Oscillators that read each other in a circle cannot be sorted: the voice then renders sample by sample (sourceCycle)
    and the first of the circle hears the others one sample late; a reader outside the circle still comes after it. */
void Voice::orderSources() noexcept
{
    int index[4] = { 0, 1, 2, 3 };
    if (oscOn[3] && oscPart[3].warp[0] == 0 && oscPart[3].warp[1] == 0) // an unwarped Sub (Osc 4) first
        index[0] = 3, index[1] = 0, index[2] = 1, index[3] = 2;
    unsigned reads[4] = {};
    sourceExtReads = 0;
    for (int o = 0; o < 4; ++o)
        for (int k = 0; k < 2; ++k)
        {
            const float amount = warpCur[o][k];
            const bool live = oscOn[o] && (amount != 0.0f || warpAmountWas[o][k] != 0.0f);
            warpAmountWas[o][k] = amount;
            const int cs = live ? warpCrossSource (oscPart[o].warp[k]) : -1;
            if (cs == 2 || cs >= 4)
                sourceExtReads |= static_cast<uint8_t> (1u << (cs == 2 ? 0 : cs - 3));
            const int src = live ? warpSourceOscillator (o, oscPart[o].warp[k]) : -1;
            if (src >= 0 && oscOn[src])
                reads[o] |= 1u << src;
        }
    unsigned reach[4] = { reads[0], reads[1], reads[2], reads[3] }; // every oscillator each one depends on
    for (int via = 0; via < 4; ++via)
        for (int o = 0; o < 4; ++o)
            if ((reach[o] >> via & 1u) != 0u)
                reach[o] |= reach[via];
    sourceCycle = false;
    unsigned placed = 0;
    for (int done = 0; done < 4; ++done)
    {
        int next = -1;
        for (int i = 0; i < 4 && next < 0; ++i)
            if ((placed >> index[i] & 1u) == 0u && (reads[index[i]] & ~placed) == 0u)
                next = index[i];
        for (int i = 0; i < 4 && next < 0; ++i) // a circle: its first one that waits for the circle only
            if (const int o = index[i]; (placed >> o & 1u) == 0u && (reach[o] >> o & 1u) != 0u)
            {
                bool own = true;
                for (int j = 0; j < 4; ++j)
                    own = own && ((reach[o] & ~placed) >> j & 1u) * (1u - (reach[j] >> o & 1u)) == 0u;
                if (own)
                    next = o, sourceCycle = true;
            }
        sourceOrder[done] = static_cast<uint8_t> (next);
        placed |= 1u << next;
    }
    for (int o = 0; o < 4; ++o)
        sourceReads[o] = static_cast<uint8_t> (reads[o]);
}

void Voice::render (const MixOut& out, int n, int t0) noexcept
{
    if (n > 0)
        renderedSinceStart_ = true;
    if (t0 + n <= spanEnd && !sourceCycle)
    {
        renderSpan (out, n, t0, 0);
        return;
    }
    int done = 0;
    while (done < n && active)
    {
        const int pos = t0 + done;
        if (pos == spanEnd)
            tick (*gl, index, pos);
        const int count = sourceCycle ? 1 : std::min (n - done, spanEnd - pos);
        renderSpan (out, count, pos, done);
        done += count;
    }
}

/** The first point of a drawn LFO that starts with the note (0 .. 1): what the LFO gives in front of the note. False: the LFO does not start on that point. */
bool Voice::lfoFirstPoint (int l, const TickGlobals& g, float& value) const noexcept
{
    const LfoIdx& li = pidx->lfo[l];
    const int syncType = static_cast<int> (g.base[li.syncType] + 0.5f);
    if ((syncType != 0 && syncType != 2) || g.base[li.shape] != 12.0f || g.base[li.phase] != 0.0f || g.base[li.direction] != 0.0f || g.base[li.stereo] != 0.0f
        || (li.mono >= 0 && g.base[li.mono] >= 0.5f) || g.lfoContent == nullptr || ! g.lfoContent->lfo[static_cast<size_t> (l)].present)
        return false;
    value = evaluateCustomStartY (g.lfoContent->lfo[static_cast<size_t> (l)], src);
    return true;
}

/** Sets the factors of the first milliseconds of a source (0 .. 3 oscillators, 4 noise): its gain per side in front of the note over the one it has now. */
void Voice::setStartGlide (int o, float level, float pan, float panRight, float amp, float shift) noexcept
{
    const auto at = [shift] (float p) { return std::clamp (p + shift, -1.0f, 1.0f); };
    const float before = startLevel[o] * startAmp;
    const float from[2] = { before * unisonlaw::panLeft (at (startPan[o])), before * unisonlaw::panRight (at (startPan[o])) };
    const float to[2] = { level * amp * unisonlaw::panLeft (at (pan)), level * amp * unisonlaw::panRight (at (panRight)) };
    for (int ch = 0; ch < 2; ++ch)
    {
        startRest[o][ch] = std::fabs (to[ch]) > 1.0e-5f ? std::clamp (from[ch] / to[ch] - 1.0f, -100.0f, 100.0f) : 0.0f;
        startGlide |= std::fabs (startRest[o][ch]) > 1.0e-3f;
    }
}

/** The gain of a source closes 5 % of its gap to the value of the note on each of the two reads per sample (docs/dsp-knowledge/voice-control.md). */
void Voice::glideFromStart (int o, float* l, float* r, int n) noexcept
{
    float* const side[2] = { l, r };
    for (int ch = 0; ch < 2; ++ch)
    {
        float rest = startRest[o][ch];
        if (rest == 0.0f)
            continue;
        for (int k = std::max (0, kStartDelay - startAge); k < n; ++k)
        {
            side[ch][k] *= 1.0f + rest;
            rest *= 0.9025f;
        }
        startRest[o][ch] = std::fabs (rest) < 1.0e-4f ? 0.0f : rest;
    }
}

// The matrix supplies the end-of-span level. For a direct custom LFO route
// the carrier needs the knob at each host frame, including a corner or wrap
// inside the span. The two carrier phases smooth the same frame's target.
const float* Voice::lfoLevelTargets (int o, int pos, int n, float* targets) const noexcept
{
    if (!oscTick[o].exactBand || oscPart[o].voicesRaw != 1 || oscCrossPreFader[o] || !gl->matrix || !gl->lfoContent)
        return nullptr;
    const auto& route = gl->matrix->lfoLevelRoute (o);
    if (route.lfo < 0)
        return nullptr;
    const LfoIdx& li = pidx->lfo[route.lfo];
    const auto& shape = gl->lfoContent->lfo[route.lfo];
    const float* base = gl->base;
    const int sync = static_cast<int> (base[li.sync] + 0.5f);
    if (!shape.present || shape.anyMod || shape.path || base[li.shape] != 12 || base[li.syncType] != 0 || sync != kLfoTempo
        || base[li.smooth] >= 0.5f || base[li.fadeIn] > 0 || base[li.direction] != 0 || (li.swing >= 0 && base[li.swing] > 0) || base[li.stereo] != 0)
        return nullptr;
    const double beatStep = gl->bpm / (120.0 * gl->sampleRate);
    if (base[li.delay] > 0 && syncedDelayTime <= base[li.delay] * 0.001 + 0.5 * beatStep)
        return nullptr; // the existing gate holds the first point, even when followed by a vertical jump
    const int frames = spanEnd - spanStart;
    const float rate = lfoRateHz (sync, 0, static_cast<int> (base[li.division] + 0.5f), gl->bpm, 0, 0, 0, 0);
    const double step = vc.lfoFactor * rate / gl->sampleRate;
    const double end = lfoCore[route.lfo].offset + static_cast<double> (base[li.phase]) / 360.0;
    const double start = end - step * frames;
    const auto& fixed = shape.fixed;
    // A flat segment spanning the whole tick already has the correct scalar target.
    const double cycle = std::floor (end);
    if (start >= cycle)
    {
        const auto first = fixed.points.begin();
        const auto last = first + fixed.numPoints;
        const auto next = std::upper_bound (first, last, start - cycle,
            [] (double phase, const shapes::Point& point) { return phase < point.x; });
        if (next != first && next != last && end - cycle < next->x && (next[-1].step || next[-1].y == next->y))
            return nullptr;
    }
    const float baseKnob = std::max (0.0f, base[pidx->osc[o].level] * 0.01f);
    for (int k = 0; k < n; ++k)
    {
        const double phase = end - (frames - pos - k - 1) * step;
        const float value = clamp01 (fixed.evaluate (static_cast<float> (phase - std::floor (phase))));
        const float knob = clamp01 (baseKnob + (route.offset + value * route.scale));
        targets[k] = (knob * knob) * levelUnit[o];
    }
    return targets;
}

void Voice::renderSpan (const MixOut& out, int n, int t0, int outOffset) noexcept
{
    const int rampPos = t0 - spanStart;
    const int frames = spanEnd - spanStart;
    nextControlSample = static_cast<uint8_t> (t0 + n);
    const auto meterSource = [&] (int strip, const float* left, const float* right)
    {
        if (out.meterL == nullptr || out.meterR == nullptr) return;
        simd::addTo (out.meterL[strip] + outOffset, left, n);
        simd::addTo (out.meterR[strip] + outOffset, right, n);
    };

    if (!active || n <= 0 || n > kControlPeriod)
        return;
    if (voiceZeroOutput)
    {
        const bool ref = gl->referenceControl;
        for (int o = 0; o < 4; ++o)
        {
            if (oscOn[o])
                osc[o].advanceSilentPhases (rampPos, n, frames);
            if (!ref)
                std::fill (oscMono[o] + t0, oscMono[o] + t0 + n, 0.0f);
            srcLevel[o] = 0.0f;
        }
        if (!ref)
            for (auto& mono : extMono)
                std::fill (mono + t0, mono + t0 + n, 0.0f);
        srcLevel[4] = srcLevel[5] = srcLevel[6] = 0.0f;
        for (int tg = 0; tg < 4; ++tg)
            lastBusL[tg] = lastBusR[tg] = 0.0f;
        outL = outR = 0.0f;
        lastLevel = 0.0f;
        return;
    }
    SB_SECTION (sections::renderOther);
    const float invP = frames == kControlPeriod ? 1.0f / kControlPeriod : 1.0f / static_cast<float> (frames);
    // A single wavetable with both voice filters bypassed has a common
    // amplitude gate for all its outputs. Its measured output filter follows ENV1.
    const bool plainAmpRoute = !filtOn[0] && !filtOn[1] && filtEnv1[0] && filtEnv1[1]
        && !noiseCh.on && std::count (std::begin (oscOn), std::end (oscOn), true) == 1
        && (gl->usedSources & SourceMask (((uint64_t (1) << 7) - 1) << kSrcOscA)).none();
    ampPreFiltered = false;
    float ampK[kControlPeriod];
    if (ampRampStart == 0 && ampRampEnd == kControlPeriod)
        simd::rampLerp (ampK, ampPrev, ampCur, t0, n, invP);
    else
    {
        const int rampSamples = std::clamp (ampRampEnd - t0, 0, n);
        if (rampSamples > 0)
            simd::rampLerp (ampK, ampPrev, ampCur, t0 - ampRampStart, rampSamples, 1.0f / static_cast<float> (ampRampEnd - ampRampStart));
        std::fill (ampK + rampSamples, ampK + n, ampCur);
    }
    // Interpolate the exponential release itself between its control endpoints.
    // The sample increments form a geometric series; one exponent per span
    // gives the multiplier for the whole audio-rate ramp.
    if (plainAmpRoute && released && !killFading && !env[0].finished() && ampPrev != ampCur && envCache[0].release > 0.0f)
    {
        const int length = ampRampEnd - ampRampStart;
        const int count = std::clamp (ampRampEnd - t0, 0, n);
        const double slope = envCache[0].releaseCurve / (env[0].releaseLength (envCache[0].release) * gl->sampleRate);
        if (count > 0 && std::fabs (slope * length) > 1.0e-5)
        {
            const double scale = (ampCur - ampPrev) / std::expm1 (slope * length);
            const double multiplier = std::exp (slope);
            double power = multiplier; // of the first sample of the ramp: a split at t0 gives the same steps
            for (int k = ampRampStart; k < t0; ++k)
                power *= multiplier;
            for (int k = 0; k < count; ++k)
            {
                ampK[k] = static_cast<float> (ampPrev + scale * (power - 1.0));
                power *= multiplier;
            }
        }
    }
    float oscL[4][kControlPeriod], oscR[4][kControlPeriod];
    // the targets: 0 Main, 1 Bus 1, 2 Bus 2, 3 Direct; "E" = through the amplitude envelope (env 1 on), "N" = past it
    // only the targets and filter inputs that something is added to are cleared (usedT / usedFin); the rest is never read
    // [0] = N, [1 .. 4] = through Env 1 .. 4 (a Noise gated by Env 2 .. Env 4 adds into [2] .. [4])
    float tX_L[5][4][kControlPeriod], tX_R[5][4][kControlPeriod];
    float fin_L[2][kControlPeriod], fin_R[2][kControlPeriod];
    float fout_L[2][kControlPeriod], fout_R[2][kControlPeriod];
    // the mono outputs of Noise, Filter 1 and Filter 2 of this chunk (the modulators of the warps in the next one). V6: written straight into extMono (nothing reads extMono after the
    // oscillators of this chunk), and only the samples of a source that is off are zeroed; the reference (TickGlobals::referenceControl) fills a zeroed local array and copies it.
    const bool ref = gl->referenceControl;
    float extNextRef[3][kControlPeriod];
    if (ref)
        std::memset (extNextRef, 0, sizeof extNextRef);
    float (*const extNext)[kControlPeriod] = ref ? extNextRef : extMono;
    bool extNoiseWritten = false;
    bool usedT[5][4] = {}; // [0 none, 1 .. 4 through Env 1 .. 4][target]
    bool usedFin[2] = {};
    // V6: the first write into a buffer is 0 + a * g (firstScaled), no fill with zeros before it; a buffer read with nothing written into it (a filter input) is zeroed then
    auto touchFin = [&] (int f)
    {
        if (!usedFin[f])
        {
            std::fill (fin_L[f], fin_L[f] + kControlPeriod, 0.0f);
            std::fill (fin_R[f], fin_R[f] + kControlPeriod, 0.0f);
            usedFin[f] = true;
        }
    };

    auto addScaled = [&] (float* dl, float* dr, const float* a, const float* b, float g)
    {
        simd::addScaled (dl, a, g, n);
        simd::addScaled (dr, b, g, n);
    };
    auto mixPeriod = [&] (float* dl, float* dr, const float* a, const float* b, float gain, bool& used)
    {
        if (used)
        {
            simd::addScaled (dl, a, gain, kControlPeriod);
            simd::addScaled (dr, b, gain, kControlPeriod);
        }
        else
        {
            firstScaled (dl, a, gain, kControlPeriod);
            firstScaled (dr, b, gain, kControlPeriod);
            used = true;
        }
    };
    auto toFin = [&] (int f, const float* a, const float* b, float g)
    {
        if (n == kControlPeriod && !ref)
            return mixPeriod (fin_L[f], fin_R[f], a, b, g, usedFin[f]);
        if (!usedFin[f] && !ref)
        {
            firstScaled (fin_L[f], a, g, n);
            firstScaled (fin_R[f], b, g, n);
            usedFin[f] = true;
            return;
        }
        touchFin (f);
        addScaled (fin_L[f], fin_R[f], a, b, g);
    };
    auto toTarget = [&] (int target, int env1, const float* a, const float* b, float g)
    {
        float* zl = tX_L[env1][target];
        float* zr = tX_R[env1][target];
        if (n == kControlPeriod && !ref)
            return mixPeriod (zl, zr, a, b, g, usedT[env1][target]);
        if (!usedT[env1][target])
        {
            usedT[env1][target] = true;
            if (!ref)
            {
                firstScaled (zl, a, g, n);
                firstScaled (zr, b, g, n);
                return;
            }
            std::fill (zl, zl + kControlPeriod, 0.0f);
            std::fill (zr, zr + kControlPeriod, 0.0f);
        }
        addScaled (zl, zr, a, b, g);
    };
    auto toBuses = [&] (int env, const float* a, const float* b, float g1, float g2)
    {
#if SB_NEON
        if (!ref && n == kControlPeriod && g1 > 0.0f && g2 > 0.0f && usedT[env][1] == usedT[env][2])
        {
            // Both taps read the same source. Keep its samples in registers across the sends.
            const auto mix = [&] (float* d1, float* d2, const float* x, bool add)
            {
                const auto zero = vdupq_n_f32 (0.0f);
                for (int k = 0; k < kControlPeriod; k += 4)
                {
                    const auto v = vld1q_f32 (x + k);
                    vst1q_f32 (d1 + k, neon::maddN (add ? vld1q_f32 (d1 + k) : zero, v, g1));
                    vst1q_f32 (d2 + k, neon::maddN (add ? vld1q_f32 (d2 + k) : zero, v, g2));
                }
            };
            mix (tX_L[env][1], tX_L[env][2], a, usedT[env][1]);
            mix (tX_R[env][1], tX_R[env][2], b, usedT[env][1]);
            usedT[env][1] = usedT[env][2] = true;
            return;
        }
#endif
        if (g1 > 0.0f)
            toTarget (1, env, a, b, g1);
        if (g2 > 0.0f)
            toTarget (2, env, a, b, g2);
    };
    const uint32_t effectiveSolo = gl != nullptr ? gl->mixerSoloMask : 0u;
    const uint32_t muteMask = gl != nullptr ? gl->mixerMuteMask : 0u;
    const bool anySolo = (effectiveSolo != 0);

    // Mute flags
    const bool f0Muted = (muteMask & (1u << 5)) != 0;
    const bool f1Muted = (muteMask & (1u << 6)) != 0;

    bool b1LeadsToSolo = false, b2LeadsToSolo = false;
    bool f1LeadsToSolo = false, f2LeadsToSolo = false;
    bool f1Reached = false, f2Reached = false;
    auto isSrcSolo = [effectiveSolo] (int srcId) noexcept { return (effectiveSolo & (1u << srcId)) != 0; };
    if (anySolo)
    {
        uint32_t edges = 0;
        for (int o = 0; o < 4; ++o)
            if (oscOn[o] && !oscWarpOnly[o])
            {
                edges |= mixerFilterBits (o, oscDest[o], oscBlend[o]);
                for (int b = 0; b < 2; ++b)
                    if (oscSend[o][b] > 0.0f) edges |= mixerSendBit (o, b);
            }
        if (noiseCh.on && (noiseGain > 0.0f || noiseGainPrev > 0.0f))
        {
            edges |= mixerFilterBits (4, noiseCh.dest, noiseBlend);
            for (int b = 0; b < 2; ++b)
                if (noiseSend[b] > 0.0f) edges |= mixerSendBit (4, b);
        }
        for (int f = 0; f < 2; ++f)
            for (int b = 0; b < 2; ++b)
                if (filtSend[f][b] > 0.0f) edges |= mixerSendBit (5 + f, b);
        const auto closure = computeMixerRouteState (effectiveSolo, muteMask, [&] (int index) noexcept {
            return gl->base[index];
        }, edges);
        b1LeadsToSolo = closure.busLeads[0];
        b2LeadsToSolo = closure.busLeads[1];
        f1LeadsToSolo = closure.filterLeads[0];
        f2LeadsToSolo = closure.filterLeads[1];
        f1Reached = closure.filterReached[0];
        f2Reached = closure.filterReached[1];
        if (out.mixerRoutes != nullptr)
            *out.mixerRoutes |= closure.activeMask();
    }

    // a source: its destination (0 Filter 1, 1 Filter 2, 2 both, 3 Effects, 4 Direct Out, 5 Filter blend, 6 None) and its taps to the buses
    auto route = [&] (int srcId, int dest, int env1, const float* a, const float* b, float blend, float send1, float send2)
    {
        const bool srcMuted = srcId >= 0 && (muteMask & (1u << srcId)) != 0;
        if (srcMuted)
            return;

        float gFin1 = 1.0f;
        float gFin2 = 1.0f;
        float gMain = 1.0f;
        float gDirect = 1.0f;
        float gSend1 = 1.0f;
        float gSend2 = 1.0f;

        if (anySolo)
        {
            const bool srcSolo = srcId >= 0 && isSrcSolo (srcId);

            gFin1 = (srcSolo || f1LeadsToSolo) ? 1.0f : 0.0f;
            gFin2 = (srcSolo || f2LeadsToSolo) ? 1.0f : 0.0f;
            gMain = srcSolo ? 1.0f : 0.0f;
            gDirect = srcSolo ? 1.0f : 0.0f;
            gSend1 = (srcSolo || b1LeadsToSolo) ? 1.0f : 0.0f;
            gSend2 = (srcSolo || b2LeadsToSolo) ? 1.0f : 0.0f;
        }

        // a filter that runs at the double rate delays what passes it by the round trip of its half-band pair, the source filter does not: what goes past the filters (Main, Direct, the sends)
        // takes the same round trips, in series those of both filters
        const float* sl = a;
        const float* sr = b;
        float lateL[kControlPeriod], lateR[kControlPeriod];
        if (srcId >= 0 && (dest == 3 || dest == 4 || (send1 > 0.0f && gSend1 > 0.0f) || (send2 > 0.0f && gSend2 > 0.0f)))
            for (int f = 0; f < 2; ++f)
                if (filtOn[f] && filt[f].hasLatency() && (sl == a || routing != 0))
                {
                    filt[f].matchLatency (sl, sr, lateL, lateR, n, 2 + srcId);
                    sl = lateL;
                    sr = lateR;
                }
        switch (dest)
        {
            case 0: if (gFin1 > 0.0f) toFin (0, a, b, gFin1); break;
            case 1: if (gFin2 > 0.0f) toFin (1, a, b, gFin2); break;
            case 2:
                if (gFin1 > 0.0f) toFin (0, a, b, gFin1);
                if (gFin2 > 0.0f) toFin (1, a, b, gFin2);
                break;
            case 3: if (gMain > 0.0f) toTarget (0, env1, sl, sr, gMain); break;
            case 4: if (gDirect > 0.0f) toTarget (3, env1, sl, sr, gDirect); break;
            case 5: // filter blend (0 = Filter 1 only)
                if (gFin1 > 0.0f) toFin (0, a, b, (1.0f - blend) * gFin1);
                if (gFin2 > 0.0f) toFin (1, a, b, blend * gFin2);
                break;
            default: break;
        }
        toBuses (env1, sl, sr, send1 * gSend1, send2 * gSend2);
    };

    // ---- sources
    for (int e = 0; e < 3; ++e)
        if ((sourceExtReads >> e & 1u) != 0u)
        {
            std::copy_n (extMono[e] + t0, n, extMod[e]);
            const float following = extMono[e][std::min (t0 + n, kControlPeriod - 1)];   // still the last period: a period split by an event reads what a whole one reads
            WtOsc::spreadModulator (extMod[e], n, t0 + n < kControlPeriod ? &following : nullptr);
        }
    for (int step = 0; step < 4; ++step)
    {
        const int o = sourceOrder[step];
        if (!oscOn[o])
            continue; // nothing reads oscL / oscR of an oscillator that is off (route () is not reached)
        SB_OSC_SECTION(o);
        const float* cross2[6]; // the modulators of the warps at twice the host rate (WtOsc::render), for the wavetable type
        static constexpr float kSilence[2 * kControlPeriod + 1] = {};
        float weighted[4][2 * kControlPeriod + 1];
        auto modulatorOf = [&] (int j) noexcept -> const float*
        {
            if (((sourceReads[o] >> j) & 1u) == 0u) // not read, or off
                return kSilence;
            const float weight = j != 3 ? kOscModulatorGain : kOsc4ModulatorGain;
            for (int k = 0; k < 2 * n + 1; ++k)
                weighted[j][k] = oscMod[j][k] * weight;
            return weighted[j];
        };
        int c = 0;
        for (int j = 0; j < 4; ++j)
            if (j != o && c < 2)
                cross2[c++] = modulatorOf (j);
        cross2[2] = extMod[0];                    // Noise
        float ringNoise[2 * kControlPeriod + 1];
        if (oscPart[o].warp[0] == kWarpRmNoise || oscPart[o].warp[1] == kWarpRmNoise)
        {
            const float amount = warpCur[o][oscPart[o].warp[0] == kWarpRmNoise ? 0 : 1], from = ringNoiseAmount[o] < 0.0f ? amount : ringNoiseAmount[o];
            const float step = (amount - from) / static_cast<float> (2 * std::max (n, kControlPeriod - rampPos));   // to the end of the period, also when an event splits it
            for (int k = 0; k < 2 * n + 1; ++k)
                ringNoise[k] = extMod[0][k] * (from + step * static_cast<float> (k));
            ringNoiseAmount[o] = rampPos + n >= kControlPeriod ? amount : from + step * static_cast<float> (2 * n);
            cross2[2] = ringNoise;
        }
        cross2[3] = modulatorOf (o == 3 ? 2 : 3); // Z: Osc 4 for Osc 1..3, Osc 3 for Osc 4
        cross2[4] = extMod[1];                    // Filter 1
        cross2[5] = extMod[2];                    // Filter 2
        float w0 = 1.0f, w1 = 1.0f;
        if (lib[o] && (lib[o]->type() != kOscTypeWavetable || lib[o]->libraryRunning()))
            lib[o]->wavetableWeights (t0, n, w0, w1);
        float rawL[kControlPeriod], rawR[kControlPeriod];
        const bool meterRaw = out.meterL != nullptr && out.meterR != nullptr;
        bool filtered = false;
        const bool modulates = (((sourceReads[0] | sourceReads[1] | sourceReads[2] | sourceReads[3]) >> o) & 1u) != 0u; // another oscillator reads this one as its warp modulator
        float mono[2 * kControlPeriod + 1] = {};
        if (w0 > 0.0f || w1 > 0.0f)
        {
            const bool gate = plainAmpRoute && oscEnvSel[o] == 1 && w0 == 1.0f && w1 == 1.0f
                && (!lib[o] || !lib[o]->libraryRunning());
            float levelTargets[kControlPeriod];
            const float* levels = lfoLevelTargets (o, rampPos, n, levelTargets);
            filtered = osc[o].render (rampPos, n, oscL[o], oscR[o], cross2, gl->sampleRate, gate ? ampK : nullptr,
                                      gate && meterRaw ? rawL : nullptr, gate && meterRaw ? rawR : nullptr, frames, levels, modulates ? mono : nullptr);
            ampPreFiltered |= filtered;
            if (w0 != 1.0f || w1 != 1.0f)
            {
                // (k + 1) / n = (k + 1) * (1 / n) exactly when n is a power of two (see WtOsc::render)
                const bool nPow2 = (n & (n - 1)) == 0;
                const float invN = 1.0f / static_cast<float> (n);
                for (int k = 0; k < n; ++k)
                {
                    const float g = lerp (w0, w1, nPow2 ? static_cast<float> (k + 1) * invN : static_cast<float> (k + 1) / static_cast<float> (n));
                    oscL[o][k] *= g;
                    oscR[o][k] *= g;
                    mono[2 * k] *= g;
                    mono[2 * k + 1] *= g;
                    if (k == n - 1)
                        mono[2 * n] *= g;
                }
            }
        }
        else
        {
            std::fill (oscL[o], oscL[o] + n, 0.0f);
            std::fill (oscR[o], oscR[o] + n, 0.0f);
        }
        if (lib[o] && lib[o]->libraryRunning())
        {
            float tl[kControlPeriod], tr[kControlPeriod];
            // the other types read the modulators at the host rate
            const float* cross[6] = { oscMono[o == 0 ? 1 : 0] + t0, oscMono[o < 2 ? 2 : 1] + t0, extMono[0] + t0, oscMono[o == 3 ? 2 : 3] + t0, extMono[1] + t0, extMono[2] + t0 };
            float hostRate[6][kControlPeriod];
            for (int k = 0; k < 2; ++k)
                if (const int cs = warpCrossSource (oscPart[o].warp[k]); cs >= 0)
                {
                    for (int i = 0; i < n; ++i)
                        hostRate[cs][i] = cross2[cs][2 * i];
                    cross[cs] = hostRate[cs];
                }
            if (modulates)
            {
                float spread[2 * kControlPeriod + 1];
                const bool preRender = !sourceCycle && sourceReads[o] == 0u
                    && warpCrossSource (oscPart[o].warp[0]) < 0 && warpCrossSource (oscPart[o].warp[1]) < 0
                    && spectralCrossSource (oscPart[o].warp[0]) < 0 && spectralCrossSource (oscPart[o].warp[1]) < 0;
                { SB_SECTION (sections::oscLib); lib[o]->renderModulatedChunk (t0, rampPos, n, spanEnd, tl, tr, spread, cross, invP, preRender); }
                simd::addTo (mono, spread, 2 * n + 1);
            }
            else
            {
                lib[o]->invalidatePeriod();
                { SB_SECTION (sections::oscLib); lib[o]->render (rampPos, n, tl, tr, cross, invP, nullptr); }
            }
            simd::addTo (oscL[o], tl, n);
            simd::addTo (oscR[o], tr, n);
        }
        // The optional ungated carrier belongs only to the meter; control/voice state must not depend on display requests.
        simd::halfSum (oscMono[o] + t0, oscL[o], oscR[o], n);
        if (modulates)
            std::copy_n (mono, 2 * n + 1, oscMod[o]);
        srcLevel[o] = oscMono[o][t0 + n - 1];
        if (oscOutScale[o] != 1.0f || oscOutScalePrev[o] != 1.0f)
        {
            float gk[kControlPeriod];
            simd::rampLerp (gk, oscOutScalePrev[o], oscOutScale[o], rampPos, n, invP);   // over the period, not over this piece of it
            simd::mulBy (oscL[o], gk, n);
            simd::mulBy (oscR[o], gk, n);
        }
        if (startGlide)
            glideFromStart (o, oscL[o], oscR[o], n);
        if (oscWarpOnly[o])
            continue;   // Key Warp: out of its key range the oscillator only warps the others (its signal is in oscMono), it is not routed and not in the mixer strips
        meterSource (o, filtered && meterRaw ? rawL : oscL[o], filtered && meterRaw ? rawR : oscR[o]);
        route (o, oscDest[o], oscEnvSel[o], oscL[o], oscR[o], oscBlend[o], oscSend[o][0], oscSend[o][1]);
    }
    if (noiseCh.on && (noiseRead || noiseGain > 0.0f || noiseGainPrev > 0.0f))
    {
        SB_SECTION (sections::noise);
        // noise.pitch: the generator played at another rate (down: the band shrinks, up: white but quieter) and noise.filter
        const NoiseCoeffs& nc = noiseCoeffs.get (noisePitchSemis, noiseFilterAmount, gl->sampleRate);
        const float pitchGain = nc.pitchGain, lpC = nc.lpC;
        const float fa = noiseColour == 3 ? 0.0f : noiseFilterAmount;   // (Color sets the density of the Geiger clicks, it does not filter them)
        const GeigerClicks geiger = noiseColour == 3 ? geigerClicks (noiseColourK, 0.5f + 0.5f * noiseFilterAmount) : GeigerClicks();
        const float nb0 = nc.b0, nb1 = nc.b1, nb2 = nc.b2, na1 = nc.a1, na2 = nc.a2;
        auto shapeNoiseCh = [&] (int ch, float x) noexcept
        {
            float* lp = noiseLp[ch];
            if (lpC < 1.0f)
                for (int i = 0; i < 4; ++i)
                    x = (lp[i] += lpC * (x - lp[i]));
            x *= pitchGain;
            float* f = noiseFilt[ch];
            if (std::fabs (fa) <= 1.0e-4f)
                return x;
            const float y = nb0 * x + f[0];
            f[0] = flushDenormal (nb1 * x - na1 * y + f[1]);
            f[1] = flushDenormal (nb2 * x - na2 * y);
            return y;
        };
        auto shapeNoise = [&] (float& l, float& r) noexcept
        {
            l = shapeNoiseCh (0, l);
            r = shapeNoiseCh (1, r);
        };
        float nl[kControlPeriod], nr[kControlPeriod];
        const float gl2 = noisePanL, gr2 = noisePanR;
        // a warp reads the noise in front of its level and pan (like an oscillator)
        float* const readAs = noiseRead ? extNext[0] + t0 : nullptr;
        if (noiseUseSample)
        {
            noiseSv.process (nl, nr, n);
            if (readAs != nullptr)
                for (int k = 0; k < n; ++k)
                    readAs[k] = kNoiseSampleReadGain * (nl[k] + nr[k]);
            for (int k = 0; k < n; ++k)
            {
                const float t = static_cast<float> (rampPos + k + 1) * invP;
                const float g = lerp (noiseGainPrev, noiseGain, t);
                nl[k] *= g * gl2;
                nr[k] *= g * gr2;
            }
        }
        else
        {
            const bool fastNoise = (gl->economy & kEconomyMath) != 0;
            const float lScale = gl2 * kNoiseGeneratorGain, rScale = gr2 * kNoiseGeneratorGain;
            for (int k = 0; k < n; ++k)
            {
                const float t = static_cast<float> (rampPos + k + 1) * invP;
                const float g = lerp (noiseGainPrev, noiseGain, t);
                float a = noiseSample (noiseColour, noiseState[0], noiseRng, noiseColourK, fastNoise, geiger);
                // Stereo adds a second noise to the left and takes it from the right: the sum keeps its level, each side gains up to 3 dB
                const float side = noiseStereo > 0.0f ? noiseStereo * noiseSample (noiseColour, noiseState[1], noiseRng, noiseColourK, fastNoise, geiger) : 0.0f;
                float b = a - side;
                a += side;
                if (noiseColour <= 3)
                    shapeNoise (a, b);
                if (readAs != nullptr)
                    readAs[k] = kNoiseReadGain * (a + b);
                nl[k] = a * g * lScale;
                nr[k] = b * g * rScale;
            }
        }
        extNoiseWritten = readAs != nullptr;
        srcLevel[4] = readAs != nullptr ? readAs[n - 1] : 0.0f;
        if (startGlide)
            glideFromStart (4, nl, nr, n);
        meterSource (4, nl, nr);
        if (noiseGain > 0.0f || noiseGainPrev > 0.0f)
            route (4, noiseCh.dest, noiseEnvSel, nl, nr, noiseBlend, noiseSend[0], noiseSend[1]);
    }

    // ---- filters (series routing feeds one into the other)
    auto runFilter = [&] (int f)
    {
        if (!filtOn[f] && !usedFin[f])
        {
            std::fill (extNext[1 + f] + t0, extNext[1 + f] + t0 + n, 0.0f);
            srcLevel[5 + f] = 0.0f;
            return;
        }
        touchFin (f);
        if (filtOn[f])
        {
            SB_SECTION (f == 0 ? sections::filter1 : sections::filter2);
            bool hasAudioCut = false;
            const AudioCutoffState* const audioCut = audioCutState();
            if (audioCut != nullptr && audioCut->count > 0 && gl != nullptr && gl->matrix != nullptr)
            {
                for (int m = 0; m < audioCut->count; ++m)
                    if (audioCut->mods[m].filter == f) { hasAudioCut = true; break; }
            }
            if (hasAudioCut)
            {
                float cutL[kControlPeriod], cutR[kControlPeriod];
                const float baseL = filtSet[f].cutoffHz;
                const float baseR = filtSet[f].cutoffHzR > 0.0f ? filtSet[f].cutoffHzR : baseL;
                auto* const readout = gl->voiceReadout != nullptr ? &gl->voiceReadout[index] : nullptr;
                if (readout != nullptr)
                    readout->audioModSlots[f] = 0;
                // the slots of an LFO that jumps in this period: from their values at its start and end the way of everything else that moves the cutoff, which goes on in a straight line
                float restL = 0.0f, restR = 0.0f;
                bool follows = false;
                const int cutIdx = pidx->filter[f].cutoff;
                const auto lfoAt = [&] (const AudioCutoffMod& am, int at) { return gl->matrix->evalAudioSource (am.slot, lfoTrace[lfoTraceOf[lfoOfSource (gl->matrix->slotSource (am.slot))]][at]); };
                for (int m = 0; m < audioCut->count; ++m)
                    if (const AudioCutoffMod& am = audioCut->mods[m]; am.filter == f && lfoOfSource (gl->matrix->slotSource (am.slot)) >= 0)
                    {
                        const float way = lfoAt (am, frames) - lfoAt (am, 0);
                        restL += way * am.scaleL;
                        restR += way * am.scaleR;
                        follows = true;
                    }
                restL = cutDeltaPrev[f][0] - cutDelta[f][0] + restL;
                restR = cutDeltaPrev[f][1] - cutDelta[f][1] + restR;
                const float knobL = follows ? modulatedSlow (cutIdx, gl->base[cutIdx], cutDelta[f][0]) : 1.0f, knobR = follows ? modulatedSlow (cutIdx, gl->base[cutIdx], cutDelta[f][1]) : 1.0f;   // (Hz)
                const auto filterCutoffSample = [&] (int k, uint64_t* activity)
                {
                    float dL = 0.0f, dR = 0.0f, ofL = 1.0f, ofR = 1.0f, lfoL = 0.0f, lfoR = 0.0f;
                    for (int m = 0; m < audioCut->count; ++m)
                    {
                        const AudioCutoffMod& am = audioCut->mods[m];
                        if (am.filter != f) continue;
                        const int s = gl->matrix->slotSource (am.slot);
                        if (lfoOfSource (s) >= 0)
                        {
                            const float beside = lfoAt (am, rampPos + k + 1) - lfoAt (am, frames);
                            lfoL += beside * am.scaleL;
                            lfoR += beside * am.scaleR;
                            continue;
                        }
                        float raw = 0.0f;
                        if (s >= kSrcOscA && s <= kSrcOscD)
                            raw = oscMono[s - kSrcOscA][t0 + k];
                        else if (s == kSrcNoise)
                            raw = extNoiseWritten ? extNext[0][t0 + k] : 0.0f;
                        else if (s == kSrcFilter1)
                            raw = extNext[1][t0 + k];
                        else if (s == kSrcFilter2)
                            raw = extNext[2][t0 + k];
                        const float shaped = gl->matrix->evalAudioSource (am.slot, raw);
                        const float dl = shaped * am.scaleL, dr = shaped * am.scaleR;
                        dL += dl;
                        dR += dr;
                        if (activity != nullptr && (dl != 0.0f || dr != 0.0f))
                            *activity |= uint64_t (1) << gl->matrix->slotIndex (am.slot);
                    }
                    if (follows)
                    {
                        const float left = 1.0f - static_cast<float> (rampPos + k + 1) * invP;
                        ofL = modulatedSlow (cutIdx, gl->base[cutIdx], cutDelta[f][0] + restL * left + lfoL) / knobL;
                        ofR = modulatedSlow (cutIdx, gl->base[cutIdx], cutDelta[f][1] + restR * left + lfoR) / knobR;
                    }
                    cutL[k] = std::clamp (baseL * ofL * std::exp2 (dL * (1.0f / 12.0f)), 4.0f, 22094.6f);
                    cutR[k] = std::clamp (baseR * ofR * std::exp2 (dR * (1.0f / 12.0f)), 4.0f, 22094.6f);
                };
                for (int k = 0; k < n - 1; ++k)
                    filterCutoffSample (k, nullptr);
                filterCutoffSample (n - 1, readout != nullptr && noteSerial == gl->newestSerial ? &readout->audioModSlots[f] : nullptr);
                if (readout != nullptr)
                    readout->filterCutoff[f] = cutL[n - 1];
                filt[f].processWithCutoffs (fin_L[f], fin_R[f], fout_L[f], fout_R[f], cutL, cutR, n, rampPos);
            }
            else
                filt[f].process (fin_L[f], fin_R[f], fout_L[f], fout_R[f], n, rampPos);
        }
        else
        {
            std::copy (fin_L[f], fin_L[f] + n, fout_L[f]);
            std::copy (fin_R[f], fin_R[f] + n, fout_R[f]);
        }
        // a level of exactly 1 in both periods: the ramp a + (b - a) * t is 1 + 0 * t = 1 for every sample and x * 1 is x (only a denormal x would differ, and every reader below
        // takes a denormal as 0 where the multiply would have: flush-to-zero on the device and in the flush-to-zero tests). The reference multiplies.
        if (ref || filtLevelPrev[f] != 1.0f || filtLevel[f] != 1.0f)
        {
            float gk[kControlPeriod];
            simd::rampLerp (gk, filtLevelPrev[f], filtLevel[f], rampPos, n, invP);
            simd::mulBy (fout_L[f], gk, n);
            simd::mulBy (fout_R[f], gk, n);
        }
        simd::halfSum (extNext[1 + f] + t0, fout_L[f], fout_R[f], n);
        srcLevel[5 + f] = 0.5f * (fout_L[f][n - 1] + fout_R[f][n - 1]);
        meterSource (5 + f, fout_L[f], fout_R[f]);
    };
    auto toMain = [&] (int f, bool suppress)
    {
        if (!usedFin[f])
            return;
        const int filtId = 5 + f;
        const bool filtMuted = (muteMask & (1u << filtId)) != 0;
        if (filtMuted)
            return;

        float fGainMain = 1.0f;
        float fGainSend1 = 1.0f;
        float fGainSend2 = 1.0f;

        if (anySolo)
        {
            const bool filtReached = (f == 0 ? f1Reached : f2Reached);

            fGainMain = filtReached ? 1.0f : 0.0f;
            fGainSend1 = (filtReached || b1LeadsToSolo) ? 1.0f : 0.0f;
            fGainSend2 = (filtReached || b2LeadsToSolo) ? 1.0f : 0.0f;
        }

        // the output of a filter: Effects only (Main), Direct out or None; the taps to the buses stay whatever the destination is
        if (!suppress && filtDest[f] != 2 && fGainMain > 0.0f)
            toTarget (filtDest[f] == 1 ? 3 : 0, filtEnv1[f], fout_L[f], fout_R[f], fGainMain);
        toBuses (filtEnv1[f], fout_L[f], fout_R[f], filtSend[f][0] * fGainSend1, filtSend[f][1] * fGainSend2);
    };
    // series: the output of the first filter is added to the input of the second (the first write into an empty input: 0 + x, V6)
    auto addFin = [&] (int f, const float* l, const float* r)
    {
        if (!usedFin[f] && !ref)
        {
            firstAdd (fin_L[f], l, n);
            firstAdd (fin_R[f], r, n);
            usedFin[f] = true;
            return;
        }
        touchFin (f);
        simd::addTo (fin_L[f], l, n);
        simd::addTo (fin_R[f], r, n);
    };
    // series: a source that goes past the first filter into the second waits for the round trip of the first one, as in the parallel routing
    auto alignSerial = [&] (int first)
    {
        const int second = 1 - first;
        if (usedFin[first] && usedFin[second] && filtOn[first] && filt[first].hasLatency())
            filt[first].matchLatency (fin_L[second], fin_R[second], fin_L[second], fin_R[second], n, 1);
    };
    // The serial edge itself must lie on a solo path. Separate solos may
    // authorize the first filter's send and the second filter's dry output.
    if (routing == 2) // series 2 -> 1
    {
        runFilter (1);
        alignSerial (1);
        if (usedFin[1] && !f1Muted && (!anySolo || f2Reached || f1LeadsToSolo))
            addFin (0, fout_L[1], fout_R[1]);
        runFilter (0);
        toMain (0, false);
        toMain (1, true); // the output of the first filter went on into the second: only its taps stay
    }
    else if (routing == 1) // series 1 -> 2
    {
        runFilter (0);
        alignSerial (0);
        if (usedFin[0] && !f0Muted && (!anySolo || f1Reached || f2LeadsToSolo))
            addFin (1, fout_L[0], fout_R[0]);
        runFilter (1);
        toMain (1, false);
        toMain (0, true);
    }
    else
    {
        runFilter (0);
        runFilter (1);
        // parallel: a filter that runs at the double rate delays its output by the round trip of its half-band pair, the source filter does not: the filter beside it goes through the same round trip
        // (the sends of the sources that feed the filters do too, see route ())
        if (usedFin[0] && usedFin[1])
            for (int f = 0; f < 2; ++f)
                if (filtOn[f] && filt[f].hasLatency() && !(filtOn[1 - f] && filt[1 - f].hasLatency()))
                    filt[f].matchLatency (fout_L[1 - f], fout_R[1 - f], fout_L[1 - f], fout_R[1 - f], n, 1);
        toMain (0, false);
        toMain (1, false);
    }

    if (ref)
        for (int j = 0; j < 3; ++j)
            std::copy (extNext[j] + t0, extNext[j] + t0 + n, extMono[j] + t0);
    else
        if (!extNoiseWritten)
            std::fill (extMono[0] + t0, extMono[0] + t0 + n, 0.0f); // runFilter writes both filter signals in every routing
    // ---- amplitude, velocity, declick, fade (only the targets that received something are mixed: the others would add exact zeros)
    SB_SECTION (sections::renderFinal);
    float lastL = 0.0f, lastR = 0.0f;
    float vgK[kControlPeriod];
    if (ampPreFiltered)
        std::fill_n (ampK, n, 1.0f);
#if SB_NEON
    // A settled velocity ramp is a + 0, including for signed zero. Materialize it
    // only if an auxiliary envelope or a declick needs the general mixer.
    const bool constantVelocity = !ref && n == kControlPeriod && velGainPrev == velGain && std::isfinite (velGain);
    bool haveVelocityRamp = !constantVelocity;
#else
    constexpr bool haveVelocityRamp = true;
#endif
    if (haveVelocityRamp)
        simd::rampLerp (vgK, velGainPrev, velGain, rampPos, n, invP);
    float xK[5][kControlPeriod]; // [2 .. 4]: the gain of Env 2 .. Env 4 that gates a source
    for (int k = 2; k <= 4; ++k)
        if ((gateEnvMask >> k & 1) != 0)
            simd::rampLerp (xK[k], envGatePrev[k], envGateCur[k], rampPos, n, invP);
    for (int tg = 0; tg < 4; ++tg)
    {
        const bool ue = usedT[1][tg], un = usedT[0][tg], ux = usedT[2][tg] || usedT[3][tg] || usedT[4][tg];
        const bool hasDeclick = declickPos > 0 && (declickL[tg] != 0.0f || declickR[tg] != 0.0f);
        if ((!ref || tg != 0) && !ue && !un && !ux && !hasDeclick)
        {
            lastBusL[tg] = lastBusR[tg] = 0.0f;
            continue;
        }
#if SB_NEON
        // Without auxiliary gates or declick, sum each target into the bus as it is computed.
        if (!ref && n == kControlPeriod && !ux && !hasDeclick)
        {
            const auto zero = vdupq_n_f32 (0.0f);
            const auto velocity = vdupq_n_f32 (velGainPrev + 0.0f);
            float32x4_t yl = zero, yr = zero;
            float* const dl = out.l[tg] + outOffset;
            float* const dr = out.r[tg] + outOffset;
            for (int k = 0; k < kControlPeriod; k += 4)
            {
                const auto amp = vld1q_f32 (ampK + k);
                const auto vg = constantVelocity ? velocity : vld1q_f32 (vgK + k);
                const auto el = ue ? vmulq_f32 (vld1q_f32 (tX_L[1][tg] + k), amp) : zero;
                const auto er = ue ? vmulq_f32 (vld1q_f32 (tX_R[1][tg] + k), amp) : zero;
                yl = vmulq_f32 (vaddq_f32 (el, un ? vld1q_f32 (tX_L[0][tg] + k) : zero), vg);
                yr = vmulq_f32 (vaddq_f32 (er, un ? vld1q_f32 (tX_R[0][tg] + k) : zero), vg);
                vst1q_f32 (dl + k, vaddq_f32 (vld1q_f32 (dl + k), yl));
                vst1q_f32 (dr + k, vaddq_f32 (vld1q_f32 (dr + k), yr));
            }
            lastBusL[tg] = vgetq_lane_f32 (yl, 3);
            lastBusR[tg] = vgetq_lane_f32 (yr, 3);
            if (tg == 0)
            {
                lastL = lastBusL[tg];
                lastR = lastBusR[tg];
            }
            continue;
        }
        if (!haveVelocityRamp)
        {
            simd::rampLerp (vgK, velGainPrev, velGain, rampPos, n, invP);
            haveVelocityRamp = true;
        }
#endif
        // the sound of this target for the period: ((E * amp) + N) * velocity gain, left and right
        float ml[kControlPeriod], mr[kControlPeriod];
        auto mixLane = [&] (float* m, const float* e, const float* nn)
        {
            int k = 0;
#if SB_NEON
            const float32x4_t zero = vdupq_n_f32 (0.0f);
            for (; k + 4 <= n; k += 4)
            {
                const float32x4_t ea = ue ? vmulq_f32 (vld1q_f32 (e + k), vld1q_f32 (ampK + k)) : zero;
                const float32x4_t sum = vaddq_f32 (ea, un ? vld1q_f32 (nn + k) : zero);
                vst1q_f32 (m + k, vmulq_f32 (sum, vld1q_f32 (vgK + k)));
            }
#endif
            for (; k < n; ++k)
                m[k] = ((ue ? e[k] * ampK[k] : 0.0f) + (un ? nn[k] : 0.0f)) * vgK[k];
        };
        mixLane (ml, tX_L[1][tg], tX_L[0][tg]);
        mixLane (mr, tX_R[1][tg], tX_R[0][tg]);
        for (int k = 2; k <= 4; ++k)   // the sources gated by Env 2 .. Env 4: the gain ramp of that envelope, then the velocity gain
            if (usedT[k][tg])
                for (int i = 0; i < n; ++i)
                {
                    const float gk = xK[k][i] * vgK[i];
                    ml[i] += tX_L[k][tg][i] * gk;
                    mr[i] += tX_R[k][tg][i] * gk;
                }
        if (hasDeclick)
        {
            const int dcN = std::min (n, static_cast<int> (declickPos));
            for (int k = 0; k < dcN; ++k)
            {
                const float w = static_cast<float> (declickPos - k) * (1.0f / 64.0f);
                ml[k] += declickL[tg] * w;
                mr[k] += declickR[tg] * w;
            }
        }
        lastBusL[tg] = ml[n - 1];
        lastBusR[tg] = mr[n - 1];
        if (tg == 0)
        {
            lastL = ml[n - 1];
            lastR = mr[n - 1];
        }
        if (ref)
        {
            simd::addScaled (out.l[tg] + outOffset, ml, 1.0f, n);
            simd::addScaled (out.r[tg] + outOffset, mr, 1.0f, n);
        }
        else
        {
            simd::addTo (out.l[tg] + outOffset, ml, n); // d += m * 1.0f is d += m exactly
            simd::addTo (out.r[tg] + outOffset, mr, n);
        }
    }
    declickPos = static_cast<int16_t> (std::max (0, static_cast<int> (declickPos) - n));
    outL = lastL;
    outR = lastR;
    lastLevel = std::max (std::fabs (lastL), std::fabs (lastR));
    startAge = std::min (startAge + n, 1 << 20);
}
} // namespace synth
} // namespace synthyboy
