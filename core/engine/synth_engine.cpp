// SynthyBoy - engine: engine glue (events, voice allocation, control grid, master).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <type_traits>
#include "synth_engine.h"
#include "synthyboy/state.h"
#include "osc/lib_osc.h"
#include "synthyboy/spectral/start_cache.h"

#include <chrono>
#include "dsp/section_timing.h"
#include "dsp/peak.h"
#include "dsp/master_stage.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine_support.h"
#include "synthyboy/fx_rack.h"
#include "osc/wavetable_bank.h"
#include "osc/wavetable_registry.h"

namespace synthyboy
{
static_assert (std::atomic<float>::is_always_lock_free, "parameter atomics must be lock free (audio thread)");

std::unique_ptr<IEngine> createSynthEngine()
{
    return std::make_unique<synth::SynthEngine>();
}

bool setLowTierKillFade (IEngine& engine, float seconds) noexcept
{
    auto* synthEngine = dynamic_cast<synth::SynthEngine*> (&engine);
    if (synthEngine == nullptr)
        return false;
    synthEngine->setLowTierKillFade (seconds);
    return true;
}

bool setSavingsOff (IEngine& engine, uint32_t off) noexcept
{
    auto* synthEngine = dynamic_cast<synth::SynthEngine*> (&engine);
    if (synthEngine == nullptr)
        return false;
    synthEngine->setSavingsOff (off);
    return true;
}

void setVoiceCountAlpha (IEngine& engine, float alpha) noexcept
{
    static_cast<synth::SynthEngine&> (engine).setVoiceCountAlpha (alpha);
}

float voiceCountGain (const IEngine& engine) noexcept
{
    return static_cast<const synth::SynthEngine&> (engine).voiceCountGain();
}

bool setLowTierMorphSpread (IEngine& engine, bool keep) noexcept
{
    auto* synthEngine = dynamic_cast<synth::SynthEngine*> (&engine);
    if (synthEngine == nullptr)
        return false;
    synthEngine->setLowTierMorphSpread (keep);
    return true;
}

bool setLowTierUnisonCap (IEngine& engine, int voices) noexcept
{
    auto* synthEngine = dynamic_cast<synth::SynthEngine*> (&engine);
    if (synthEngine == nullptr)
        return false;
    synthEngine->setLowTierUnisonCap (voices);
    return true;
}

bool setPadPressureToCutoff (IEngine& engine, float amount01) noexcept
{
    auto* synthEngine = dynamic_cast<synth::SynthEngine*> (&engine);
    if (synthEngine == nullptr)
        return false;
    synthEngine->setPadPressureToCutoff (amount01);
    return true;
}

namespace synth
{
namespace
{
/** The consumers of the block snapshot `base` that a changed parameter can reach. A bit is set for a parameter that may change what the consumer derives from it; a consumer is rebuilt only when
    one of its bits changed (SynthEngine::process, "block snapshot"). The classes only ever over-approximate: when in doubt a parameter carries the bit. */
enum ParamClassBit : uint8_t
{
    kParamSlot = 1,   // ModMatrix::compile () reads it (every field of ModSlotParams of every slot)
    kParamTuning = 2, // NoteTuning::compute () reads it (the scale, A4 and the MTS-ESP switch)
    kParamVoice = 4,  // a voice (or the voice side of the engine) may read it: everything except the effect parameters
};

bool hasPrefix (const char* key, const char* prefix) noexcept
{
    return std::strncmp (key, prefix, std::strlen (prefix)) == 0;
}

/** The prefixes of the keys that the effect racks own (fx/fx_chain.cpp, fx_modules.cpp, fx_budget.cpp, the same groups as the effect chain of engine_support.cpp): the effect instances, the modules and
    the order of the racks. A key with such a prefix is effect only unless a voice reads it (voiceReadSet). */
bool hasEffectPrefix (const char* key) noexcept
{
    static const char* const prefixes[] = { "fxi", "fx.", "fxfilter.", "compressor.", "reverb.", "eq.", "delay.", "bode.", "convolve.", "chorus.", "phaser.", "utility.", "distortion.",
                                            "hyperdim.", "flanger.", "splitter_lmh.", "splitter_lh.", "splitter_ms." };
    for (const char* p : prefixes)
        if (hasPrefix (key, p))
            return true;
    return false;
}

/** Table positions a voice (or the voice side of the engine) can read, taken from the tables the voices read them through, not from a list of names: every position of ParamIndex (the table of every key the
    voice code, the matrix and the engine resolve by name once; all its fields are ints, the positions or -1), the keys of the library oscillators (libKeys) and the noise filter. A key that a voice reads
    through one of these is voice visible whatever its name says, so a later voice parameter with an effect looking prefix cannot be classified effect only. A key that a voice reads by a lookup outside
    these tables is covered by the source scan of test_param_snapshot.cpp. */
const std::vector<bool>& voiceReadSet()
{
    static const std::vector<bool> set = []
    {
        static_assert (std::is_standard_layout<ParamIndex>::value && sizeof (ParamIndex) % sizeof (int) == 0, "ParamIndex is read as an array of table positions");
        static_assert (std::is_standard_layout<ModSlotParams>::value && sizeof (ModSlotParams) % sizeof (int) == 0, "ModSlotParams is read as an array of table positions");
        std::vector<bool> v (paramCount(), false);
        auto add = [&v] (int idx)
        {
            if (idx >= 0 && static_cast<size_t> (idx) < v.size())
                v[static_cast<size_t> (idx)] = true;
        };
        const ParamIndex& pi = paramIndex();
        int fields[sizeof (ParamIndex) / sizeof (int)];
        std::memcpy (fields, &pi, sizeof fields);
        for (const int f : fields)
            add (f);
        for (int o = 0; o < 4; ++o)
            for (const int idx : libKeys (o).idx)
                add (idx);
        add (findParamIndex (hashKey ("noise.filter")));
        return v;
    }();
    return set;
}

/** Keys that only the effect racks read and never a voice. Everything else (the oscillators, filters, envelopes, LFOs, matrix, master, buses, quality ...) is voice visible. Pinned by the bit identity
    test (test_param_snapshot.cpp), which moves the parameters against the full rebuild. */
bool isEffectOnlyIndex (size_t index) noexcept
{
    return index < paramCount() && hasEffectPrefix (paramTable()[index].key) && !voiceReadSet()[index];
}

void classifyParams (std::vector<uint8_t>& out)
{
    const size_t n = paramCount();
    out.assign (n, static_cast<uint8_t> (0));
    for (size_t i = 0; i < n; ++i)
        if (! isEffectOnlyIndex (i))
            out[i] |= kParamVoice;
    const ParamIndex& pi = paramIndex();
    auto mark = [&] (int idx, uint8_t bit)
    {
        if (idx >= 0 && static_cast<size_t> (idx) < n)
            out[static_cast<size_t> (idx)] |= bit;
    };
    for (const ModSlotParams& sp : pi.slot)
        for (const int idx : { sp.source, sp.destination, sp.amount, sp.power, sp.bipolar, sp.stereo, sp.bypass, sp.auxSource, sp.auxInv, sp.auxPower, sp.auxOutput, sp.rise, sp.fall, sp.delay,
                               sp.delayBeats, sp.delaySync })
            mark (idx, kParamSlot);
    mark (pi.classicCutoffDepth, kParamSlot);
    mark (pi.classicMatrixTransfer, kParamSlot);
    for (const auto& filter : pi.filter)
        mark (filter.sourceDrive, kParamSlot);
    mark (pi.master.tuningScale, kParamTuning);
    mark (pi.master.tuningA4, kParamTuning);
    mark (pi.master.tuningMts, kParamTuning);
}
} // namespace

bool paramIsEffectOnly (size_t index) noexcept
{
    return isEffectOnlyIndex (index);
}

bool paramHasEffectPrefix (size_t index) noexcept
{
    return index < paramCount() && hasEffectPrefix (paramTable()[index].key);
}

SynthEngine::SynthEngine() : fxReverbForceIndex (findParamIndex (hashKey ("reverb.force_enable"))), fxOversampleIndex (findParamIndex (hashKey ("quality.oversample_4x"))), noSmoothingIndex (findParamIndex (hashKey ("quality.no_smoothing"))), convolveOnIndex (findParamIndex (hashKey ("convolve.on")))
{
    for (int k = 0; k < 128; ++k)
        tunedNotes[k] = static_cast<float> (k);
    const auto* table = paramTable();
    for (size_t i = 0; i < kMaxParams; ++i)
        params[i].store (i < paramCount() ? table[i].def : 0.0f, std::memory_order_relaxed);
    for (int i = 0; i < kNumFxInstances; ++i)
    {
        fxiTypeIndex[i] = fxInstanceKeys (i).type;
        if (fxiTypeIndex[i] >= 0 && fxiTypeIndex[i] < static_cast<int> (kMaxParams))
            paramHook[static_cast<size_t> (fxiTypeIndex[i])] |= kHookFxType;
    }
    {
        static const char* const kWtKeys[8] = { "osc1.wavetable", "osc2.wavetable", "osc3.wavetable", "osc4.wavetable",
                                                "osc1.spec.flt_table", "osc2.spec.flt_table", "osc3.spec.flt_table", "osc4.spec.flt_table" };
        for (int i = 0; i < 8; ++i)
        {
            const ParamInfo* info = findParamByKey (kWtKeys[i]);
            wtParamIdx[i] = info != nullptr ? findParamIndex (info->id) : -1;
            if (wtParamIdx[i] >= 0 && wtParamIdx[i] < static_cast<int> (kMaxParams))
                paramHook[static_cast<size_t> (wtParamIdx[i])] |= kHookWt;
        }
        static const char* const kOscTypeKeys[4] = { "osc1.type", "osc2.type", "osc3.type", "osc4.type" };
        for (int i = 0; i < 4; ++i)
        {
            const ParamInfo* info = findParamByKey (kOscTypeKeys[i]);
            oscTypeParamIdx[i] = info != nullptr ? findParamIndex (info->id) : -1;
            if (oscTypeParamIdx[i] >= 0 && oscTypeParamIdx[i] < static_cast<int> (kMaxParams))
                paramHook[static_cast<size_t> (oscTypeParamIdx[i])] |= kHookOscType;
        }
        static const char* const kMorphKeys[4] = { "osc1.morph.type", "osc2.morph.type", "osc3.morph.type", "osc4.morph.type" };
        for (int i = 0; i < 4; ++i)
        {
            const ParamInfo* info = findParamByKey (kMorphKeys[i]);
            morphTypeParamIdx[i] = info != nullptr ? findParamIndex (info->id) : -1;
            if (morphTypeParamIdx[i] >= 0 && morphTypeParamIdx[i] < static_cast<int> (kMaxParams))
                paramHook[static_cast<size_t> (morphTypeParamIdx[i])] |= kHookMorphType;
            userSpecSlot[i] = registerUserWavetableSlot();
        }
        static const char* const kUniLawKeys[4] = { "osc1.unison.law", "osc2.unison.law", "osc3.unison.law", "osc4.unison.law" };
        for (int i = 0; i < 4; ++i)
        {
            const ParamInfo* info = findParamByKey (kUniLawKeys[i]);
            uniLawParamIdx[i] = info != nullptr ? findParamIndex (info->id) : -1;
            if (uniLawParamIdx[i] >= 0 && uniLawParamIdx[i] < static_cast<int> (kMaxParams))
                paramHook[static_cast<size_t> (uniLawParamIdx[i])] |= kHookOscType;
        }
        const ParamIndex& pIdx = paramIndex();
        for (int f = 0; f < 2; ++f)
        {
            filterModelParamIdx[f] = pIdx.filter[f].model;
            filterStyleParamIdx[f] = pIdx.filter[f].style;
            if (filterModelParamIdx[f] >= 0 && filterModelParamIdx[f] < static_cast<int> (kMaxParams))
                paramHook[static_cast<size_t> (filterModelParamIdx[f])] |= kHookFilterModel;
            if (filterStyleParamIdx[f] >= 0 && filterStyleParamIdx[f] < static_cast<int> (kMaxParams))
                paramHook[static_cast<size_t> (filterStyleParamIdx[f])] |= kHookFilterStyle;
        }
    }
    for (auto& k : switchKeyAtomic)
        k.store (-1, std::memory_order_relaxed);
    for (int o = 0; o < 4; ++o)
    {
        multiZone[o].store (-1, std::memory_order_relaxed);
        liveSampleHead[o].store (-1.0f, std::memory_order_relaxed);
        liveNumGrains[o].store (0, std::memory_order_relaxed);
        for (int v = 0; v < LiveValues::kReadVoices; ++v)
            liveVoicePos[o][v].store (-1.0f, std::memory_order_relaxed);
        for (int g = 0; g < LiveValues::kReadGrains; ++g)
        {
            liveGrainPos[o][g].store (0.0f, std::memory_order_relaxed);
            liveGrainLife[o][g].store (0.0f, std::memory_order_relaxed);
        }
        multiKey[o].store (-1, std::memory_order_relaxed);
    }
    for (int v = 0; v < LiveValues::kReadVoices; ++v)
        liveVoiceStep[v].store (-1.0f, std::memory_order_relaxed);
    for (int e = 0; e < LiveValues::kNumEnvs; ++e)
        for (int v = 0; v < LiveValues::kReadVoices; ++v)
        {
            liveEnvVoiceStage[e][v].store (0.0f, std::memory_order_relaxed);
            liveEnvVoiceFrac[e][v].store (0.0f, std::memory_order_relaxed);
        }
    for (int l = 0; l < LiveValues::kNumLfos; ++l)
        for (int v = 0; v < LiveValues::kReadVoices; ++v)
            liveLfoVoicePhase[l][v].store (-1.0f, std::memory_order_relaxed);
    liveNoisePos.store (-1.0f, std::memory_order_relaxed);
    for (int s = 0; s < LiveValues::kMaxStrips; ++s)
    {
        liveStripPeak[s].store (0.0f, std::memory_order_relaxed);
        for (int field = 0; field < 6; ++field) liveStereoMeter[field][s].store (0.0f, std::memory_order_relaxed);
    }
    spectralScratch = std::make_unique<spectral::Scratch>();
    publishContent (ContentSet::build (StateContent {}, nullptr));
    contentHeld = contentCurrent.load();   // the first set is pinned from the start: the audio thread always has a valid set to fall back to
    contentHeldSlot = 0;
    contentHold[0].store (contentHeld);
}

SynthEngine::~SynthEngine()
{
    stopFxWorker();
    clearVoiceResourceBatches();
    if (lazyBank)
        stopBuiltinBankBackground();   // gives the share back; the last one stops and joins the builder thread (bound: one frame of a table and its 10 ms sleep). The thread holds no pointer to this engine.
    for (int i = 0; i < 4; ++i)
        releaseUserWavetableSlot (userSpecSlot[i]);
}

namespace
{
inline constexpr uint32_t voiceResLibBit (int oscIdx, int type) noexcept
{
    return (type >= kOscTypeSample && type <= kOscTypeMultisample) ? (uint32_t (1) << (oscIdx * 4 + (type - kOscTypeSample))) : 0u;
}
inline constexpr uint32_t voiceResOscLibMask (int oscIdx) noexcept { return 0xFu << (oscIdx * 4); }
inline constexpr uint32_t voiceResMorphBit (int oscIdx) noexcept { return uint32_t (1) << (16 + oscIdx); }
inline constexpr uint32_t voiceResFiltCombBit (int f) noexcept { return uint32_t (1) << (20 + f); }
inline constexpr uint32_t voiceResFiltExtraBit (int f) noexcept { return uint32_t (1) << (22 + f); }
inline constexpr uint32_t voiceResFiltDelayBit (int f) noexcept { return uint32_t (1) << (24 + f); }
} // namespace

struct SynthEngine::PendingVoiceBatch
{
    struct VoiceSlot
    {
        std::unique_ptr<LibOsc> libNew[4];
        std::unique_ptr<LibOsc::TypePayload> libPayload[4];
        std::vector<float> morphBuf[4];
        std::vector<float> combL[2], combR[2];
        std::unique_ptr<filters::Filter> extraL[2], extraR[2];
        filters::DelayArenaData delayL[2], delayR[2];
    };
    std::vector<VoiceSlot> slots;
    uint32_t builtMask = 0;
    PendingVoiceBatch* next = nullptr;
};

uint32_t SynthEngine::computeVoiceResourceMask() const noexcept
{
    uint32_t mask = 0;
    for (int o = 0; o < 4; ++o)
    {
        if (oscTypeParamIdx[o] >= 0)
        {
            const int type = static_cast<int> (params[static_cast<size_t> (oscTypeParamIdx[o])].load (std::memory_order_relaxed) + 0.5f);
            mask |= voiceResLibBit (o, type);
            if (type == kOscTypeWavetable && uniLawParamIdx[o] >= 0 && static_cast<int> (params[static_cast<size_t> (uniLawParamIdx[o])].load (std::memory_order_relaxed) + 0.5f) == 1)
                mask |= voiceResMorphBit (o); // the imported plain table reads cycles built to the exact harmonic count (WtOsc exactBand)
        }
        if (morphTypeParamIdx[o] >= 0)
        {
            const int m = static_cast<int> (params[static_cast<size_t> (morphTypeParamIdx[o])].load (std::memory_order_relaxed) + 0.5f);
            if (m != 0)
                mask |= voiceResMorphBit (o);
        }
    }
    for (int f = 0; f < 2; ++f)
    {
        const int model = filterModelParamIdx[f] >= 0 ? static_cast<int> (params[static_cast<size_t> (filterModelParamIdx[f])].load (std::memory_order_relaxed) + 0.5f) : 0;
        const int style = filterStyleParamIdx[f] >= 0 ? static_cast<int> (params[static_cast<size_t> (filterStyleParamIdx[f])].load (std::memory_order_relaxed) + 0.5f) : 0;
        if (FilterUnit::modelUsesClassicComb (model))
            mask |= voiceResFiltCombBit (f);
        if (FilterUnit::modelUsesExtra (model))
        {
            mask |= voiceResFiltExtraBit (f);
            if (FilterUnit::modelStyleUsesExtraDelays (model, style))
                mask |= voiceResFiltDelayBit (f);
        }
    }
    return mask;
}

void SynthEngine::ensureVoiceResourcesSync (uint32_t mask)
{
    const uint32_t missing = mask & ~voiceResBuiltMask.load (std::memory_order_acquire);
    if (missing == 0)
        return;
    for (auto& vp : voices)
    {
        for (int o = 0; o < 4; ++o)
        {
            for (int t = kOscTypeSample; t <= kOscTypeMultisample; ++t)
                if ((missing & voiceResLibBit (o, t)) != 0)
                    vp->ensureLibType (o, t, sampleRate, preparedMaxUnison);
            if ((missing & voiceResMorphBit (o)) != 0)
                vp->ensureOscMorphBuf (o);
        }
        for (int f = 0; f < 2; ++f)
        {
            const bool needComb = (missing & voiceResFiltCombBit (f)) != 0;
            const bool needExtra = (missing & voiceResFiltExtraBit (f)) != 0;
            const bool needDelays = (missing & voiceResFiltDelayBit (f)) != 0;
            if (needComb || needExtra || needDelays)
                vp->ensureFilterResources (f, needComb, needExtra, needDelays);
        }
    }
    voiceResBuiltMask.fetch_or (missing, std::memory_order_release);
    voiceResWorkerMask |= missing;
}

SynthEngine::PendingVoiceBatch* SynthEngine::buildVoiceResourceBatch (uint32_t mask)
{
    const uint32_t missing = mask & ~voiceResWorkerMask;
    if (missing == 0 || voices.empty())
        return nullptr;
    auto batch = std::make_unique<PendingVoiceBatch>();
    batch->slots.resize (voices.size());
    uint32_t builtNow = 0;
    for (size_t vi = 0; vi < voices.size(); ++vi)
    {
        auto& slot = batch->slots[vi];
        for (int o = 0; o < 4; ++o)
        {
            const uint32_t oscMissing = missing & voiceResOscLibMask (o);
            if (oscMissing != 0)
            {
                const bool hasExistingLib = (voiceResWorkerMask & voiceResOscLibMask (o)) != 0;
                if (!hasExistingLib)
                {
                    uint8_t typesMask = 0;
                    for (int t = kOscTypeSample; t <= kOscTypeMultisample; ++t)
                        if ((oscMissing & voiceResLibBit (o, t)) != 0)
                            typesMask = static_cast<uint8_t> (typesMask | LibOsc::typeBit (t));
                    slot.libNew[o] = std::make_unique<LibOsc>();
                    slot.libNew[o]->prepare (sampleRate, preparedMaxUnison, typesMask);
                    builtNow |= oscMissing;
                }
                else
                {
                    for (int t = kOscTypeSample; t <= kOscTypeMultisample; ++t)
                    {
                        if ((oscMissing & voiceResLibBit (o, t)) != 0)
                        {
                            slot.libPayload[o] = std::make_unique<LibOsc::TypePayload> (LibOsc::makeTypePayload (sampleRate, preparedMaxUnison, t));
                            builtNow |= voiceResLibBit (o, t);
                            break;
                        }
                    }
                }
            }
            if ((missing & voiceResMorphBit (o)) != 0)
            {
                slot.morphBuf[o] = WtOsc::makeMorphBuf();
                builtNow |= voiceResMorphBit (o);
            }
        }
        for (int f = 0; f < 2; ++f)
        {
            if ((missing & voiceResFiltCombBit (f)) != 0)
            {
                slot.combL[f] = ClassicFilter::makeCombStorage (sampleRate);
                slot.combR[f] = ClassicFilter::makeCombStorage (sampleRate);
                builtNow |= voiceResFiltCombBit (f);
            }
            const bool needExtra = (missing & voiceResFiltExtraBit (f)) != 0;
            const bool needDelays = (missing & voiceResFiltDelayBit (f)) != 0;
            if (needExtra)
            {
                slot.extraL[f] = std::make_unique<filters::Filter>();
                slot.extraL[f]->prepare (sampleRate, needDelays);
                slot.extraR[f] = std::make_unique<filters::Filter>();
                slot.extraR[f]->prepare (sampleRate, needDelays);
                builtNow |= voiceResFiltExtraBit (f);
                if (needDelays)
                    builtNow |= voiceResFiltDelayBit (f);
            }
            else if (needDelays)
            {
                slot.delayL[f] = filters::Filter::makeDelayArena (sampleRate);
                slot.delayR[f] = filters::Filter::makeDelayArena (sampleRate);
                builtNow |= voiceResFiltDelayBit (f);
            }
        }
    }
    batch->builtMask = builtNow;
    voiceResWorkerMask |= builtNow;
    return batch.release();
}

void SynthEngine::adoptVoiceBatch (PendingVoiceBatch& batch) noexcept
{
    const size_t n = std::min (voices.size(), batch.slots.size());
    for (size_t vi = 0; vi < n; ++vi)
    {
        Voice& v = *voices[vi];
        auto& s = batch.slots[vi];
        for (int o = 0; o < 4; ++o)
        {
            if (s.libNew[o])
                v.adoptLib (o, std::move (s.libNew[o]));
            if (s.libPayload[o])
                v.adoptLibPayload (o, std::move (*s.libPayload[o]));
            if (!s.morphBuf[o].empty())
                v.adoptOscMorphBuf (o, std::move (s.morphBuf[o]));
        }
        for (int f = 0; f < 2; ++f)
        {
            if (!s.combL[f].empty() && !s.combR[f].empty())
                v.adoptFilterClassicComb (f, std::move (s.combL[f]), std::move (s.combR[f]));
            if (s.extraL[f] && s.extraR[f])
                v.adoptFilterExtraFilters (f, std::move (s.extraL[f]), std::move (s.extraR[f]));
            if (!s.delayL[f].buf.empty() || !s.delayR[f].buf.empty())
                v.adoptFilterExtraDelays (f, std::move (s.delayL[f]), std::move (s.delayR[f]));
        }
    }
    voiceResBuiltMask.fetch_or (batch.builtMask, std::memory_order_release);
}

void SynthEngine::drainVoicePendingBatches() noexcept
{
    PendingVoiceBatch* raw = voicePendingHead.exchange (nullptr, std::memory_order_acquire);
    // Reverse the LIFO Treiber stack so dependent batches (e.g. filter/lib before delays/payload) adopt in FIFO order.
    PendingVoiceBatch* list = nullptr;
    while (raw != nullptr)
    {
        PendingVoiceBatch* next = raw->next;
        raw->next = list;
        list = raw;
        raw = next;
    }
    while (list != nullptr)
    {
        PendingVoiceBatch* next = list->next;
        adoptVoiceBatch (*list);
        list->next = voiceRetiredHead.load (std::memory_order_relaxed);
        while (!voiceRetiredHead.compare_exchange_weak (list->next, list, std::memory_order_release, std::memory_order_relaxed)) {}
        list = next;
    }
}

void SynthEngine::clearVoiceResourceBatches() noexcept
{
    auto freeList = [] (std::atomic<PendingVoiceBatch*>& head) noexcept
    {
        PendingVoiceBatch* node = head.exchange (nullptr, std::memory_order_acquire);
        while (node != nullptr)
        {
            PendingVoiceBatch* next = node->next;
            delete node;
            node = next;
        }
    };
    freeList (voicePendingHead);
    freeList (voiceRetiredHead);
}

void SynthEngine::serviceVoiceResourceRequests() noexcept
{
    PendingVoiceBatch* retired = voiceRetiredHead.exchange (nullptr, std::memory_order_acquire);
    while (retired != nullptr)
    {
        PendingVoiceBatch* next = retired->next;
        delete retired;
        retired = next;
    }
    for (;;)
    {
        const uint32_t want = voiceResWantMask.load (std::memory_order_acquire);
        if ((want & ~voiceResWorkerMask) == 0)
            break;
        try
        {
            PendingVoiceBatch* batch = buildVoiceResourceBatch (want);
            if (batch == nullptr)
                break;
            batch->next = voicePendingHead.load (std::memory_order_relaxed);
            while (!voicePendingHead.compare_exchange_weak (batch->next, batch, std::memory_order_release, std::memory_order_relaxed)) {}
        }
        catch (...) { break; }
    }
}

void SynthEngine::startFxWorker()
{
    if (fxWorker.joinable())
        return;
    for (auto& w : fxWant)
        w.store (-1, std::memory_order_relaxed);
    fxWorkDue.store (false, std::memory_order_relaxed);
    fxWorkerStop.store (false, std::memory_order_relaxed);
    fxWorker = std::thread ([this]
    {
        runHelperThreadStartHook ("sb-fx-build");   // the shell's scheduling class and cores, not those of the thread that started this one (dsp/helper_thread.h)
        for (;;)
        {
            fxWake.wait();   // no timeout: a set type key notifies (SynthEngine::setParam), stopFxWorker notifies
            if (fxWorkerStop.load (std::memory_order_acquire))
                break;
            if (! fxWorkDue.exchange (false, std::memory_order_acq_rel))
                continue;
            for (int s = 0; s < kNumFxInstances; ++s)
            {
                const int want = fxWant[s].exchange (-1, std::memory_order_acq_rel);
                if (want < 0)
                    continue;
                try { fxPool.typeChanged (s, want); }
                catch (...) {}
            }
            serviceVoiceResourceRequests();
        }
    });
}

void SynthEngine::stopFxWorker() noexcept
{
    if (! fxWorker.joinable())
        return;
    fxWorkerStop.store (true, std::memory_order_release);
    fxWake.notify();
    fxWorker.join();
}

void SynthEngine::publishContent (std::shared_ptr<const ContentSet> set)
{
    for (int o = 0; o < 4; ++o)
        setUserWavetableSlot (userSpecSlot[o], set ? set->userTable[o] : nullptr);
    ensureUserSpectraIfNeeded (set);
    std::lock_guard<std::mutex> lock (contentMutex);
    const ContentSet* raw = set.get();
    contentOwned.push_back (std::move (set));
    contentCurrent.store (raw); // seq_cst: the audio thread re-validates the pointer it pinned in contentHold after reading it (announceContent)
    const ContentSet* const pinned0 = contentHold[0].load(); // seq_cst, after the store above: a set the audio thread validated against the previous current is seen here
    const ContentSet* const pinned1 = contentHold[1].load();
    for (size_t i = 0; i < contentOwned.size();)
    {
        const ContentSet* p = contentOwned[i].get();
        if (p != raw && p != pinned0 && p != pinned1)
            contentOwned.erase (contentOwned.begin() + static_cast<std::ptrdiff_t> (i));
        else
            ++i;
    }
    for (auto& k : switchKeyAtomic)
        k.store (-1, std::memory_order_relaxed);
}

/** The audio thread's hand over (a fixed number of operations, no loop that a publisher can keep running, no free): pins the newest set and returns the set this block reads.
    The set read last stays pinned in contentHold[contentHeldSlot]; an attempt reads current, pins it in the other slot and reads current again (the publisher stores current and then reads both slots,
    so a set that is still current after it was pinned cannot be freed). An attempt that finds current changed again is repeated, at most kContentAnnounceTries times; if all of them lose, the
    block keeps the set it already pinned, which no publication can free (it is a valid, if one publication old, state: the next block tries again). */
const ContentSet* SynthEngine::announceContent() noexcept
{
    if (controlPos != 0)
        return contentHeld; // mid-control-period: keep the previous ContentSet pinned until the table-switch crossfade completes at controlPos == 0
    uint32_t tries = 0;
    bool stored = false, settled = false;
    void (*const hook) (void*) = announceHook.load (std::memory_order_acquire);
    for (int attempt = 0; attempt < kContentAnnounceTries && ! settled; ++attempt)
    {
        ++tries;
        const ContentSet* const cand = contentCurrent.load();
        if (cand == contentHeld)
        {
            settled = true;                          // the pinned set is the current one
            break;
        }
        contentHold[contentHeldSlot ^ 1].store (cand);
        stored = true;
        if (hook != nullptr)
            hook (announceHookArg.load (std::memory_order_relaxed));   // tests only
        if (cand == contentCurrent.load())
        {
            contentHeld = cand;
            contentHeldSlot ^= 1;
            statContentAdoptions.store (statContentAdoptions.load (std::memory_order_relaxed) + 1u, std::memory_order_relaxed);
            settled = true;
        }
    }
    if (! settled)
    {
        // every attempt lost against a publication: keep the set that is pinned, and do not leave the last candidate pinned
        if (stored)
            contentHold[contentHeldSlot ^ 1].store (nullptr);
        statContentFallbacks.store (statContentFallbacks.load (std::memory_order_relaxed) + 1u, std::memory_order_relaxed);
    }
    if (tries > statContentMaxTries.load (std::memory_order_relaxed))
        statContentMaxTries.store (tries, std::memory_order_relaxed);
    return contentHeld;
}

std::shared_ptr<const ContentSet> SynthEngine::preparedOscContent()
{
    std::lock_guard<std::mutex> lock (contentMutex);
    return contentOwned.empty() ? nullptr : contentOwned.back();
}

void SynthEngine::rebuildContent()
{
    publishContent (ContentSet::build (contentState, contentStore, spectralOscMask()));
}

void SynthEngine::setContent (const StateContent& content)
{
    std::lock_guard<std::mutex> lock (contentWriterMutex);
    noteTuning.setContent (content.tuning);
    contentHub.publish (content);
    contentState = content;
    rebuildContent();
}

void SynthEngine::setPreparedContent (const StateContent& state, std::shared_ptr<const ContentSet> decoded)
{
    std::lock_guard<std::mutex> lock (contentWriterMutex);
    noteTuning.setContent (state.tuning);
    contentHub.publish (state);
    contentState = state;
    publishContent (std::move (decoded));
}

void SynthEngine::setContentStore (const IContentStore* store)
{
    std::lock_guard<std::mutex> lock (contentWriterMutex);
    contentStore = store;
    rebuildContent();
}

float SynthEngine::readParam (uint32_t id) const noexcept
{
    const int i = findParamIndex (id);
    return i >= 0 ? params[static_cast<size_t> (i)].load (std::memory_order_relaxed) : 0.0f;
}

void SynthEngine::setParam (uint32_t id, float plain) noexcept
{
    setParamAt (findParamIndex (id), plain);
}

void SynthEngine::setParamAt (int i, float plain) noexcept
{
    if (i < 0 || i >= static_cast<int> (paramCount()) || std::isnan (plain))
        return;
    const bool changed = storeParamAt (i, plain);
    // a write of the value the parameter already holds (the host and the display repeat values) needs no new snapshot: the generation moves only for a changed bit pattern
    // (kSavingParamDiff off: as before, every write moves it)
    if (changed || (savingsOff.load (std::memory_order_relaxed) & kSavingParamDiff) != 0)
        paramGen.fetch_add (1u, std::memory_order_release);
}

int SynthEngine::applyDefaultParams() noexcept
{
    const ParamInfo* table = paramTable();
    const int count = static_cast<int> (paramCount());
    int written = 0;
    for (int i = 0; i < count; ++i)
        if (paramHook[static_cast<size_t> (i)] != 0)   // the other defaults are in `params` already (the constructor): a write of them changes nothing
        {
            setParamAt (i, table[i].def);
            ++written;
        }
    return written;
}

void SynthEngine::setPresetParams (const ParamValues& values) noexcept
{
    presetStaged.fetch_add (1u, std::memory_order_acq_rel);   // first: from here the audio thread keeps the snapshot of the old state until beginPreset () and its swap
    const int count = static_cast<int> (paramCount());
    for (int i = 0; i < count; ++i)
        if (! std::isnan (values.plain[i]))
            storeParamAt (i, values.plain[i]);
    setMixerMasks (values.mixerMute, values.mixerSolo);   // the masks are part of the preset: ParamValues::defaults() carries none, so that clears them, as a load does
}

void SynthEngine::beginPreset() noexcept
{
    paramGen.fetch_add (1u, std::memory_order_release);        // generation first, request second: a block that sees the request sees the new generation (process loads generation, staged, request in this order,
    presetRequest.fetch_add (1u, std::memory_order_acq_rel);   // and holds the snapshot while a stage is not swapped yet, so a block that sees only the generation ignores it)
}

/** The swap of a preset change, audio thread, at a block start with the output silent: what a fresh engine starts with, except the controllers of the player (bend, mod wheel, sustain pedal state, mixer masks). */
void SynthEngine::applyPresetBoundary() noexcept
{
    silence();   // voices, ghosts, the effect racks (their state and LFO phases), the latency delays, the voice count gain, held keys
    for (auto& v : voices)
    {
        v->reset();   // kill () keeps the last bus levels a new note on the voice would declick from
    }
    noteCounter = 0;
    numClipHeld = numClipPlaying = 0;
    resetSequencers();
    classicOpening = {};
    classicHistory = classicwt::kHistoryStart;
    voiceCtlCounter = 0;
    lastNoteSemis = 60.0f;
    lastVelocity = 0.0f;
    haveLastNote = false;
    heldSrcValid = false;
    spectralScratch->start.reset();
    for (auto& row : chokeLatest)
        for (auto& x : row)
            x = 0;
    for (auto& x : chokeCounter)
        x = 0;
    for (int m = 0; m < 8; ++m)
        macroOverridden[m] = false;
    for (auto& p : lfoPhase)
        p = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        rlfo[i].seed (static_cast<uint32_t> (i) * 4093u + 1u);
        rlfoSh[i] = ClassicSampleHoldState{};
        rlfoValue[i] = 0.0f;
        rlfoValueY[i] = -1.0f;
        rlfoUnits[i] = 0.0f;
    }
    for (int i = 0; i < gnumTouched; ++i)
    {
        gdelta[static_cast<size_t> (gtouched[static_cast<size_t> (i)])] = 0.0f;
        gdeltaR[static_cast<size_t> (gtouched[static_cast<size_t> (i)])] = 0.0f;
    }
    gnumTouched = 0;
    for (int i = 0; i < pnumTouched; ++i)
        pdelta[static_cast<size_t> (ptouched[static_cast<size_t> (i)])] = 0.0f;
    pnumTouched = 0;
    mixCached = latCached = false;
    lastControlSnapEpoch = 0xFFFFFFFFu;
    prevGTouched = false;
    controlPos = 0;
    tableSwitchHold = 0;   // no voice is left that crossfades: the tables and the content of the new state are taken in this block
    snapMasterGain = true;
    ++baseEpoch;   // what a voice derived from the parameters (and kept after its note ended) is derived again: a note starts as on a fresh engine
    presetFading = false;
    presetFadeLeft = 0;
    presetApplied = presetSeen;
    presetSwapCount.fetch_add (1u, std::memory_order_release);
}

bool SynthEngine::storeParamAt (int i, float plain) noexcept
{
    const float v = constrainValue (paramTable()[i], plain);
    const float held = params[static_cast<size_t> (i)].load (std::memory_order_relaxed);
    uint32_t newBits, heldBits;
    std::memcpy (&newBits, &v, sizeof newBits);
    std::memcpy (&heldBits, &held, sizeof heldBits);
    const bool changed = newBits != heldBits; // the bit pattern, as the snapshot compares: -0 and +0 are different values
    params[static_cast<size_t> (i)].store (v, std::memory_order_relaxed);
    const uint8_t hook = paramHook[static_cast<size_t> (i)];
    if (hook == 0)
        return changed;
    if (hook & kHookWt)
        for (int k = 0; k < 8; ++k)
            if (wtParamIdx[k] == i)
            {
            const int choice = std::clamp (static_cast<int> (v + 0.5f), 0, kNumWavetableChoices - 1);
            requestBuiltinWavetable (k, choice);   // lock free: the background builder takes the latest request of each slot; until the table is built the oscillator keeps playing the one it had
            if (k < 4 && prepared && morphTypeParamIdx[k] >= 0
                && static_cast<int> (params[static_cast<size_t> (morphTypeParamIdx[k])].load (std::memory_order_relaxed) + 0.5f) != 0)
            {
                if (! realtimeFlag)
                {
                    if (choice == kWavetablePresetTable)
                    {
                        if (auto cs = preparedOscContent())
                            if (cs->userTable[k])
                                cs->userTable[k]->buildSpectrum();
                    }
                    else
                        ensureBuiltinWavetableSpectra (1u << choice);
                }
                else if (lazyBank)
                {
                    if (choice == kWavetablePresetTable)
                        requestUserWavetableSpectrum (userSpecSlot[k]);
                    else
                        requestBuiltinWavetableSpectrum (choice);
                }
            }
            break;
        }
    if (hook & kHookOscType)
        for (int o = 0; o < 4; ++o)
            if (oscTypeParamIdx[o] == i)
            {
                if (prepared && ! realtimeFlag && static_cast<int> (v + 0.5f) == kOscTypeSpectral)
                {
                    if (auto cs = preparedOscContent())
                        if (cs->sample[o].valid && ! cs->sample[o].analysis.valid())
                        {
                            std::lock_guard<std::mutex> lock (contentWriterMutex);
                            rebuildContent();
                        }
                }
                break;
            }
    if (hook & kHookMorphType)
        for (int o = 0; o < 4; ++o)
            if (morphTypeParamIdx[o] == i)
            {
                if (prepared && static_cast<int> (v + 0.5f) != 0)
                {
                    const int choice = wtParamIdx[o] >= 0
                        ? std::clamp (static_cast<int> (params[static_cast<size_t> (wtParamIdx[o])].load (std::memory_order_relaxed) + 0.5f), 0, kNumWavetableChoices - 1)
                        : kWavetableSaw;
                    if (! realtimeFlag)
                    {
                        if (choice == kWavetablePresetTable)
                        {
                            if (auto cs = preparedOscContent())
                                if (cs->userTable[o])
                                    cs->userTable[o]->buildSpectrum();
                        }
                        else
                            ensureBuiltinWavetableSpectra (1u << choice);
                    }
                    else if (lazyBank)
                    {
                        if (choice == kWavetablePresetTable)
                            requestUserWavetableSpectrum (userSpecSlot[o]);
                        else
                            requestBuiltinWavetableSpectrum (choice);
                    }
                }
                break;
            }
    if (hook & kHookFxType)
        for (int s = 0; s < kNumFxInstances; ++s)
            if (fxiTypeIndex[s] == i)
            {
                try
                {
                    if (fxWorker.joinable())
                    {
                        // live run: no allocation on this thread (it may be the host's audio thread); the worker builds the module
                        fxWant[s].store (static_cast<int> (v + 0.5f), std::memory_order_release);
                        fxWorkDue.store (true, std::memory_order_release);
                        fxWake.notify();   // lock free (dsp/helper_thread.h)
                    }
                    else
                        fxPool.typeChanged (s, static_cast<int> (v + 0.5f)); // offline: at once
                }
                catch (...)
                {
                }
                break;
            }
    if (hook & (kHookOscType | kHookMorphType | kHookFilterModel | kHookFilterStyle))
    {
        if (prepared)
        {
            const uint32_t want = computeVoiceResourceMask();
            const uint32_t built = voiceResBuiltMask.load (std::memory_order_acquire);
            if ((want & ~built) != 0)
            {
                if (fxWorker.joinable())
                {
                    voiceResWantMask.fetch_or (want, std::memory_order_release);
                    fxWorkDue.store (true, std::memory_order_release);
                    fxWake.notify();
                }
                else
                {
                    // no worker (offline, tests): the same hand-over as the live run, built on this thread and adopted by the audio thread at the start of its next block.
                    // The voices' buffers are only ever written by the audio thread (adoption, clearState) or before the audio runs (prepare).
                    voiceResWantMask.fetch_or (want, std::memory_order_release);
                    serviceVoiceResourceRequests();
                }
            }
        }
    }
    return changed;
}

float SynthEngine::getParam (uint32_t id) const noexcept
{
    return readParam (id);
}

bool SynthEngine::supportsParam (uint32_t id) const noexcept
{
    const int i = findParamIndex (id);
    if (i < 0)
        return false;
    return isImplemented (static_cast<size_t> (i));
}

void SynthEngine::setQuality (const Quality& q) noexcept
{
    voiceCap.store (std::clamp (q.maxVoices, 1, kMaxVoices), std::memory_order_relaxed);
    unisonCap.store (std::clamp (q.maxUnison, 1, kMaxUnisonVoices), std::memory_order_relaxed);
    qualityTier.store (q.oversampling <= 1 ? 0 : (q.interpolation == Interpolation::spectral ? 2 : 1), std::memory_order_relaxed);
    economyMask.store (economyOf (q), std::memory_order_relaxed);
    spectralStartOn.store (spectralStartOf (q), std::memory_order_relaxed);
    spectralStartBudget.store (q.spectralStartBudgetUs, std::memory_order_relaxed);
    if (spectralStartCacheOf (q))
        spectral::StartCache::instance().prepare();   // allocates the table once, here and not on the audio thread
    spectralStartCacheOn.store (spectralStartCacheOf (q), std::memory_order_relaxed);
    tierLowCap.store (q.economy < 0 && q.oversampling <= 1, std::memory_order_relaxed);
    fxMask.store (q.fxMask, std::memory_order_relaxed);
    fxMakeup.store (q.fxMakeup, std::memory_order_relaxed);
    fxBudgetPct.store (std::max (q.fxBudgetPct, 0), std::memory_order_relaxed);
}

bool SynthEngine::fxBudgetStatus (FxBudgetStatus& out) const noexcept
{
    out.budgetCenti = fxBudgetPct.load (std::memory_order_relaxed) * 100;
    out.admittedCenti = budgetStatus[0].load (std::memory_order_relaxed);
    out.requestedCenti = budgetStatus[1].load (std::memory_order_relaxed);
    out.overModules = static_cast<uint32_t> (budgetStatus[2].load (std::memory_order_relaxed));
    out.overSlots = static_cast<uint32_t> (budgetStatus[3].load (std::memory_order_relaxed));
    return true;
}

/** The gain of the bypassed effects of bus `b` for this block (`prev` -> `now`, 1 when the bus rack bypasses nothing that has a model). With nothing shared between Main and the bus it is the product
    of the gains of the effects, as inside any rack. A bus whose input is a copy of what Main carries (a source with a send to the bus and its own way to Main) adds up with Main in amplitude when
    its effects are bypassed, but not (or less) when they are active: the gain G then solves  Pm + G^2 Pb + 2 G C = Pm + Pb Pmod + 2 A C  for the powers of Main (Pm), the bus input (Pb), their
    cross term (C, all measured before the racks, smoothed over 100 ms) and the power gain Pmod and coherent amplitude A of the bypassed effects. */
void SynthEngine::makeupOfBus (int b, int n, float& prev, float& now) noexcept
{
    float pw, co, amp;
    prev = now = 1.0f;
    if (!fx[b].busMakeup (pw, co, amp))
    {
        busMkSeen[b] = false;
        busMkPrev[b] = busMkNow[b] = 1.0f;
        return;
    }
    double sm = 0.0, sb = 0.0, sc = 0.0;
    for (int i = 0; i < n; ++i)
    {
        sm += static_cast<double> (mixL[0][i]) * mixL[0][i] + static_cast<double> (mixR[0][i]) * mixR[0][i];
        sb += static_cast<double> (mixL[b][i]) * mixL[b][i] + static_cast<double> (mixR[b][i]) * mixR[b][i];
        sc += static_cast<double> (mixL[0][i]) * mixL[b][i] + static_cast<double> (mixR[0][i]) * mixR[b][i];
    }
    double* st = busStat[b];
    if (sm + sb > 1.0e-12 * static_cast<double> (n))
    {
        const double k = busMkSeen[b] ? (n == kControlPeriod ? busMkAlpha32 : 1.0 - std::exp (-static_cast<double> (n) / (0.1 * sampleRate))) : 1.0;
        st[0] += (sm / n - st[0]) * k;
        st[1] += (sb / n - st[1]) * k;
        st[2] += (sc / n - st[2]) * k;
    }
    float target = amp;
    const double pm = st[0], pb = st[1], c = st[2];
    if (fxMakeup.load (std::memory_order_relaxed) && pb > 1.0e-12 && pm > 1.0e-12)
    {
        const double disc = c * c + pb * (pb * pw + 2.0 * co * c);
        if (disc > 0.0)
        {
            const double g = (-c + std::sqrt (disc)) / pb;
            if (g > 0.0)
                target = static_cast<float> (g);
        }
    }
    target = std::clamp (target, 0.03f, 16.0f);
    if (!busMkSeen[b])
    {
        busMkPrev[b] = 1.0f;
        busMkNow[b] = target;
        busMkSeen[b] = true;
    }
    else
    {
        busMkPrev[b] = busMkNow[b];
        busMkNow[b] += (target - busMkNow[b]) * (n == kControlPeriod ? busMkSmooth32 : (1.0f - std::exp (-static_cast<float> (n) / (0.02f * static_cast<float> (sampleRate)))));
    }
    prev = busMkPrev[b];
    now = busMkNow[b];
}

void SynthEngine::setTransport (const TransportInfo& t) noexcept
{
    tpBpm.store (t.bpm > 0.0 ? t.bpm : 120.0, std::memory_order_relaxed);
    tpPos.store (t.songPosBeats, std::memory_order_relaxed);
    tpPlaying.store (t.playing, std::memory_order_relaxed);
}

void SynthEngine::prepare (double newSampleRate, int maxBlockFrames, const Quality& quality)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    busMkAlpha32 = 1.0 - std::exp (-static_cast<double> (kControlPeriod) / (0.1 * sampleRate));
    busMkSmooth32 = 1.0f - std::exp (-static_cast<float> (kControlPeriod) / (0.02f * static_cast<float> (sampleRate)));
    cachedReadoutFrames = -1;
    setQuality (quality);
    realtimeFlag = quality.realtime;
    // The built-in tables (allocates, FFTs: not on the audio thread). Offline (tests, renders) and every shell that does not ask for lazyTables: all of them here, as always. Lazy (the MPC shell): the one cycle
    // tables (a few ms) and the tables the current parameters name are built here; any other table is built when it is first chosen, by a low priority thread that takes the latest request of each
    // oscillator. Until it is ready the oscillator keeps playing the table it had (see wtHeld, below).
    if (quality.realtime && quality.lazyTables)
    {
        ensureBuiltinSingleCycleTables();
        ensureBuiltinWavetables (wavetableMaskOfParams());
        ensureBuiltinWavetableSpectra (morphSpectrumMaskOfParams());
        if (! lazyBank)
        {
            startBuiltinBankBackground();
            lazyBank = true;
        }
    }
    else
    {
        ensureAllBuiltinWavetables();
        ensureBuiltinWavetableSpectra (morphSpectrumMaskOfParams());
    }
    if (auto cs = preparedOscContent())
        for (int o = 0; o < 4; ++o)
            if (cs->userTable[o] && ! cs->userTable[o]->spectrumReady() && morphTypeParamIdx[o] >= 0
                && static_cast<int> (params[static_cast<size_t> (morphTypeParamIdx[o])].load (std::memory_order_relaxed) + 0.5f) != 0)
                cs->userTable[o]->buildSpectrum();
    for (int o = 0; o < 4; ++o)   // the tables the oscillators play when the first block comes: the ones the parameters name (built just now)
    {
        const int idx = wtParamIdx[o];
        const int choice = idx >= 0 ? std::clamp (static_cast<int> (params[static_cast<size_t> (idx)].load (std::memory_order_relaxed) + 0.5f), 0, kNumWavetableChoices - 1) : kWavetableSaw;
        wtHeld[o] = choice == kWavetablePresetTable ? nullptr : builtinWavetableIfReady (choice);
    }
    // the lazily built tables of the keys (they allocate on first use): build them here
    (void) paramIndex();
    (void) fxIndex();
    (void) libKeys (0);   // the library oscillator key table (snprintf, hashing on its first call): not on the audio thread
    (void) destLawOf (0);
    (void) WtOsc::decimatorTaps();
    (void) isImplemented (0);

    const auto tVoices0 = std::chrono::steady_clock::now();
    stopFxWorker();   // stop before resetting voices/resource queues
    clearVoiceResourceBatches();
    voices.clear();
    activeMask = 0;
    heldSrcValid = false;
    voiceResWantMask.store (0, std::memory_order_relaxed);
    voiceResBuiltMask.store (0, std::memory_order_relaxed);
    voiceResWorkerMask = 0;
    // Economy control retires stolen voices immediately and carries their fades in ghosts[]. Full control keeps
    // the original pool so bursts can use every free slot for the 50 ms tails. Live-switchable callers also need all slots.
    const bool fixedGhostPool = quality.fixedVoiceProfile && (economyOf (quality) & kEconomyControl) != 0;
    const int preparedCap = fixedGhostPool ? std::clamp (quality.maxVoices, 1, kMaxVoices) : kMaxVoices;
    preparedMaxUnison = quality.fixedVoiceProfile ? std::clamp (quality.maxUnison, 1, kMaxUnisonVoices) : kMaxUnisonVoices;
    if (!engineMorphScratch)
        engineMorphScratch = std::make_unique<MorphScratch>();
    const int poolSize = preparedCap + kSpareVoices;
    for (int i = 0; i < poolSize; ++i)
    {
        voices.push_back (std::make_unique<Voice>());
        voices.back()->prepare (sampleRate, preparedMaxUnison, engineMorphScratch.get(), true);
        voices.back()->attachPool (&activeMask, i);
    }
    ensureVoiceResourcesSync (computeVoiceResourceMask());
    sustainPendingMask = 0;
    base.assign (paramCount(), 0.0f);
    for (IntDelay* d : { &dlVoices, &dlBusOut[0], &dlBusOut[1], &dlBusIn[0], &dlBusIn[1], &dlMainOut, &dlDirect })
        d->prepare();   // the latency delays get their buffers here: set () on the audio thread must not allocate (test_rt_alloc)
    classifyParams (paramClass);
    gdelta.assign (paramCount(), 0.0f);
    gdeltaR.assign (paramCount(), 0.0f);
    gtouched.assign (static_cast<size_t> (kNumModSlots), 0);
    pdelta.assign (paramCount(), 0.0f);
    ptouched.assign (static_cast<size_t> (kNumModSlots), 0);
    pnumTouched = 0;
    const auto tFx0 = std::chrono::steady_clock::now();
    prepareVoicesMs.store (std::chrono::duration<double, std::milli> (tFx0 - tVoices0).count(), std::memory_order_relaxed);
    {
        int types[kNumFxInstances];
        for (int s = 0; s < kNumFxInstances; ++s) // the types set before prepare ()
            types[s] = static_cast<int> (params[static_cast<size_t> (fxiTypeIndex[s])].load (std::memory_order_relaxed) + 0.5f);
        fxPool.prepare (sampleRate, types);
    }
    if (realtimeFlag)
        startFxWorker();
    budgetEpoch = 0xFFFFFFFFu; // the FX budget is admitted again with the first block
    lastFxBudgetPct = -1;
    fxBudget = synth::FxBudgetResult {};
    for (int s = 0; s < 4; ++s)
        budgetStatus[s].store (0, std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i)
    {
        fx[i].setOverBudget (0u, 0u);
        fx[i].setRack (i);
        fx[i].setPool (&fxPool);
        fx[i].setBusDeferred (i != 0);
        fx[i].prepare (sampleRate, maxBlockFrames);
    }
    prepareFxMs.store (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - tFx0).count(), std::memory_order_relaxed);
    smoothedGain.reset (sampleRate, 0.02);
    presetFadeTotal = std::max (1, static_cast<int> (std::lround (sampleRate * kPresetFadeSeconds)));
    presetFading = false;
    presetFadeLeft = 0;
    presetDeferredCount = 0;
    morphCache.prepare();
    snapValid = false;
    mixCached = latCached = false;
    lastControlSnapEpoch = 0xFFFFFFFFu;
    prevGTouched = false;
    prepared = true;
    reset();
}

unsigned SynthEngine::wavetableMaskOfParams() const noexcept
{
    unsigned mask = 0;
    for (int k = 0; k < 8; ++k)
        if (wtParamIdx[k] >= 0)
            mask |= 1u << std::clamp (static_cast<int> (params[static_cast<size_t> (wtParamIdx[k])].load (std::memory_order_relaxed) + 0.5f), 0, kNumWavetableChoices - 1);
    return mask;
}

unsigned SynthEngine::spectralOscMask() const noexcept
{
    unsigned mask = 0;
    for (int o = 0; o < 4; ++o)
        if (oscTypeParamIdx[o] >= 0 && static_cast<int> (params[static_cast<size_t> (oscTypeParamIdx[o])].load (std::memory_order_relaxed) + 0.5f) == kOscTypeSpectral)
            mask |= 1u << o;
    return mask;
}

unsigned SynthEngine::morphSpectrumMaskOfParams (const float* plain, size_t count) const noexcept
{
    unsigned mask = 0;
    for (int o = 0; o < 4; ++o)
    {
        const int mi = morphTypeParamIdx[o];
        if (mi < 0)
            continue;
        const int mtype = plain != nullptr
            ? (static_cast<size_t> (mi) < count ? static_cast<int> (plain[mi] + 0.5f) : 0)
            : static_cast<int> (params[static_cast<size_t> (mi)].load (std::memory_order_relaxed) + 0.5f);
        if (mtype == 0)
            continue;
        const int wi = wtParamIdx[o];
        const int choice = wi >= 0
            ? (plain != nullptr
                ? (static_cast<size_t> (wi) < count ? std::clamp (static_cast<int> (plain[wi] + 0.5f), 0, kNumWavetableChoices - 1) : kWavetableSaw)
                : std::clamp (static_cast<int> (params[static_cast<size_t> (wi)].load (std::memory_order_relaxed) + 0.5f), 0, kNumWavetableChoices - 1))
            : kWavetableSaw;
        if (choice != kWavetablePresetTable)
            mask |= 1u << choice;
    }
    return mask;
}

void SynthEngine::ensureUserSpectraIfNeeded (const std::shared_ptr<const ContentSet>& set) const noexcept
{
    if (! set)
        return;
    for (int o = 0; o < 4; ++o)
    {
        if (! set->userTable[o] || set->userTable[o]->spectrumReady())
            continue;
        const int mi = morphTypeParamIdx[o];
        if (mi >= 0 && static_cast<int> (params[static_cast<size_t> (mi)].load (std::memory_order_relaxed) + 0.5f) != 0)
        {
            if (realtimeFlag && lazyBank)
                requestUserWavetableSpectrum (userSpecSlot[o]);
            else
                set->userTable[o]->buildSpectrum();
        }
    }
}

void SynthEngine::readyContentFor (const float* plain, size_t count) noexcept
{
    if (plain == nullptr)
        return;
    unsigned mask = 0;
    for (int k = 0; k < 8; ++k)
        if (wtParamIdx[k] >= 0 && static_cast<size_t> (wtParamIdx[k]) < count)
            mask |= 1u << std::clamp (static_cast<int> (plain[wtParamIdx[k]] + 0.5f), 0, kNumWavetableChoices - 1);
    ensureBuiltinWavetables (mask);
    ensureBuiltinWavetableSpectra (morphSpectrumMaskOfParams (plain, count));
    if (auto cs = preparedOscContent())
        for (int o = 0; o < 4; ++o)
            if (cs->userTable[o] && ! cs->userTable[o]->spectrumReady() && morphTypeParamIdx[o] >= 0
                && static_cast<size_t> (morphTypeParamIdx[o]) < count && static_cast<int> (plain[morphTypeParamIdx[o]] + 0.5f) != 0)
                cs->userTable[o]->buildSpectrum();
}

unsigned SynthEngine::spectralOscMaskOf (const float* plain, size_t count) const noexcept
{
    unsigned mask = 0;
    for (int o = 0; o < 4; ++o)
        if (oscTypeParamIdx[o] >= 0 && static_cast<size_t> (oscTypeParamIdx[o]) < count
            && static_cast<int> (plain[oscTypeParamIdx[o]] + 0.5f) == kOscTypeSpectral)
            mask |= 1u << o;
    return mask;
}

bool SynthEngine::contentReadyFor (const StateContent& content, const float* plain, size_t count) const noexcept
{
    if (plain == nullptr)
        return false;
    for (int k = 0; k < 8; ++k)   // a built-in table the values name that is not built: the host thread would build it
        if (wtParamIdx[k] >= 0 && static_cast<size_t> (wtParamIdx[k]) < count
            && ! builtinWavetableSettled (std::clamp (static_cast<int> (plain[wtParamIdx[k]] + 0.5f), 0, kNumWavetableChoices - 1)))
            return false;
    const unsigned spectra = morphSpectrumMaskOfParams (plain, count);
    for (int c = 0; c < kNumWavetableChoices; ++c)
        if (((spectra >> c) & 1u) != 0)
        {
            const Wavetable* t = builtinWavetableIfReady (c);
            if (t != nullptr && ! t->spectrumReady())
                return false;
        }
    if (! content.samples.empty() || ! content.instruments.empty() || ! content.impulses.empty())
        return false;   // decoded (and analysed) from files on every set: never cheap
    for (const ContentWavetable& w : content.wavetables)
    {
        if (w.osc < 1 || w.osc > 4)
            continue;
        const std::string key = WavetableRegistry::keyForContentRef (w.ref.sha256);
        const std::shared_ptr<const Wavetable> resident = key.empty() ? nullptr : WavetableRegistry::instance().find (key);
        if (! resident)
            return false;   // a file table that is not in memory: read, decoded, FFT'd and its cache written
        const int mi = morphTypeParamIdx[w.osc - 1];
        if (mi >= 0 && static_cast<size_t> (mi) < count && static_cast<int> (plain[mi] + 0.5f) != 0 && ! resident->spectrumReady())
            return false;
    }
    return true;
}

std::shared_ptr<const ContentSet> SynthEngine::prepareStateContent (const StateContent& content, const float* plain, size_t count, const IContentStore* store)
{
    if (plain == nullptr)
        return {};
    readyContentFor (plain, count);   // the built-in tables and spectra, as the synchronous load does before it sets the parameters
    std::shared_ptr<const ContentSet> set = ContentSet::build (content, store, spectralOscMaskOf (plain, count));
    if (set)
        for (int o = 0; o < 4; ++o)
            if (set->userTable[o] && ! set->userTable[o]->spectrumReady() && morphTypeParamIdx[o] >= 0
                && static_cast<size_t> (morphTypeParamIdx[o]) < count && static_cast<int> (plain[morphTypeParamIdx[o]] + 0.5f) != 0)
                set->userTable[o]->buildSpectrum();   // what readyContent () does after the synchronous load, before the set is published
    return set;
}

bool SynthEngine::contentPending() const noexcept
{
    for (int k = 0; k < 8; ++k)
        if (wtParamIdx[k] >= 0 && ! builtinWavetableSettled (std::clamp (static_cast<int> (params[static_cast<size_t> (wtParamIdx[k])].load (std::memory_order_relaxed) + 0.5f), 0, kNumWavetableChoices - 1)))
            return true;
    return false;
}

void SynthEngine::readyContent() noexcept
{
    ensureBuiltinWavetables (wavetableMaskOfParams());
    ensureBuiltinWavetableSpectra (morphSpectrumMaskOfParams());
    if (auto cs = preparedOscContent())
        for (int o = 0; o < 4; ++o)
            if (cs->userTable[o] && ! cs->userTable[o]->spectrumReady() && morphTypeParamIdx[o] >= 0
                && static_cast<int> (params[static_cast<size_t> (morphTypeParamIdx[o])].load (std::memory_order_relaxed) + 0.5f) != 0)
                cs->userTable[o]->buildSpectrum();
}

double SynthEngine::wavetableBuildMs() const noexcept
{
    return builtinBankBuildMs();
}

void SynthEngine::silence() noexcept
{
    voiceCountGainCur = voiceCountGainPrev = 1.0f;
    voiceCountGainDb = 0.0f;
    vcgRampStart = 0;
    vcgRampLen = kControlPeriod;
    lastVoiceCountGain.store (1.0f, std::memory_order_relaxed);
    for (auto& g : ghosts)
        g.used = false;
    // the host transport stopped: notes and effect tails end at once, parameters, controllers and content stay
    for (auto& v : voices)
        v->kill();
    for (auto& f : fx)
        f.reset();
    clearLatencyDelays();
    sustainPendingMask = 0;
    numPressed = 0;
    resetSequencers();
}

void SynthEngine::clearLatencyDelays() noexcept
{
    dlVoices.clear();
    dlMainOut.clear();
    dlDirect.clear();
    for (int b = 0; b < 2; ++b)
    {
        dlBusOut[b].clear();
        dlBusIn[b].clear();
    }
}

void SynthEngine::reset()
{
    readoutDemand.store (kReadoutDemandBlocks, std::memory_order_relaxed);
    fxAsleepShown = 0;
    liveFxAsleep.store (0u, std::memory_order_relaxed);
    readoutIdle = false;
    for (int ch = 0; ch < 2; ++ch)
        for (int s = 0; s < LiveValues::kMaxStrips; ++s)
        {
            stereoBlock[ch][s] = stereoShown[ch][s] = stereoHold[ch][s] = 0.0f;
            stereoHoldFrames[ch][s] = stereoClipFrames[ch][s] = 0;
            for (int field = 0; field < 6; ++field) liveStereoMeter[field][s].store (0.0f, std::memory_order_relaxed);
        }
    voiceCountGainCur = voiceCountGainPrev = 1.0f;
    voiceCountGainDb = 0.0f;
    vcgRampStart = 0;
    vcgRampLen = kControlPeriod;
    lastVoiceCountGain.store (1.0f, std::memory_order_relaxed);
    for (auto& g : ghosts)
        g.used = false;
    for (auto& v : voices)
        v->kill();
    for (auto& f : fx)
        f.reset();
    clearLatencyDelays();
    mixCached = latCached = false;
    lastControlSnapEpoch = 0xFFFFFFFFu;
    prevGTouched = false;
    heldSrcValid = false;
    for (int c = 0; c < numChannels; ++c)
    {
        bendSemis[c] = modWheel[c] = cc1ModWheel[c] = aftertouch[c] = 0.0f;
        sustainDown[c] = false;
    }
    sustainPendingMask = 0;
    noteCounter = 0;
    numClipHeld = numClipPlaying = 0;
    resetSequencers();
    classicOpening = {};
    classicHistory = classicwt::kHistoryStart;
    voiceCtlCounter = 0;
    spectralScratch->start.reset();
    for (auto& row : chokeLatest)
        for (auto& x : row)
            x = 0;
    for (auto& x : chokeCounter)
        x = 0;
    controlPos = 0;
    tableSwitchHold = 0;
    numPressed = 0;
    haveLastNote = false;
    for (int m = 0; m < 8; ++m)
        macroOverridden[m] = false;
    for (auto& p : lfoPhase)
        p = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        rlfo[i].seed (static_cast<uint32_t> (i) * 4093u + 1u);
        rlfoSh[i] = ClassicSampleHoldState{};
        rlfoValue[i] = 0.0f;
        rlfoValueY[i] = -1.0f;
        rlfoUnits[i] = 0.0f;
    }
    for (int i = 0; i < gnumTouched; ++i)
    {
        gdelta[static_cast<size_t> (gtouched[static_cast<size_t> (i)])] = 0.0f;
        gdeltaR[static_cast<size_t> (gtouched[static_cast<size_t> (i)])] = 0.0f;
    }
    gnumTouched = 0;
    for (int i = 0; i < pnumTouched; ++i)
        pdelta[static_cast<size_t> (ptouched[static_cast<size_t> (i)])] = 0.0f;
    pnumTouched = 0;
    classicMasterGain.reset();
    smoothedGain.setCurrentAndTarget (dbToGain (readParam (kParamMasterVolume)) * (readParam (kParamMasterVolume) > -60.0f ? 1.0f : 0.0f));
    activeCount.store (0, std::memory_order_relaxed);
    cntNoteOns = cntNoteOffs = cntUnmatched = cntStolen = 0;
}

namespace
{
inline int lowestSetBit (uint64_t m) noexcept
{
    return __builtin_ctzll (m);
}
} // namespace

template <class F> void SynthEngine::forEachActive (F&& f) noexcept
{
    if (globals.referenceControl)
    {
        for (size_t i = 0; i < voices.size(); ++i)
            if (voices[i]->isActive())
                f (static_cast<int> (i));
        return;
    }
    // a snapshot of the set: what f (i) does to voice i (a tick that ends it) does not change the other voices, so the set is the one the loop over the pool visits
    for (uint64_t m = activeMask; m != 0; m &= m - 1)
        f (lowestSetBit (m));
}

int SynthEngine::polyphonyLimit() const noexcept
{
    const MasterIdx& mi = paramIndex().master;
    const int preparedCap = static_cast<int> (voices.size()) - kSpareVoices;
    return std::clamp (std::min (voiceCap.load (std::memory_order_relaxed), static_cast<int> (base[static_cast<size_t> (mi.polyphony)] + 0.5f)), 1, preparedCap);
}

Voice* SynthEngine::freeVoice() noexcept
{
    for (auto& v : voices)
        if (!v->isActive())
            return v.get();
    return nullptr;
}

/** The voice to give up: released voices first (the quietest, then the oldest), then the sustained ones, then by the priority of the parameter. */
Voice* SynthEngine::pickVictim (bool includeKilling) noexcept
{
    const MasterIdx& mi = paramIndex().master;
    const int priority = static_cast<int> (base[static_cast<size_t> (mi.stealPriority)] + 0.5f);
    Voice* best = nullptr;
    int bestRank = 0;
    for (size_t i = 0; i < voices.size(); ++i)
    {
        Voice* v = voices[i].get();
        if (!v->isActive() || (v->killing() && !includeKilling))
            continue;
        const int rank = v->killing() ? 0 : (v->isReleased() ? 1 : ((sustainPendingMask & (uint64_t (1) << i)) != 0 ? 2 : 3));
        bool better = best == nullptr || rank < bestRank;
        if (!better && rank == bestRank)
        {
            if (rank <= 1)
                better = v->level() < best->level() || (v->level() == best->level() && v->serial() < best->serial());
            else
                switch (priority)
                {
                    case 1: better = v->serial() > best->serial(); break;      // Oldest: the newest goes
                    case 2: better = v->key() < best->key(); break;            // Highest: the lowest goes
                    case 3: better = v->key() > best->key(); break;            // Lowest: the highest goes
                    case 4: better = v->velocity() < best->velocity(); break;  // Velocity: the softest goes
                    default: better = v->serial() < best->serial(); break;     // Newest: the earliest goes
                }
        }
        if (better)
        {
            best = v;
            bestRank = rank;
        }
    }
    return best;
}

Voice* SynthEngine::allocateVoice (bool legato) noexcept
{
    const MasterIdx& mi = paramIndex().master;
    const int P = polyphonyLimit();
    int n = 0;
    for (const auto& v : voices)
        n += (v->isActive() && !v->killing()) ? 1 : 0;
    const bool killMode = base[static_cast<size_t> (mi.voiceOverride)] < 0.5f && !legato;
    Voice* free = freeVoice();
    if (free != nullptr && killMode && n >= P)
    {
        // Kill mode, the limit is reached: the voice killExcess () would pick (the same rule) is given up now, at this note-on, so that no more than the limit sound from the first sample of
        // the block (a strike of many notes used to start and render all of them for one control period before killExcess () ran at the next tick). killExcess () stays as the safety net.
        if (Voice* victim = pickVictim (false))
        {
            ++cntStolen;
            killOverflowVoice (*victim);
        }
        return free;
    }
    if (free != nullptr && (killMode || n < P))
        return free;
    Voice* victim = pickVictim (false);
    if (victim != nullptr)
    {
        ++cntStolen;
        spectralScratch->start.cancelSerial (victim->serial());   // the stolen voice starts a new note: its old note's waiting Spectral voices are gone
    }
    return victim != nullptr ? victim : (free != nullptr ? free : pickVictim (true));
}

void SynthEngine::ghostKill (Voice& v) noexcept
{
    spectralScratch->start.cancelSerial (v.serial());   // a Spectral voice of the note that has not started yet never will; the work booked for the ones that did is given back
    Ghost* slot = nullptr;
    for (auto& g : ghosts)
        if (!g.used)
        {
            slot = &g;
            break;
        }
    if (slot == nullptr)
        slot = &ghosts[0]; // all busy (more than 16 steals within a few ms): the oldest ramp is replaced
    for (int t = 0; t < 4; ++t)
    {
        slot->v[t][0] = v.lastBusLeft (t);
        slot->v[t][1] = v.lastBusRight (t);
    }
    slot->age = 0;
    slot->total = std::max (1, static_cast<int> (lowKillSeconds.load (std::memory_order_relaxed) * static_cast<float> (sampleRate)));
    slot->used = true;
    v.kill();
}

/** Adds the declick ramps of the stolen voices to the buses for n samples of the period; the ramp is linear in the sample count, so it does not depend on the block size. */
void SynthEngine::addGhosts (int n) noexcept
{
    for (auto& g : ghosts)
    {
        if (!g.used)
            continue;
        const float inv = 1.0f / static_cast<float> (g.total);
        // the gain of each sample is the same for the four buses: made once (the same expression of the same values), not once per bus (the reference, kSavingVoiceControl, makes it per bus)
        float gains[kControlPeriod];
        bool gainsMade = false;
        for (int t = 0; t < 4; ++t)
        {
            const float l = g.v[t][0], r = g.v[t][1];
            if (l == 0.0f && r == 0.0f)
                continue;
            if (globals.referenceControl)
            {
                for (int k = 0; k < n; ++k)
                {
                    const float gain = std::max (0.0f, 1.0f - static_cast<float> (g.age + k + 1) * inv);
                    mixL[t][k] += l * gain;
                    mixR[t][k] += r * gain;
                }
                continue;
            }
            if (!gainsMade)
            {
                for (int k = 0; k < n; ++k)
                    gains[k] = std::max (0.0f, 1.0f - static_cast<float> (g.age + k + 1) * inv);
                gainsMade = true;
            }
            for (int k = 0; k < n; ++k)
            {
                mixL[t][k] += l * gains[k];
                mixR[t][k] += r * gains[k];
            }
        }
        g.age += n;
        if (g.age >= g.total)
            g.used = false;
    }
}

void SynthEngine::updateLowestNote() noexcept
{
    float lowest = 1000.0f;
    forEachActive ([&] (int i)
    {
        const Voice& v = *voices[static_cast<size_t> (i)];
        if (!v.killing())
            lowest = std::min (lowest, v.tunedKeyNote());
    });
    globals.lowestNote = lowest;
}

int SynthEngine::killExcess() noexcept
{
    const int P = polyphonyLimit();
    int n = 0;
    forEachActive ([&] (int i) { n += voices[static_cast<size_t> (i)]->killing() ? 0 : 1; });
    while (n > P)
    {
        Voice* v = pickVictim (false);
        if (v == nullptr)
            break;
        ++cntStolen;
        killOverflowVoice (*v);
        --n;
    }
    return n;
}

void SynthEngine::killOverflowVoice (Voice& v) noexcept
{
    spectralScratch->start.cancelSerial (v.serial());
    if ((economyMask.load (std::memory_order_relaxed) & kEconomyControl) != 0)
        ghostKill (v); // tier low: the voice stops, a ramp of its last output fades on the buses
    else
        v.startKill(); // the envelopes fade to zero in 50 ms
}

void SynthEngine::removePressed (int playedKey, int channel) noexcept
{
    for (int i = 0; i < numPressed; ++i)
        if (pressed[i].playedKey == playedKey && pressed[i].channel == channel)
        {
            for (int j = i; j + 1 < numPressed; ++j)
                pressed[j] = pressed[j + 1];
            --numPressed;
            return;
        }
}

float SynthEngine::modVelocity() const noexcept
{
    int latest = -1;
    for (int i = 0; i < numPressed; ++i)
        if (latest < 0 || pressed[i].order > pressed[latest].order)
            latest = i;
    const float velocity = latest >= 0 ? pressed[latest].velocity : lastVelocity;
    if (velocity > 0.0f && base[static_cast<size_t> (paramIndex().classicMatrixTransfer)] >= 0.5f)
        return classicVelocity (velocity, globals.lfoContent != nullptr ? &globals.lfoContent->velocityCurve : nullptr);
    return velocity;
}

bool SynthEngine::hasVoice (const Pressed& n) const noexcept
{
    for (const auto& v : voices)
        if (v->isActive() && !v->isReleased() && !v->killing() && v->playedKey() == n.playedKey && v->channel() == n.channel)
            return true;
    return false;
}

/** Every LFO the modulation matrix routes moves the shared start cursor of the source instrument before the first note, whatever its type, amount or destination (measured:
    m-408): the number of routed LFOs picks the start draws of a monophonic note. A free-running LFO does not move it, nor does an LFO that is routed twice count twice. */
classicwt::PrngProfile SynthEngine::noiseGenProfileOf (const Voice* starting) const noexcept
{
    // the draw of a note depends on the number of keys held when it starts (a note whose key is up draws as a detached one, even while its release sounds): m-414
    int held = 0;
    for (const auto& v : voices)
        if (v.get() != starting && v->isActive() && ! v->isReleased() && ! v->killing())
            ++held;
    return held <= 0 ? classicwt::PrngProfile::noiseGen : held == 1 ? classicwt::PrngProfile::noiseGenHeld1 : held == 2 ? classicwt::PrngProfile::noiseGenHeld2 : classicwt::PrngProfile::noiseGenHeld3;
}

int SynthEngine::routedLfoCount() const noexcept
{
    const ParamIndex& pi = paramIndex();
    const uint64_t routed = matrix.sourceMask();
    int count = 0;
    for (int l = 0; l < 10; ++l)
        if ((routed >> srcLfo (l) & 1) != 0 && static_cast<int> (base[static_cast<size_t> (pi.lfo[l].syncType)] + 0.5f) != 1)
            ++count;
    for (int r = 0; r < 4; ++r)
        if ((((routed >> srcRlfo (r)) | (routed >> srcRlfoY (r))) & 1) != 0 && static_cast<int> (base[static_cast<size_t> (pi.rlfo[r].syncType)] + 0.5f) != 1)
            ++count;
    return count;
}

void SynthEngine::startNote (const Pressed& n, bool fromRecall, const Voice* releasing) noexcept
{
    const auto& indices = paramIndex();
    const MasterIdx& mi = indices.master;
    const bool legato = base[static_cast<size_t> (mi.legato)] >= 0.5f;
    const bool glideAlways = base[static_cast<size_t> (mi.portAlways)] >= 0.5f;
    NoteStart ns;
    ns.key = n.key;
    ns.playedKey = n.playedKey;
    ns.channel = n.channel;
    ns.noteId = n.noteId;
    ns.velocity = n.velocity;
    ns.tunedNote = tunedNotes[n.key & 127];
    ns.serial = noteCounter++;
    ns.sequence = ++voiceCtlCounter;
    const int others = fromRecall ? 1 : std::max (0, numPressed - 1); // the pressed notes besides this one
    if (!fromRecall && base[static_cast<size_t> (indices.classicMatrixTransfer)] >= 0.5f)
    {
        // The mono sample and hold LFO of the source restarts its clock (and takes the next measured row of values) at a note on while no voice sounds (m-452).
        bool anySounding = false;
        for (const auto& v : voices)
            if (v->isActive() && v->ampEnvelopeSounding())
            {
                anySounding = true;
                break;
            }
        if (!anySounding)
            for (int r = 0; r < 4; ++r)
            {
                const RlfoIdx& ri = indices.rlfo[r];
                if (ri.style >= 0 && static_cast<int> (base[static_cast<size_t> (ri.style)] + 0.5f) == 1 && static_cast<int> (base[static_cast<size_t> (ri.syncType)] + 0.5f) == 1)
                {
                    rlfoSh[r].source = static_cast<int> (base[static_cast<size_t> (ri.sourceLfo)] + 0.5f);
                    rlfo[r].restartClassic (rlfoSh[r]);
                }
            }
    }
    if (legato)
    {
        // legato: a held note is taken over without retriggering the envelopes (pitch glides if the portamento time is set)
        Voice* held = nullptr;
        for (auto& v : voices)
            if (v->isActive() && !v->isReleased() && !v->killing() && (held == nullptr || v->serial() > held->serial()))
                held = v.get();
        if (releasing != nullptr)
            held = const_cast<Voice*> (releasing);
        if (held != nullptr)
        {
            classicOpening.legato (fromRecall ? 0u : ns.serial);
            ns.glide = true;
            held->legatoTo (ns);
            lastNoteSemis = ns.tunedNote;
            haveLastNote = true;
            lastVelocity = n.velocity;
            return;
        }
    }
    ns.glide = haveLastNote && (glideAlways || others > 0);
    ns.glideFromSemis = releasing != nullptr ? releasing->currentSemitones() : lastNoteSemis;
    // Read the imported monophonic sources before allocation can put the old voice into a steal fade.
    uint32_t prevPhase[4][Voice::kPhaseCount];
    const bool mono = base[mi.polyphony] < 1.5f;
    const bool carryNoise = mono && base[indices.noise.on] >= 0.5f && base[indices.noise.classicPlayback] >= 0.5f;
    Voice::NoisePlayback prevNoise;
    bool havePrev = false, prevHeld = false, prevSounding = false;
    int heldBeforeStart = 0;
    const auto readPreviousPhases = [&]
    {
        const Voice* prev = nullptr;
        for (const auto& v : voices)
            if (v->isActive() && !v->killing())
            {
                if (!v->isReleased())
                    ++heldBeforeStart;
                if (prev == nullptr || v->serial() > prev->serial())
                    prev = v.get();
            }
        havePrev = prev != nullptr;
        prevHeld = havePrev && !prev->isReleased();
        prevSounding = havePrev && prev->ampEnvelopeSounding();
        if (carryNoise && havePrev)
            prev->captureNoisePlayback (prevNoise);
        for (int o = 0; havePrev && o < 4; ++o)
            prev->oscPhases (o, prevPhase[o]);
    };
    bool classicMono = carryNoise;
    if (mono)
        for (const auto& osc : indices.osc)
            classicMono = classicMono || (base[osc.type] < 0.5f && base[osc.uniLaw] >= 0.5f);
    if (classicMono)
        readPreviousPhases();

    Voice* chosen = fromRecall && releasing != nullptr && base[static_cast<size_t> (mi.voiceOverride)] >= 0.5f
                        ? const_cast<Voice*> (releasing) // Steal mode: the same voice is retaken
                        : allocateVoice (legato);
    if (chosen == nullptr)
        return;
    for (size_t i = 0; i < voices.size(); ++i)
        if (voices[i].get() == chosen)
            sustainPendingMask &= ~(uint64_t (1) << i); // a pedal hold that belonged to the voice's previous note does not carry over to the new one
    // poly legato: a note played while another is held continues that voice's envelopes instead of attacking again
    const Voice* heldVoice = nullptr;
    if (base[static_cast<size_t> (mi.polyLegato)] >= 0.5f && !legato)
        for (const auto& v : voices)
            if (v.get() != chosen && v->envelopeHeld() && !v->killing())
            {
                heldVoice = v.get();
                break;
            }
    if (!classicMono)
        readPreviousPhases();
    const bool classicMode = base[static_cast<size_t> (indices.classicMatrixTransfer)] >= 0.5f;
    // A voice whose amplitude envelope has ended is gone for the source instrument, however long the engine keeps it (the next note on it draws a fresh start phase)
    const bool stolen = chosen->isActive() && chosen->ampEnvelopeSounding();
    ns.envFromCurrent = classicMode && mono && stolen && !legato; // the imported mono voice retaken by a new note attacks from the envelope values it had (m-553)
    uint32_t stolenPhase[4][Voice::kPhaseCount] = {};
    if (stolen && classicMode)
        for (int o = 0; o < 4; ++o)
            chosen->oscPhases (o, stolenPhase[o]);
    ns.classicOpening = classicOpening.start (ns.serial, mono, prevSounding, fromRecall);
    ns.classicPrngProfile = !classicMode ? classicwt::PrngProfile::standard
        : (classicPrngProfile == 1 && !mono && prevHeld && ns.serial >= 1 && ns.serial < 5) ? classicwt::PrngProfile::hyperFreePolyHeld
        : (classicPrngProfile == 1 && !mono && prevSounding && ns.serial >= 1) ? classicwt::PrngProfile::hyperFreePolyOverlap
        : (classicPrngProfile == 2 && !mono && (prevSounding || classicOpening.sequence == classicwt::Opening::polyOverlap) && ns.serial >= 1 && ns.serial < 5)
            ? classicwt::PrngProfile::hyperRandomShPolyOverlap
        : (classicPrngProfile == 0 && mono) ? static_cast<classicwt::PrngProfile> (static_cast<int> (classicwt::PrngProfile::monoLfo0) + std::min (routedLfoCount(), classicwt::kMonoLfoProfiles - 1))
        : (classicPrngProfile == 0 && !mono && classicNoiseGenContext) ? noiseGenProfileOf (chosen)
        : static_cast<classicwt::PrngProfile> (classicPrngProfile);
    ns.classicHistory = fromRecall ? 0u : classicwt::historyAppend (classicHistory, prevHeld ? classicwt::kStartHeld : prevSounding ? classicwt::kStartTail : classicwt::kStartDetached);
    classicHistory = ns.classicHistory;
    globals.startHeldKeys = !mono && !fromRecall && (!chosen->isActive() || chosen->isReleased()) ? heldBeforeStart : -1;
    chosen->start (ns, chosen->lastL(), chosen->lastR());
    if (heldVoice != nullptr)
        chosen->inheritEnvelopes (*heldVoice);
    updateLowestNote();
    globals.freeLfoAhead = classicMode ? static_cast<float> (blockFramesLeft / sampleRate) : 0.0f; // the free LFOs of the imported mode read the clock of the end of the block of the note on (m-453)
    globals.startLfos = classicMode ? routedLfoCount() : -1;
    for (int i = 0; i < forcedDrawCount; ++i)
        if (forcedDrawSerial[i] == ns.serial)
            globals.forcedStartDraw = forcedDrawValue[i];
    chosen->tick (globals, static_cast<int> (std::find_if (voices.begin(), voices.end(), [&] (const auto& p) { return p.get() == chosen; }) - voices.begin()), controlPos);
    globals.freeLfoAhead = 0.0f;
    globals.forcedStartDraw = -1;
    globals.startHeldKeys = -1;
    globals.startLfos = -1;
    applyPhaseOptions (*chosen, havePrev ? prevPhase : nullptr, prevHeld);
    if (stolen && classicMode)
        for (int o = 0; o < 4; ++o)
            chosen->setOscPhases (o, stolenPhase[o]);
    if (prevNoise.loop.sample != nullptr)
        chosen->continueNoisePlayback (prevNoise);
    for (int o = 0; o < 4; ++o)
        if (chosen->multisampleZone (o) >= 0)
        {
            multiZone[o].store (chosen->multisampleZone (o), std::memory_order_relaxed);
            multiKey[o].store (chosen->multisampleKey (o), std::memory_order_relaxed);
        }
    lastNoteSemis = ns.tunedNote;
    haveLastNote = true;
    lastVelocity = n.velocity;
}

/** Phase Memory and Phase Legato of the wavetable oscillators, after the note started (classic wavetable synth manual p.43 and 44). Memory All Voices: the note starts with PHASE and RAND (nothing here). Contiguous: it
    continues with the phase the previous note has now. Per Voice: it starts with the same phase every time, the one captured from the previous note when this mode was entered (the first note after it, with no previous
    note, captures its own). Phase Legato (the oscillator's switch or the global voice.phase_legato, memory on All Voices): a note that starts while the key of the previous note is still held takes that note's phases instead of PHASE and RAND. Arrays: [oscillator][unison voice] or null. */
void SynthEngine::applyPhaseOptions (Voice& v, const uint32_t (*prev)[Voice::kPhaseCount], bool prevHeld) noexcept
{
    for (int o = 0; o < 4; ++o)
    {
        const OscIdx& oi = paramIndex().osc[o];
        const int mode = static_cast<int> (base[static_cast<size_t> (oi.phaseMemory)] + 0.5f);
        const bool wavetable = base[static_cast<size_t> (oi.type)] < 0.5f;
        if (mode != 2)
            memValid[o] = false;   // leaving Per Voice forgets the captured phases: entering it captures again
        if (!wavetable)
            continue;
        if (mode == 1 && prev != nullptr)
            v.setOscPhases (o, prev[o]);
        else if (mode == 2 && base[static_cast<size_t> (paramIndex().classicMatrixTransfer)] < 0.5f)
        {
            if (!memValid[o])
            {
                if (prev != nullptr)
                    std::copy (prev[o], prev[o] + Voice::kPhaseCount, memPhase[o]);
                else
                    v.oscPhases (o, memPhase[o]);
                memValid[o] = true;
            }
            v.setOscPhases (o, memPhase[o]);
        }
        else if (mode == 0 && prev != nullptr)
        {
            const auto& master = paramIndex().master;
            const bool phaseLegato = prevHeld && (base[oi.phaseLegato] >= 0.5f || base[master.voicePhaseLegato] >= 0.5f);
            // The imported mono oscillator keeps its phase and RAND draw until the previous voice falls silent.
            const bool classicMono = base[oi.uniLaw] >= 0.5f && base[master.polyphony] < 1.5f;
            if (phaseLegato || classicMono)
                v.setOscPhases (o, prev[o]);
        }
    }
}

void SynthEngine::noteOn (const Event& e) noexcept
{
    if (e.key < 0 || e.key > 127)
        return;
    const MasterIdx& mi = paramIndex().master;
    ++cntNoteOns;
    Pressed n;
    n.channel = std::clamp<int> (e.channel, 0, numChannels - 1);
    n.velocity = std::isnan (e.value) ? 0.0f : std::clamp (e.value, 0.0f, 1.0f);
    n.noteId = e.noteId;
    n.playedKey = e.key;
    const int scaleType = static_cast<int> (base[static_cast<size_t> (mi.scaleType)] + 0.5f);
    n.key = base[static_cast<size_t> (mi.scaleMode)] < 0.5f ? conformKey (e.key, static_cast<int> (base[static_cast<size_t> (mi.scaleKey)] + 0.5f), scaleType) : e.key;
    if (!(tunedNotes[n.key & 127] == tunedNotes[n.key & 127]))
        return; // the tuning does not map this key
    const int sameNote = static_cast<int> (base[static_cast<size_t> (mi.sameNote)] + 0.5f);
    {
        // a note on while no key and no pedal is down starts a new group: the mono LFOs restart
        bool anyDown = numPressed > 0;
        for (int c = 0; c < numChannels && !anyDown; ++c)
            anyDown = sustainDown[c];
        if (!anyDown)
            for (int l = 0; l < 10; ++l)
                monoCore[l].restart();
    }
    // a key switch of a multisample instrument selects the articulation of the zones that follow
    if (globals.content != nullptr)
        for (int o = 0; o < 4; ++o)
            if (globals.content->instrument[o] != nullptr && globals.content->instrument[o]->isKeySwitchKey (e.key))
            {
                switchKeyAtomic[o].store (e.key, std::memory_order_relaxed);
                switchKeySnap[o] = e.key;
            }

    // a key that is already held
    for (size_t i = 0; i < voices.size(); ++i)
    {
        auto& v = voices[i];
        if (v->isActive() && !v->isReleased() && !v->killing() && v->playedKey() == e.key && v->channel() == n.channel)
        {
            if (sameNote == 2) // Ignore
                return;
            if (sameNote == 0) // Steal: the old note fades out before the new one starts
            {
                sustainPendingMask &= ~(1ull << i);
                v->release (0.0f);
            }
        }
    }
    removePressed (e.key, n.channel);
    n.order = noteCounter;
    if (numPressed < 64)
        pressed[numPressed++] = n;
    else
    {
        for (int j = 0; j + 1 < 64; ++j)
            pressed[j] = pressed[j + 1];
        pressed[63] = n;
    }
    startNote (n, false, nullptr);
}

bool SynthEngine::clipActive() const noexcept
{
    const ClipIdx& c = paramIndex().clip;
    return base[static_cast<size_t> (c.on)] >= 0.5f && base[static_cast<size_t> (c.count)] >= 0.5f;
}

void SynthEngine::clipStop (int channel) noexcept
{
    for (int i = 0; i < numClipPlaying; ++i)
    {
        Event off;
        off.type = Event::NoteOff;
        off.channel = static_cast<int16_t> (channel);
        off.key = static_cast<int16_t> (clipPlaying[i]);
        noteOff (off);
    }
    numClipPlaying = 0;
}

/** The notes of the clip at the key of the event: the clip note plus the distance of the key from the root key, at the velocity of the clip note. */
void SynthEngine::clipStart (const Event& e) noexcept
{
    const ClipIdx& c = paramIndex().clip;
    clipStop (clipPlayChannel);
    clipPlayChannel = e.channel;
    const int count = std::clamp (static_cast<int> (base[static_cast<size_t> (c.count)] + 0.5f), 0, 16);
    const int shift = e.key - static_cast<int> (base[static_cast<size_t> (c.root)] + 0.5f);
    for (int i = 0; i < count; ++i)
    {
        Event on = e;
        on.key = static_cast<int16_t> (std::clamp (static_cast<int> (base[static_cast<size_t> (c.note[i])] + 0.5f) + shift, 0, 127));
        on.value = std::clamp (base[static_cast<size_t> (c.velocity[i])], 1.0f, 127.0f) / 127.0f;
        on.noteId = -1;
        noteOn (on);
        clipPlaying[numClipPlaying++] = on.key;
    }
}

double SynthEngine::clipGridNextSample() const noexcept
{
    const ClipIdx& c = paramIndex().clip;
    const double quantizeBeats = static_cast<double> (base[static_cast<size_t> (c.quantize)]);
    if (quantizeBeats <= 0.0)
        return seqSampleClock;
    // The source launches and releases a clip on the next point of its launch grid (default 1/16 note) of the host transport.
    const double sr = std::max (8000.0, globals.sampleRate);
    const double grid = std::max (1.0, quantizeBeats * (60.0 / std::max (20.0, globals.bpm)) * sr);
    const double phase = static_cast<double> (base[static_cast<size_t> (c.quantizePhase)]) * 0.001 * sr;
    return phase + std::ceil ((seqSampleClock - phase) / grid - 1e-6) * grid;
}

void SynthEngine::finishClipOff() noexcept
{
    clipStopPending = false;
    clipStop (clipPlayChannel);
    if (numClipHeld > 0 && clipActive())
        clipStart (clipHeld[numClipHeld - 1].on);
}

void SynthEngine::clipKeyOn (const Event& e) noexcept
{
    int out = 0;
    for (int i = 0; i < numClipHeld; ++i)
        if (! (clipHeld[i].on.key == e.key && clipHeld[i].on.channel == e.channel))
            clipHeld[out++] = clipHeld[i];
    numClipHeld = out;
    if (numClipHeld < 64)
        clipHeld[numClipHeld++].on = e;
    clipLaunchPending = false;
    clipStopPending = false;
    const double at = clipGridNextSample();
    if (at > seqSampleClock + 1e-6)
    {
        clipLaunchEvent = e;
        clipLaunchPending = true;
        clipLaunchSample = at;
        return;
    }
    clipStart (e);
}

void SynthEngine::clipKeyOff (const Event& e) noexcept
{
    const bool cancelled = clipLaunchPending && clipLaunchEvent.key == e.key && clipLaunchEvent.channel == e.channel;
    if (cancelled)
        clipLaunchPending = false;
    int found = -1;
    for (int i = 0; i < numClipHeld; ++i)
        if (clipHeld[i].on.key == e.key && clipHeld[i].on.channel == e.channel)
            found = i;
    if (found < 0)
    {
        if (! clipActive() && numClipHeld == 0)
            clipStop (clipPlayChannel);
        return;
    }
    const bool top = found == numClipHeld - 1;
    for (int i = found; i + 1 < numClipHeld; ++i)
        clipHeld[i] = clipHeld[i + 1];
    --numClipHeld;
    if (! top || cancelled)   // a cancelled launch never stopped the clip that was playing before it
        return;
    const double at = clipGridNextSample();
    if (at > seqSampleClock + 1e-6)
    {
        clipStopPending = true;
        clipStopSample = at;
        return;
    }
    finishClipOff();
}

uint32_t SynthEngine::nextSeqRng() noexcept
{
    uint32_t x = seqRngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    seqRngState = x != 0 ? x : 0x9E3779B9u;
    return seqRngState;
}

void SynthEngine::resetSequencers() noexcept
{
    clipLaunchPending = false;
    clipStopPending = false;
    numArpHeld = 0;
    arpOrderCounter = 0;
    arpChordLen = 0;
    arpLastIdx = -1;
    arpStepIdx = 0;
    arpPatBeat = 0.0;
    arpRunning = false;
    numExtHeld = 0;
    extStepIdx = 0;
    extPendDir = 1;
    extLastIdx = -1;
    extOffsetRunning = false;
    extStepRunning = false;
    seqSampleClock = 0.0;
    arpNextStepSample = 0.0;
    extNextStepSample = 0.0;
    seqRngState = 0x9E3779B9u;
    for (auto& a : arpActiveNotes) a = {};
    for (auto& a : extActiveNotes) a = {};
    for (auto& p : extPending) p = {};
}

bool SynthEngine::arpActive() const noexcept
{
    return globals.lfoContent != nullptr && globals.lfoContent->arp.enabled;
}

bool SynthEngine::extClipActive() const noexcept
{
    return globals.lfoContent != nullptr && globals.lfoContent->clip.enabled;
}

void SynthEngine::arpStopAll() noexcept
{
    for (auto& an : arpActiveNotes)
    {
        if (! an.active) continue;
        Event off;
        off.type = Event::NoteOff;
        off.channel = static_cast<int16_t> (an.channel);
        off.key = static_cast<int16_t> (an.key);
        off.noteId = an.noteId;
        noteOff (off);
        an.active = false;
    }
}

void SynthEngine::arpBuildOrder (bool resetRandOnce) noexcept
{
    const synth::CompiledArp& a = globals.lfoContent->arp;
    int baseKeys[64] = {};
    float baseVel[64] = {};
    const int nHeld = numArpHeld;
    for (int i = 0; i < nHeld; ++i)
    {
        baseKeys[i] = arpHeld[i].key;
        baseVel[i] = arpHeld[i].velocity;
    }
    if (a.mode != static_cast<int> (ContentArpMode::played))
    {
        for (int i = 0; i + 1 < nHeld; ++i)
            for (int j = i + 1; j < nHeld; ++j)
                if (baseKeys[j] < baseKeys[i])
                {
                    std::swap (baseKeys[i], baseKeys[j]);
                    std::swap (baseVel[i], baseVel[j]);
                }
    }
    arpChordLen = 0;
    const int shifts = (a.mode == static_cast<int> (ContentArpMode::pattern)) ? 0 : std::clamp (a.transposeRange, 0, 8);
    for (int s = 0; s <= shifts; ++s)
    {
        const int off = s * a.transposeShift + a.transpose;
        for (int i = 0; i < nHeld && arpChordLen < 256; ++i)
        {
            arpChordNotes[arpChordLen] = std::clamp (baseKeys[i] + off, 0, 127);
            arpChordVel[arpChordLen] = baseVel[i];
            ++arpChordLen;
        }
    }
    if (a.mode == static_cast<int> (ContentArpMode::down) && arpChordLen > 1)
    {
        std::reverse (arpChordNotes, arpChordNotes + arpChordLen);
        std::reverse (arpChordVel, arpChordVel + arpChordLen);
    }
    if (resetRandOnce || arpChordLen <= 1)
    {
        for (int i = 0; i < arpChordLen; ++i) arpPerm[i] = i;
        if (arpChordLen > 1 && (a.mode == static_cast<int> (ContentArpMode::randOnce) || a.mode == static_cast<int> (ContentArpMode::randDrift)))
        {
            for (int i = arpChordLen - 1; i > 0; --i)
            {
                const int j = static_cast<int> (nextSeqRng() % static_cast<uint32_t> (i + 1));
                std::swap (arpPerm[i], arpPerm[j]);
            }
        }
    }
}

void SynthEngine::arpTriggerStep() noexcept
{
    if (! arpActive() || numArpHeld <= 0 || arpChordLen <= 0) return;
    const synth::CompiledArp& a = globals.lfoContent->arp;
    const double sr = std::max (8000.0, globals.sampleRate);
    const double bpm = std::max (20.0, globals.bpm);
    const double stepSamples = std::max (16.0, a.beatSync ? (a.stepBeats * (60.0 / bpm) * sr) : (sr / std::max (0.1, a.freeHz)));
    const double gateSamples = std::max (8.0, stepSamples * (static_cast<double> (a.gatePercent) * 0.01));

    const auto emitNote = [&] (int key, float vel, double durSamples, int channel)
    {
        if (a.chancePercent < 100.0f)
        {
            const float r = static_cast<float> (nextSeqRng() & 0xFFFFFFu) * (100.0f / 16777216.0f);
            if (r >= a.chancePercent) return;
        }
        const int clampedKey = std::clamp (key, 0, 127);
        for (auto& slot : arpActiveNotes)
        {
            if (! slot.active)
            {
                Event on;
                on.type = Event::NoteOn;
                on.channel = static_cast<int16_t> (channel);
                on.key = static_cast<int16_t> (clampedKey);
                on.value = std::clamp (vel, 1.0f / 127.0f, 1.0f);
                on.noteId = extNextNoteId++;
                noteOn (on);
                slot = { clampedKey, channel, clampedKey, on.noteId, seqSampleClock + durSamples, true, true };
                break;
            }
        }
    };

    if (a.mode == static_cast<int> (ContentArpMode::pattern) && ! a.pattern.empty())
    {
        const double curBeat = arpPatBeat;
        bool hasRegularAtBeat = false;
        for (const auto& pn : a.pattern)
            if (pn.beat >= curBeat - 1e-4 && pn.beat < curBeat + a.stepBeats - 1e-4 && pn.note != -26)
                hasRegularAtBeat = true;
        for (const auto& pn : a.pattern)
        {
            if (pn.beat < curBeat - 1e-4 || pn.beat >= curBeat + a.stepBeats - 1e-4)
                continue;
            if (pn.note == -26 && hasRegularAtBeat && ! a.stepChord)
                continue;
            const double lenScale = std::max (1.0, static_cast<double> (pn.length) / std::max (1e-4, a.stepBeats));
            const double dur = gateSamples * lenScale;
            if (a.stepChord || pn.note == -26)
            {
                const int semi = (pn.note == -26 ? 0 : pn.note) + a.transpose;
                for (int i = 0; i < arpChordLen; ++i)
                    emitNote (arpChordNotes[i] + semi, pn.velocity, dur, arpHeld[0].channel);
            }
            else if (pn.note < 0)
            {
                if (a.wrapPhantom)
                    emitNote (a.wrapPhantomNote + a.transpose, pn.velocity, dur, arpHeld[0].channel);
            }
            else
            {
                const int N = arpChordLen;
                const int idx = pn.note % N;
                const int wraps = pn.note / N;
                const int shift = a.wrapRange > 0 ? wraps * a.wrapTranspose : (wraps > 0 ? wraps * a.wrapTranspose : 0);
                emitNote (arpChordNotes[idx] + shift + a.transpose, pn.velocity, dur, arpHeld[0].channel);
            }
        }
        arpPatBeat += a.stepBeats;
        if (arpPatBeat + 1e-4 >= std::max (a.stepBeats, a.regionEndBeats))
            arpPatBeat = 0.0;
        ++arpStepIdx;
        return;
    }

    int idx = 0;
    const int M = arpChordLen;
    if (a.mode == static_cast<int> (ContentArpMode::upDown))
    {
        const int period = std::max (1, 2 * M - 2);
        const int pos = arpStepIdx % period;
        idx = pos < M ? pos : (2 * M - 2 - pos);
    }
    else if (a.mode == static_cast<int> (ContentArpMode::randNoDup))
    {
        if (M <= 1) idx = 0;
        else if (arpLastIdx < 0 || arpLastIdx >= M) idx = static_cast<int> (nextSeqRng() % static_cast<uint32_t> (M));
        else idx = (arpLastIdx + 1 + static_cast<int> (nextSeqRng() % static_cast<uint32_t> (M - 1))) % M;
        arpLastIdx = idx;
    }
    else if (a.mode == static_cast<int> (ContentArpMode::randOnce))
    {
        idx = arpPerm[arpStepIdx % M];
    }
    else if (a.mode == static_cast<int> (ContentArpMode::randDrift))
    {
        if (M > 1 && arpStepIdx > 0 && (arpStepIdx % M) == 0)
        {
            const int s = static_cast<int> (nextSeqRng() % static_cast<uint32_t> (M - 1));
            std::swap (arpPerm[s], arpPerm[s + 1]);
        }
        idx = arpPerm[arpStepIdx % M];
    }
    else
    {
        idx = arpStepIdx % M;
    }
    emitNote (arpChordNotes[idx], arpChordVel[idx], gateSamples, arpHeld[0].channel);
    ++arpStepIdx;
}

void SynthEngine::arpKeyOn (const Event& e) noexcept
{
    const synth::CompiledArp& a = globals.lfoContent->arp;
    if (e.key < a.keyZoneMin || e.key > a.keyZoneMax)
    {
        noteOn (e);
        return;
    }
    int out = 0;
    for (int i = 0; i < numArpHeld; ++i)
        if (! (arpHeld[i].key == e.key && arpHeld[i].channel == e.channel))
            arpHeld[out++] = arpHeld[i];
    numArpHeld = out;
    if (numArpHeld < 64)
        arpHeld[numArpHeld++] = { e.key, e.channel, e.value, ++arpOrderCounter };
    const bool firstKey = (numArpHeld == 1 && ! arpRunning);
    const bool atZero = (! arpRunning || arpStepIdx == 0);
    arpBuildOrder (atZero);
    if (firstKey)
    {
        arpStepIdx = 0;
        arpLastIdx = -1;
        arpPatBeat = 0.0;
        arpRunning = true;
        arpNextStepSample = seqSampleClock;
    }
}

void SynthEngine::arpKeyOff (const Event& e) noexcept
{
    const synth::CompiledArp* a = globals.lfoContent != nullptr ? &globals.lfoContent->arp : nullptr;
    if (a != nullptr && a->enabled && (e.key < a->keyZoneMin || e.key > a->keyZoneMax))
    {
        noteOff (e);
        return;
    }
    int found = -1;
    for (int i = 0; i < numArpHeld; ++i)
        if (arpHeld[i].key == e.key && arpHeld[i].channel == e.channel)
            found = i;
    if (found < 0)
    {
        noteOff (e);
        return;
    }
    for (int i = found; i + 1 < numArpHeld; ++i)
        arpHeld[i] = arpHeld[i + 1];
    --numArpHeld;
    if (numArpHeld == 0)
    {
        arpRunning = false;
        arpChordLen = 0;
        arpStopAll();
    }
    else if (a != nullptr && a->enabled)
    {
        arpBuildOrder (false);
    }
}

void SynthEngine::extClipStopAll (int filterKey, int filterChannel) noexcept
{
    const bool offsetOwner = extOffsetRunning && (filterKey < 0 || (extOffsetOwner.key == filterKey && extOffsetOwner.channel == filterChannel));
    if (offsetOwner) extOffsetRunning = false;
    for (auto& an : extActiveNotes)
    {
        if (! an.active) continue;
        if (filterKey >= 0 && (an.sourceKey != filterKey || an.channel != filterChannel)) continue;
        if (! an.gated && filterKey >= 0) continue; // OneShot plays out note durations on key release
        Event off;
        off.type = Event::NoteOff;
        off.channel = static_cast<int16_t> (an.channel);
        off.key = static_cast<int16_t> (an.key);
        off.noteId = an.noteId;
        noteOff (off);
        an.active = false;
    }
    for (auto& pn : extPending)
        if (pn.active && (filterKey < 0 || ((pn.gated || offsetOwner) && pn.sourceKey == filterKey && pn.channel == filterChannel)))
            pn.active = false;
}

/** One window (one loop length) of the Offset span mode clip, starting at `windowStartSample`: every clip note at its beat minus the start offset, wrapped into the loop. */
void SynthEngine::extOffsetSchedule (double windowStartSample) noexcept
{
    const synth::CompiledClip& cl = globals.lfoContent->clip;
    const double sr = std::max (8000.0, globals.sampleRate);
    const double secPerBeat = 60.0 / std::max (20.0, globals.bpm);
    const double loop = std::max (0.25, cl.regionEndBeats);
    for (const auto& cn : cl.notes)
    {
        if (static_cast<double> (cn.beat) >= loop - 1.0e-6) continue; // a note at or beyond the region end is outside the loop
        double t = std::fmod (static_cast<double> (cn.beat) - extOffsetBeats, loop);
        if (t < 0.0) t += loop;
        const double onSample = windowStartSample + t * secPerBeat * sr;
        const double dur = std::max (16.0, static_cast<double> (cn.length) * secPerBeat * sr);
        for (auto& pn : extPending)
        {
            if (! pn.active)
            {
                pn = { std::clamp (cn.note, 0, 127), extOffsetOwner.channel, extOffsetOwner.key, cn.velocity, onSample, dur, false, true };
                break;
            }
        }
    }
    extOffsetNextWindow = windowStartSample + loop * secPerBeat * sr;
}

void SynthEngine::extClipTriggerForKey (const Event& e) noexcept
{
    if (! extClipActive()) return;
    const synth::CompiledClip& cl = globals.lfoContent->clip;
    if (cl.notes.empty()) return;
    const double sr = std::max (8000.0, globals.sampleRate);
    const double bpm = std::max (20.0, globals.bpm);
    const double secPerBeat = 60.0 / bpm;
    const int shift = (e.key - cl.root) + cl.transpose;
    const double launch = clipGridNextSample(); // the source launches a clip on the next point of its launch grid
    const bool poly = (cl.spanMode == static_cast<int> (ContentClipSpan::poly));
    const bool isOffset = (cl.spanMode == static_cast<int> (ContentClipSpan::offset));
    const bool stepped = (cl.playbackMode == static_cast<int> (ContentClipPlayback::pendulum)
                       || cl.playbackMode == static_cast<int> (ContentClipPlayback::random)
                       || cl.playbackMode == static_cast<int> (ContentClipPlayback::loop));
    if (! poly && ! isOffset && cl.noteGate)
        extClipStopAll();

    const auto startClipNote = [&] (const ContentClipNote& cn, int pitchOverride, double durSamples)
    {
        const int key = std::clamp (pitchOverride, 0, 127);
        for (auto& slot : extActiveNotes)
        {
            if (! slot.active)
            {
                Event on;
                on.type = Event::NoteOn;
                on.channel = e.channel;
                on.key = static_cast<int16_t> (key);
                on.value = std::clamp (cn.velocity, 1.0f / 127.0f, 1.0f);
                on.noteId = extNextNoteId++;
                noteOn (on);
                slot = { key, e.channel, e.key, on.noteId, seqSampleClock + durSamples, cl.noteGate, true };
                break;
            }
        }
    };

    if (stepped)
    {
        extStepOwner = e;
        extStepIdx = 0;
        extPendDir = 1;
        extLastIdx = -1;
        extStepRunning = true;
        const double stepSamples = std::max (16.0, cl.beatSync ? (cl.stepBeats * secPerBeat * sr) : (sr / std::max (0.1, cl.freeHz)));
        const ContentClipNote& cn = cl.notes[0];
        startClipNote (cn, cn.note + shift, std::max (16.0, stepSamples * 0.9));
        extNextStepSample = seqSampleClock + stepSamples;
        return;
    }

    if (isOffset)
    {
        // The clip loops (region end) from the start offset of the key: a quarter beat per key above the offset root, wrapped into the loop; the clip notes sound at their own pitch (m-565)
        extOffsetOwner = e;
        extOffsetBeats = static_cast<double> (e.key - 36) * 0.25;
        extOffsetRunning = true;
        extOffsetSchedule (launch);
        return;
    }

    // Static or OneShot (Mono or Poly): schedule all notes by beat offset
    for (const auto& cn : cl.notes)
    {
        const double onOff = (launch - seqSampleClock) + static_cast<double> (cn.beat) * secPerBeat * sr;
        const double dur = std::max (16.0, static_cast<double> (cn.length) * secPerBeat * sr);
        if (onOff <= 1.0)
        {
            startClipNote (cn, cn.note + shift, dur);
        }
        else
        {
            for (auto& pn : extPending)
            {
                if (! pn.active)
                {
                    pn = { std::clamp (cn.note + shift, 0, 127), e.channel, e.key, cn.velocity, seqSampleClock + onOff, dur, cl.noteGate, true };
                    break;
                }
            }
        }
    }
}

void SynthEngine::extClipKeyOn (const Event& e) noexcept
{
    int out = 0;
    for (int i = 0; i < numExtHeld; ++i)
        if (! (extHeld[i].key == e.key && extHeld[i].channel == e.channel))
            extHeld[out++] = extHeld[i];
    numExtHeld = out;
    if (numExtHeld < 64)
        extHeld[numExtHeld++] = { e.key, e.channel, e.value, ++arpOrderCounter };
    extClipTriggerForKey (e);
}

void SynthEngine::extClipKeyOff (const Event& e) noexcept
{
    int found = -1;
    for (int i = 0; i < numExtHeld; ++i)
        if (extHeld[i].key == e.key && extHeld[i].channel == e.channel)
            found = i;
    if (found < 0)
    {
        if (! extClipActive() && numExtHeld == 0)
            extClipStopAll();
        return;
    }
    const bool top = found == numExtHeld - 1;
    for (int i = found; i + 1 < numExtHeld; ++i)
        extHeld[i] = extHeld[i + 1];
    --numExtHeld;
    const synth::CompiledClip* cl = globals.lfoContent != nullptr ? &globals.lfoContent->clip : nullptr;
    const bool poly = cl != nullptr && cl->spanMode == static_cast<int> (ContentClipSpan::poly);
    if (poly)
    {
        extClipStopAll (e.key, e.channel);
        return;
    }
    if (! top) return;
    extStepRunning = false;
    extClipStopAll (e.key, e.channel);
    if (numExtHeld > 0 && extClipActive())
    {
        Event back;
        back.type = Event::NoteOn;
        back.key = static_cast<int16_t> (extHeld[numExtHeld - 1].key);
        back.channel = static_cast<int16_t> (extHeld[numExtHeld - 1].channel);
        back.value = extHeld[numExtHeld - 1].velocity;
        extClipTriggerForKey (back);
    }
}

int SynthEngine::nextSequencerFrames (int pos, int maxFrames) const noexcept
{
    double minSample = 1e30;
    if (clipLaunchPending && clipLaunchSample > seqSampleClock)
        minSample = std::min (minSample, clipLaunchSample);
    if (clipStopPending && clipStopSample > seqSampleClock)
        minSample = std::min (minSample, clipStopSample);
    if (arpRunning && numArpHeld > 0 && arpNextStepSample > seqSampleClock)
        minSample = std::min (minSample, arpNextStepSample);
    for (const auto& an : arpActiveNotes)
        if (an.active && an.gated && an.offSample > seqSampleClock)
            minSample = std::min (minSample, an.offSample);
    if (extStepRunning && numExtHeld > 0 && extNextStepSample > seqSampleClock)
        minSample = std::min (minSample, extNextStepSample);
    for (const auto& an : extActiveNotes)
        if (an.active && (! an.gated || extStepRunning) && an.offSample > seqSampleClock)
            minSample = std::min (minSample, an.offSample);
    for (const auto& pn : extPending)
        if (pn.active && pn.onSample > seqSampleClock)
            minSample = std::min (minSample, pn.onSample);
    if (extOffsetRunning && extOffsetNextWindow > seqSampleClock)
        minSample = std::min (minSample, extOffsetNextWindow);
    if (minSample >= 1e29)
        return maxFrames;
    const int delta = std::max (1, static_cast<int> (std::ceil (minSample - seqSampleClock)));
    return std::min (maxFrames, pos + delta);
}

void SynthEngine::advanceSequencers (int frames) noexcept
{
    seqSampleClock += static_cast<double> (frames);
    if (clipStopPending && clipStopSample <= seqSampleClock + 1e-6)
        finishClipOff();
    if (clipLaunchPending && clipLaunchSample <= seqSampleClock + 1e-6)
    {
        clipLaunchPending = false;
        clipStart (clipLaunchEvent);
    }
    for (auto& an : arpActiveNotes)
    {
        if (an.active && an.gated && an.offSample <= seqSampleClock + 1e-6)
        {
            Event off;
            off.type = Event::NoteOff;
            off.channel = static_cast<int16_t> (an.channel);
            off.key = static_cast<int16_t> (an.key);
            off.noteId = an.noteId;
            noteOff (off);
            an.active = false;
        }
    }
    if (arpRunning && numArpHeld > 0 && arpActive())
    {
        const synth::CompiledArp& a = globals.lfoContent->arp;
        const double sr = std::max (8000.0, globals.sampleRate);
        const double bpm = std::max (20.0, globals.bpm);
        const double stepSamples = std::max (16.0, a.beatSync ? (a.stepBeats * (60.0 / bpm) * sr) : (sr / std::max (0.1, a.freeHz)));
        int guard = 0;
        while (arpRunning && numArpHeld > 0 && arpNextStepSample <= seqSampleClock + 1e-6 && guard++ < 16)
        {
            arpTriggerStep();
            arpNextStepSample += stepSamples;
        }
    }
    for (auto& an : extActiveNotes)
    {
        if (an.active && (! an.gated || extStepRunning) && an.offSample <= seqSampleClock + 1e-6)
        {
            Event off;
            off.type = Event::NoteOff;
            off.channel = static_cast<int16_t> (an.channel);
            off.key = static_cast<int16_t> (an.key);
            off.noteId = an.noteId;
            noteOff (off);
            an.active = false;
        }
    }
    if (extOffsetRunning && numExtHeld > 0 && extClipActive() && extOffsetNextWindow <= seqSampleClock + 1e-6)
        extOffsetSchedule (extOffsetNextWindow);
    for (auto& pn : extPending)
    {
        if (pn.active && pn.onSample <= seqSampleClock + 1e-6)
        {
            pn.active = false;
            for (auto& slot : extActiveNotes)
            {
                if (! slot.active)
                {
                    Event on;
                    on.type = Event::NoteOn;
                    on.channel = static_cast<int16_t> (pn.channel);
                    on.key = static_cast<int16_t> (pn.note);
                    on.value = std::clamp (pn.velocity, 1.0f / 127.0f, 1.0f);
                    on.noteId = extNextNoteId++;
                    noteOn (on);
                    slot = { pn.note, pn.channel, pn.sourceKey, on.noteId, seqSampleClock + pn.durSamples, pn.gated, true };
                    break;
                }
            }
        }
    }
    if (extStepRunning && numExtHeld > 0 && extClipActive())
    {
        const synth::CompiledClip& cl = globals.lfoContent->clip;
        if (! cl.notes.empty())
        {
            const double sr = std::max (8000.0, globals.sampleRate);
            const double bpm = std::max (20.0, globals.bpm);
            const double stepSamples = std::max (16.0, cl.beatSync ? (cl.stepBeats * (60.0 / bpm) * sr) : (sr / std::max (0.1, cl.freeHz)));
            const int N = static_cast<int> (cl.notes.size());
            int guard = 0;
            while (extStepRunning && numExtHeld > 0 && extNextStepSample <= seqSampleClock + 1e-6 && guard++ < 16)
            {
                if (cl.playbackMode == static_cast<int> (ContentClipPlayback::pendulum) && N > 1)
                {
                    if (extStepIdx == N - 1 && extPendDir > 0) extPendDir = -1;
                    else if (extStepIdx == 0 && extPendDir < 0) extPendDir = 1;
                    else extStepIdx += extPendDir;
                }
                else if (cl.playbackMode == static_cast<int> (ContentClipPlayback::random))
                {
                    extStepIdx = N <= 1 ? 0 : static_cast<int> (nextSeqRng() % static_cast<uint32_t> (N));
                }
                else
                {
                    extStepIdx = (extStepIdx + 1) % N;
                }
                const ContentClipNote& cn = cl.notes[static_cast<size_t> (extStepIdx)];
                const int key = std::clamp (cn.note + (extStepOwner.key - cl.root) + cl.transpose, 0, 127);
                for (auto& slot : extActiveNotes)
                {
                    if (! slot.active)
                    {
                        Event on;
                        on.type = Event::NoteOn;
                        on.channel = extStepOwner.channel;
                        on.key = static_cast<int16_t> (key);
                        on.value = std::clamp (cn.velocity, 1.0f / 127.0f, 1.0f);
                        on.noteId = extNextNoteId++;
                        noteOn (on);
                        slot = { key, extStepOwner.channel, extStepOwner.key, on.noteId, seqSampleClock + stepSamples * 0.9, cl.noteGate, true };
                        break;
                    }
                }
                extNextStepSample += stepSamples;
            }
        }
    }
}

void SynthEngine::noteOff (const Event& e) noexcept
{
    const int channel = std::clamp<int> (e.channel, 0, numChannels - 1);
    ++cntNoteOffs;
    bool matched = false;
    removePressed (e.key, channel);
    const float relVel = std::isnan (e.value) ? 0.0f : std::clamp (e.value, 0.0f, 1.0f);
    bool recalled = false;
    // imported mode with the same-note limit off (Stack): a note off ends every voice of the key, however many were stacked (m-554)
    const bool releaseAllOfKey = base[static_cast<size_t> (paramIndex().classicMatrixTransfer)] >= 0.5f
                                 && static_cast<int> (base[static_cast<size_t> (paramIndex().master.sameNote)] + 0.5f) == 1;
    for (size_t i = 0; i < voices.size(); ++i)
    {
        Voice& v = *voices[i];
        if (!v.isActive() || v.isReleased() || v.killing() || v.playedKey() != e.key || v.channel() != channel)
            continue;
        if (!releaseAllOfKey && e.noteId >= 0 && v.noteId() >= 0 && v.noteId() != e.noteId)
            continue;
        matched = true;
        if (sustainDown[channel])
        {
            sustainPendingMask |= (uint64_t (1) << i);
            continue;
        }
        // all voices were busy and a pressed note has none: the releasing voice plays it
        if (!recalled && numPressed >= polyphonyLimit())
        {
            const MasterIdx& mi = paramIndex().master;
            const int priority = static_cast<int> (base[static_cast<size_t> (mi.stealPriority)] + 0.5f);
            int pick = -1;
            for (int k = 0; k < numPressed; ++k)
            {
                if (hasVoice (pressed[k]))
                    continue;
                if (pick < 0)
                    pick = k;
                else if (priority == 0 ? pressed[k].order > pressed[pick].order
                         : priority == 2 ? pressed[k].key > pressed[pick].key
                         : priority == 3 ? pressed[k].key < pressed[pick].key
                         : false)
                    pick = k;
            }
            if (pick >= 0)
            {
                Pressed n = pressed[pick];
                n.velocity = v.velocity();
                const bool killRecall = base[static_cast<size_t> (mi.voiceOverride)] < 0.5f && base[static_cast<size_t> (mi.legato)] < 0.5f;
                if (killRecall)
                {
                    // Kill mode: kill the released voice BEFORE allocateVoice() so it neither double-kills v nor steals another held voice.
                    lastNoteSemis = v.currentSemitones();
                    haveLastNote = true;
                    killOverflowVoice (v);
                    startNote (n, true, nullptr);
                }
                else
                    startNote (n, true, &v);
                recalled = true;
                continue;
            }
        }
        v.release (relVel);
    }
    if (!matched)
        ++cntUnmatched;
}

void SynthEngine::setSustain (int channel, bool down) noexcept
{
    const int first = channel < 0 ? 0 : channel;
    const int last = channel < 0 ? numChannels - 1 : channel;
    for (int c = first; c <= last; ++c)
        sustainDown[c] = down;
    if (down)
        return;
    uint64_t pending = sustainPendingMask;
    while (pending != 0)
    {
        const int i = __builtin_ctzll (pending);
        pending &= pending - 1;
        if (channel < 0 || voices[static_cast<size_t> (i)]->channel() == channel)
        {
            sustainPendingMask &= ~(uint64_t (1) << i);
            voices[static_cast<size_t> (i)]->release (0.0f);
        }
    }
}

/** The MPE axes: axis 0 = X (pan), 1 = Y (slide), 2 = Z (pressure); value 0 .. 1. */
void SynthEngine::applyAxes (int channel, int axis, float value) noexcept
{
    const MasterIdx& mi = paramIndex().master;
    if (base[static_cast<size_t> (mi.mpeOn)] < 0.5f)
        return;
    const int mode = static_cast<int> (base[static_cast<size_t> (mi.mpeXyz)] + 0.5f);
    const bool bipolarY = base[static_cast<size_t> (mi.mpeYBipolar)] >= 0.5f;
    const float y = bipolarY ? std::fabs (2.0f * value - 1.0f) : value;
    if (mode != 0)
    {
        int macro = -1;
        if (mode == 1)
            macro = axis; // X, Y, Z -> macro 1, 2, 3
        else if (axis >= 1)
            macro = axis - 1; // Y, Z -> macro 1, 2
        if (macro >= 0)
        {
            macroOverride[macro] = axis == 1 ? y : value;
            macroOverridden[macro] = true;
        }
    }
    if (axis == 1 && base[static_cast<size_t> (mi.mpeYModwheel)] >= 0.5f)
        modWheel[channel] = y;
}

void SynthEngine::handleEvent (const Event& e) noexcept
{
    const MasterIdx& mi = paramIndex().master;
    const bool mpe = base[static_cast<size_t> (mi.mpeOn)] >= 0.5f;
    switch (e.type)
    {
        case Event::NoteOn:
            if (arpActive())
                arpKeyOn (e);
            else if (extClipActive())
                extClipKeyOn (e);
            else if (clipActive())
                clipKeyOn (e);
            else
                noteOn (e);
            break;
        case Event::NoteOff:
            if (arpActive() || numArpHeld > 0)
                arpKeyOff (e);
            else if (extClipActive() || numExtHeld > 0)
                extClipKeyOff (e);
            else if (clipActive() || numClipHeld > 0 || numClipPlaying > 0)
                clipKeyOff (e);
            else
                noteOff (e);
            break;
        case Event::PitchBend:
        {
            const int channel = std::clamp<int> (e.channel, 0, numChannels - 1);
            const float v = std::isnan (e.value) ? 0.0f : std::clamp (e.value, -1.0f, 1.0f);
            const float up = mpe && channel > 0 ? base[static_cast<size_t> (mi.mpeBendRange)] : base[static_cast<size_t> (mi.bendRange)];
            const float down = mpe && channel > 0 ? up : (base[static_cast<size_t> (mi.bendDownLink)] >= 0.5f ? up : base[static_cast<size_t> (mi.bendDownRange)]);
            bendSemis[channel] = v * (v >= 0.0f ? up : down);
            if (mpe && channel > 0 && base[static_cast<size_t> (mi.mpeBendToX)] >= 0.5f)
            {
                for (auto& vc : voices)
                    if (vc->isActive() && vc->channel() == channel)
                        vc->setExpressionXRaw (v);
                applyAxes (channel, 0, 0.5f + 0.5f * v);
            }
            break;
        }
        case Event::AllNotesOff:
            for (size_t i = 0; i < voices.size(); ++i)
                if (e.channel < 0 || voices[i]->channel() == e.channel)
                {
                    if (e.value >= 0.5f && voices[i]->isActive() && !voices[i]->killing())
                    {
                        // All Sound Off (CC 120, the shell's stop and mains off): the voices stop at once with the short ramp, not through their release stages
                        if ((economyMask.load (std::memory_order_relaxed) & kEconomyControl) != 0)
                            ghostKill (*voices[i]);
                        else
                            voices[i]->startKill();
                    }
                    else if (voices[i]->isActive())
                        voices[i]->release (0.0f);
                    sustainPendingMask &= ~(1ull << i);
                }
            if (e.channel < 0)
            {
                if (e.value >= 0.5f)
                    std::fill (std::begin (sustainDown), std::end (sustainDown), false);
                sustainPendingMask = 0;
                numPressed = 0;
                numClipHeld = numClipPlaying = 0;
                resetSequencers();
            }
            else
            {
                const int ch = std::clamp<int> (e.channel, 0, numChannels - 1);
                if (e.value >= 0.5f)
                    sustainDown[ch] = false;
                int out = 0;
                for (int k = 0; k < numPressed; ++k)
                    if (pressed[k].channel != ch)
                        pressed[out++] = pressed[k];
                numPressed = out;
            }
            break;
        case Event::SustainPedal:
            setSustain (e.channel < 0 ? -1 : std::clamp<int> (e.channel, 0, numChannels - 1), e.value >= 0.5f);
            break;
        case Event::NoteExpression:
            if (std::isfinite (e.value))
            {
                const int channel = std::clamp<int> (e.channel, 0, numChannels - 1);
                for (auto& v : voices)
                    if (v->isActive() && v->channel() == channel && (e.key < 0 || v->playedKey() == e.key))
                        switch (e.expression)
                        {
                            case Event::Tuning: v->setTuningExpression (std::clamp (e.value, -96.0f, 96.0f)); break;
                            case Event::Pressure: v->setPressure (clamp01 (e.value)); break;
                            case Event::Brightness: v->setSlide (clamp01 (e.value)); break;
                            case Event::Pan: v->setExpressionX (std::clamp (e.value * 2.0f - 1.0f, -1.0f, 1.0f)); break;
                        }
                if (e.expression == Event::Pan)
                    applyAxes (channel, 0, clamp01 (e.value));
                else if (e.expression == Event::Brightness)
                    applyAxes (channel, 1, clamp01 (e.value));
                else if (e.expression == Event::Pressure)
                    applyAxes (channel, 2, clamp01 (e.value));
            }
            break;
        case Event::ModWheel:
        {
            const int channel = std::clamp<int> (e.channel, 0, numChannels - 1);
            cc1ModWheel[channel] = modWheel[channel] = std::isfinite (e.value) ? clamp01 (e.value) : 0.0f;
            break;
        }
        case Event::Aftertouch:
        {
            const int channel = std::clamp<int> (e.channel, 0, numChannels - 1);
            aftertouch[channel] = std::isfinite (e.value) ? clamp01 (e.value) : 0.0f;
            if (mpe && channel > 0) // the pressure of a member channel is the Z axis; the pad pressure layer reacts strictly to poly aftertouch (0xA0)
            {
                applyAxes (channel, 2, aftertouch[channel]);
            }
            break;
        }
    }
}

/** Imported mode: the rate of a free running LFO moves with the slots that modulate it (the source clock is global: every voice reads it), by the fourth-root dial law of
    lfoRateHzClassic. A slot reads the sources that have a value without a voice (macros, wheels, aftertouch, the last velocity and note, fixed); the voice sources a slot on
    the rate would read are not available to a clock that no voice owns. Native presets (no classic transfer) and presets without such a slot keep lfoRateMod at 0. */
void SynthEngine::updateFreeRunRateMod() noexcept
{
    const ParamIndex& pi = paramIndex();
    bool any = false;
    if (base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f && matrix.size() > 0)
        for (int l = 0; l < 10 && !any; ++l)
            any = pi.lfo[l].rate >= 0 && matrix.targets (pi.lfo[l].rate);
    if (!any)
    {
        for (float& m : lfoRateMod)
            m = 0.0f;
        return;
    }
    for (int i = 0; i < pnumTouched; ++i)
        pdelta[static_cast<size_t> (ptouched[static_cast<size_t> (i)])] = 0.0f;
    pnumTouched = 0;
    float psrc[kNumSourceIds] = {};
    float mw = 0.0f, at = 0.0f;
    for (int c = 0; c < numChannels; ++c)
    {
        mw = std::max (mw, modWheel[c]);
        at = std::max (at, aftertouch[c]);
    }
    for (int m = 0; m < 8; ++m)
        psrc[srcMacro (m)] = globals.macro[m];
    psrc[kSrcVelocity] = modVelocity();
    psrc[kSrcNote] = lastNoteSemis * (1.0f / 127.0f);
    psrc[kSrcAftertouch] = at;
    psrc[kSrcModWheel] = mw;
    psrc[kSrcFixed] = 1.0f;
    uint64_t mask = (uint64_t (1) << kSrcVelocity) | (uint64_t (1) << kSrcNote) | (uint64_t (1) << kSrcAftertouch) | (uint64_t (1) << kSrcModWheel) | (uint64_t (1) << kSrcFixed);
    for (int m = 0; m < 8; ++m)
        mask |= uint64_t (1) << srcMacro (m);
    EvalContext pc;
    pc.src = psrc;
    pc.global = false;
    pc.delta = pdelta.data();
    pc.touched = ptouched.data();
    pc.numTouched = &pnumTouched;
    pc.maxTouched = kNumModSlots;
    pc.dt = static_cast<float> (kControlPeriod / sampleRate);
    pc.bpm = globals.bpm;
    pc.sourceMask = mask;
    pc.reference = globals.referenceControl;
    matrix.evaluate (pc);
    for (int l = 0; l < 10; ++l)
    {
        const int r = pi.lfo[l].rate;
        const float width = r >= 0 ? destLawOf (static_cast<size_t> (r)).width : 0.0f;
        lfoRateMod[l] = (r >= 0 && width > 0.0f) ? pdelta[static_cast<size_t> (r)] / width : 0.0f;
    }
}

void SynthEngine::advanceFreeRunLfos (int frames) noexcept
{
    const ParamIndex& pi = paramIndex();
    const float seconds = static_cast<float> (frames / sampleRate);
    const float voiceLfoScale = base[static_cast<size_t> (pi.vctl.scaleLfo)] * 0.01f;
    const float voiceLfoFactor = base[static_cast<size_t> (pi.vctl.scaleLfoMode)] >= 0.5f ? voiceLfoScale : 1.0f / std::max (voiceLfoScale, 0.01f);
    for (int l = 0; l < 10; ++l)
    {
        const LfoIdx& li = pi.lfo[l];
        const int sync = static_cast<int> (base[static_cast<size_t> (li.sync)] + 0.5f);
        const float rate = voiceLfoFactor * lfoRateHzClassic (sync, base[static_cast<size_t> (li.rate)], static_cast<int> (base[static_cast<size_t> (li.division)] + 0.5f), base[static_cast<size_t> (li.rate)], lfoRateMod[l], globals.bpm, 440.0f, lastNoteSemis,
                                                       base[static_cast<size_t> (li.keyTranspose)], base[static_cast<size_t> (li.keyTune)]);
        lfoPhase[l] += rate * seconds;
        lfoPhase[l] -= ffloor (lfoPhase[l]);
    }
}

void SynthEngine::controlTick() noexcept
{
    const double dt = kControlPeriod / sampleRate;
    const float fdt = static_cast<float> (dt);
    const ParamIndex& pi = paramIndex();
    globals.songBeats += globals.playing ? dt * globals.bpm / 60.0 : 0.0;
    globals.songSeconds = globals.songBeats * 60.0 / std::max (globals.bpm, 1.0);
    // global LFO phases (free running; the voices read them for the free-run LFOs) and the shared instance of the mono LFOs
    // Voice scaling belongs to the owning shared clock, once; local/host
    // clocks apply the same factor in Voice::lfoValue.
    const float voiceLfoScale = base[static_cast<size_t> (pi.vctl.scaleLfo)] * 0.01f;
    const float voiceLfoFactor = base[static_cast<size_t> (pi.vctl.scaleLfoMode)] >= 0.5f
                                  ? voiceLfoScale : 1.0f / std::max (voiceLfoScale, 0.01f);
    bool anyDown = numPressed > 0;
    for (int c = 0; c < numChannels && !anyDown; ++c)
        anyDown = sustainDown[c];
    updateFreeRunRateMod();
    for (int l = 0; l < 10; ++l)
    {
        const LfoIdx& li = pi.lfo[l];
        const int sync = static_cast<int> (base[static_cast<size_t> (li.sync)] + 0.5f);
        const float rate = voiceLfoFactor * lfoRateHzClassic (sync, base[static_cast<size_t> (li.rate)], static_cast<int> (base[static_cast<size_t> (li.division)] + 0.5f), base[static_cast<size_t> (li.rate)], lfoRateMod[l], globals.bpm, 440.0f, lastNoteSemis,
                                      base[static_cast<size_t> (li.keyTranspose)], base[static_cast<size_t> (li.keyTune)]);
        lfoPhase[l] += rate * fdt;
        lfoPhase[l] -= ffloor (lfoPhase[l]);   // (ffloor: std::floor for every float, without the libm call)
        const int syncType = static_cast<int> (base[static_cast<size_t> (li.syncType)] + 0.5f);
        if (syncType >= 2 && li.mono >= 0 && base[static_cast<size_t> (li.mono)] >= 0.5f)
            monoCore[l].advance (syncType, base[static_cast<size_t> (li.phase)] * (1.0f / 360.0f), rate, base[static_cast<size_t> (li.delay)] * 0.001f, fdt, anyDown,
                                 lfoDelayClockScale (base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f, sync, globals.bpm));
    }
    for (int r = 0; r < 4; ++r)
    {
        const RlfoIdx& ri = pi.rlfo[r];
        const int sync = static_cast<int> (base[static_cast<size_t> (ri.sync)] + 0.5f);
        const float rate = voiceLfoFactor * lfoRateHz (sync, base[static_cast<size_t> (ri.rate)], static_cast<int> (base[static_cast<size_t> (ri.division)] + 0.5f), globals.bpm, 440.0f, lastNoteSemis,
                                      base[static_cast<size_t> (ri.keyTranspose)], base[static_cast<size_t> (ri.keyTune)]);
        rlfoSh[r].source = static_cast<int> (base[static_cast<size_t> (ri.sourceLfo)] + 0.5f);
        const int rlfoStyle = static_cast<int> (base[static_cast<size_t> (ri.style)] + 0.5f);
        const bool classicRlfo = base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f;
        if (classicRlfo && (rlfoStyle == 3 || rlfoStyle == 4)) // the free running Lorenz / Rossler LFO of the imported mode (m-522, m-552): 0.08 s of head start at the start of the render, no run beyond 0.1875 / 0.582 units before the first note
            rlfo[r].classicClock (freeAttractorHead (rlfoStyle, rate), noteCounter == 0 ? freeAttractorStart (rlfoStyle) : 0.0f);
        rlfo[r].setSmooth (ri.smooth >= 0 ? 0.01f * base[static_cast<size_t> (ri.smooth)] : 0.0f);
        rlfoValue[r] = rlfo[r].advance (rlfoStyle, rate * fdt, classicRlfo, &rlfoSh[r]);
        rlfoValueY[r] = rlfo[r].yOutput();
        rlfoUnits[r] = rlfo[r].unitsRun();
    }
    // the macros are destinations too: the modulation of the last period moves their control (an MPE axis that drives a macro wins)
    for (int m = 0; m < 8; ++m)
    {
        const int idx = pi.macro[m];
        if (idx < 0 || macroOverridden[m])
            continue;
        const float knob = clamp01 (base[static_cast<size_t> (idx)] * 0.01f);
        globals.macro[m] = gdelta[static_cast<size_t> (idx)] != 0.0f
            ? clamp01 (modulatedValue (paramTable()[static_cast<size_t> (idx)], destLawOf (static_cast<size_t> (idx)), base[static_cast<size_t> (idx)], gdelta[static_cast<size_t> (idx)]) * 0.01f)
            : knob;
    }
    sustainPendingMask &= activeMask;
    for (uint64_t m = sustainPendingMask; m != 0;)
    {
        const int i = __builtin_ctzll (m);
        m &= m - 1;
        if (voices[static_cast<size_t> (i)]->killing())
            sustainPendingMask &= ~(uint64_t (1) << i); // a voice that was stolen or killed keeps no pending pedal release
    }
    const int liveActive = killExcess();
    {
        const bool mpe = base[static_cast<size_t> (pi.master.mpeOn)] >= 0.5f;
        for (int c = 0; c < numChannels; ++c)
            effBend[c] = bendSemis[c] + (mpe && c > 0 ? bendSemis[0] : 0.0f);
    }
    globals.activeVoices = liveActive;
    // the voice the display reads (the newest, as writeReadout and the global modulation find it): the other voices skip what only the display of an unused LFO needs
    globals.lfoDisplaySkip = !globals.referenceControl && (savingsOff.load (std::memory_order_relaxed) & kSavingLfoDisplay) == 0;
    globals.zeroVoiceSkip = !globals.referenceControl && (savingsOff.load (std::memory_order_relaxed) & kSavingZeroVoice) == 0;
    float lowest = 1000.0f;
    uint32_t newestSerial = 0;
    forEachActive ([&] (int i)
    {
        const Voice& v = *voices[static_cast<size_t> (i)];
        if (!v.killing())
            lowest = std::min (lowest, v.tunedKeyNote());
        newestSerial = std::max (newestSerial, v.serial());
    });
    globals.lowestNote = lowest;
    globals.newestSerial = newestSerial;
    forEachActive ([&] (int i) { voices[static_cast<size_t> (i)]->tick (globals, i); });
    // the global modulation (sources that do not belong to a voice) of the global parameters
    for (int i = 0; i < gnumTouched; ++i)
    {
        gdelta[static_cast<size_t> (gtouched[static_cast<size_t> (i)])] = 0.0f;
        gdeltaR[static_cast<size_t> (gtouched[static_cast<size_t> (i)])] = 0.0f;
    }
    gnumTouched = 0;
    float gsrc[kNumSourceIds] = {};
    const Voice* newest = nullptr; // a voice source on a global destination reads the most recently started active voice
    forEachActive ([&] (int i)
    {
        const Voice* v = voices[static_cast<size_t> (i)].get();
        if (newest == nullptr || v->serial() > newest->serial())
            newest = v;
    });
    for (int m = 0; m < 8; ++m)
        gsrc[srcMacro (m)] = globals.macro[m];
    for (int l = 0; l < 10; ++l)
    {
        if (((matrix.globalSourceMask() >> srcLfo (l)) & 1u) == 0) // only a global slot reads these values
            continue;
        const LfoIdx& li = pi.lfo[l];
        gsrc[srcLfo (l)] = 0.5f + 0.5f * lfoShape (static_cast<int> (base[static_cast<size_t> (li.shape)] + 0.5f), lfoPhase[l], 1u);
    }
    for (int r = 0; r < 4; ++r)
        gsrc[srcRlfo (r)] = 0.5f + 0.5f * rlfoValue[r];
    for (int r = 0; r < 4; ++r)
        gsrc[srcRlfoY (r)] = 0.5f + 0.5f * rlfoValueY[r];
    float mw = 0.0f, at = 0.0f, pb = 0.0f;
    for (int c = 0; c < numChannels; ++c)
    {
        mw = std::max (mw, modWheel[c]);
        at = std::max (at, aftertouch[c]);
        if (std::fabs (bendSemis[c]) > std::fabs (pb))
            pb = bendSemis[c];
    }
    const float bendRange = base[static_cast<size_t> (pi.master.bendRange)];
    gsrc[kSrcModWheel] = mw;
    gsrc[kSrcAftertouch] = at;
    gsrc[kSrcPitchWheel] = 0.5f + 0.5f * (bendRange > 0.0f ? std::clamp (pb / bendRange, -1.0f, 1.0f) : 0.0f);
    gsrc[kSrcVelocity] = modVelocity();
    gsrc[kSrcNote] = lastNoteSemis * (1.0f / 127.0f);
    gsrc[kSrcActiveVoices] = static_cast<float> (liveActive) * (1.0f / 32.0f);
    gsrc[kSrcFixed] = 1.0f;
    {
        EvalContext ctx;
        // A voice source on a global destination reads the most recently started active voice (a released voice that still sounds counts); with no active voice the voice
        // sources keep the values of the last voice (the connection keeps its last value until the next note), while the sources that have a value without a
        // voice (macros, wheels, aftertouch, velocity, note, active voices, fixed, the random LFOs and the free running LFOs a global slot reads) are the current ones.
        float held[kNumSourceIds];
        if (newest != nullptr)
        {
            std::copy (newest->sourceValues(), newest->sourceValues() + kNumSourceIds, heldSrc);
            heldSrcValid = true;
            ctx.src = newest->sourceValues();
        }
        else if (heldSrcValid)
        {
            std::copy (heldSrc, heldSrc + kNumSourceIds, held);
            for (int m = 0; m < 8; ++m)
                held[srcMacro (m)] = gsrc[srcMacro (m)];
            for (int l = 0; l < 10; ++l)
                if (((matrix.globalSourceMask() >> srcLfo (l)) & 1u) != 0)
                    held[srcLfo (l)] = gsrc[srcLfo (l)];
            for (int r = 0; r < 4; ++r)
                held[srcRlfo (r)] = gsrc[srcRlfo (r)];
            for (int r = 0; r < 4; ++r)
                held[srcRlfoY (r)] = gsrc[srcRlfoY (r)];
            for (int id : { static_cast<int> (kSrcModWheel), static_cast<int> (kSrcAftertouch), static_cast<int> (kSrcPitchWheel), static_cast<int> (kSrcVelocity), static_cast<int> (kSrcNote),
                            static_cast<int> (kSrcActiveVoices), static_cast<int> (kSrcFixed) })
                held[id] = gsrc[id];
            ctx.src = held;
        }
        else
            ctx.src = gsrc;
        ctx.global = true;
        ctx.delta = gdelta.data();
        ctx.deltaRight = gdeltaR.data();
        ctx.touched = gtouched.data();
        ctx.numTouched = &gnumTouched;
        ctx.maxTouched = kNumModSlots;
        ctx.dt = fdt;
        ctx.bpm = globals.bpm;
        ctx.reference = globals.referenceControl;
        matrix.evaluate (ctx);
    }
    // The readout without a sounding voice: the voice parameters (filter, oscillators ...) that the sources an idle engine has (macros, mod wheel, aftertouch, pitch
    // wheel, the last velocity / note, fixed) modulate, evaluated once per block like a voice would (audio output unchanged: only writeReadout reads pdelta).
    for (int i = 0; i < pnumTouched; ++i)
        pdelta[static_cast<size_t> (ptouched[static_cast<size_t> (i)])] = 0.0f;
    pnumTouched = 0;
    if (newest == nullptr && activeTargetCount > 0 && matrix.size() > 0)
    {
        float psrc[kNumSourceIds] = {};
        for (int m = 0; m < 8; ++m)
            psrc[srcMacro (m)] = globals.macro[m];
        psrc[kSrcVelocity] = modVelocity();
        psrc[kSrcNote] = lastNoteSemis * (1.0f / 127.0f);
        psrc[kSrcAftertouch] = at;
        psrc[kSrcPitchWheel] = gsrc[kSrcPitchWheel];
        psrc[kSrcModWheel] = mw;
        psrc[kSrcFixed] = 1.0f;
        uint64_t mask = (uint64_t (1) << kSrcVelocity) | (uint64_t (1) << kSrcNote) | (uint64_t (1) << kSrcAftertouch) | (uint64_t (1) << kSrcPitchWheel)
                        | (uint64_t (1) << kSrcModWheel) | (uint64_t (1) << kSrcFixed);
        for (int m = 0; m < 8; ++m)
            mask |= uint64_t (1) << srcMacro (m);
        EvalContext pc;
        pc.src = psrc;
        pc.global = false;
        pc.delta = pdelta.data();
        pc.touched = ptouched.data();
        pc.numTouched = &pnumTouched;
        pc.maxTouched = kNumModSlots;
        pc.dt = fdt;
        pc.bpm = globals.bpm;
        pc.sourceMask = mask;
        pc.reference = globals.referenceControl;
        matrix.evaluate (pc);
    }
}

static inline uint32_t computeEffectiveSoloMask (uint32_t rawSoloMask, const float* base, const ParamIndex& pi) noexcept
{
    if (rawSoloMask == 0 || base == nullptr)
        return 0;
    uint32_t eff = 0;
    // Strips 0..3: Osc 1..4 (generators)
    for (int o = 0; o < 4; ++o)
        if ((rawSoloMask & (1u << o)) && (pi.osc[o].on < 0 || base[static_cast<size_t> (pi.osc[o].on)] >= 0.5f))
            eff |= (1u << o);
    // Strip 4: Noise (generator)
    if ((rawSoloMask & (1u << 4)) && (pi.noise.on < 0 || base[static_cast<size_t> (pi.noise.on)] >= 0.5f))
        eff |= (1u << 4);
    // Strips 5..6: Filter 1 and Filter 2 (always valid routing nodes/strips, filter.on is bypass not power)
    if (rawSoloMask & (1u << 5)) eff |= (1u << 5);
    if (rawSoloMask & (1u << 6)) eff |= (1u << 6);
    // Strips 7..8: Bus 1 and Bus 2 (always valid strips)
    if (rawSoloMask & (1u << 7)) eff |= (1u << 7);
    if (rawSoloMask & (1u << 8)) eff |= (1u << 8);
    return eff;
}

void SynthEngine::process (const Event* events, int numEvents, float* left, float* right, int numFrames) noexcept
{
    SB_SECTION (sections::engineRest);
    if (left == nullptr || numFrames <= 0)
        return;
    if (!prepared)
    {
        std::fill (left, left + numFrames, 0.0f);
        if (right != nullptr)
            std::fill (right, right + numFrames, 0.0f);
        return;
    }
    // (left is not cleared here: every 32 frame chunk below copies the Main mix over its frames, so a cleared output would be overwritten before anything reads it)
    // right may be null (mono output): every 32 frame chunk below renders its right channel into a small stack buffer and folds it into left (no allocation, any block size). A given right is written chunk by chunk.
    std::fill (std::begin (stripBlockPeak), std::end (stripBlockPeak), 0.0f);   // the meters of this block start from nothing
    masterBlockPeakL = masterBlockPeakR = 0.0f;
    for (auto& channel : stereoBlock) std::fill (std::begin (channel), std::end (channel), 0.0f);
    lastBlockFrames = numFrames;
    if (voicePendingHead.load (std::memory_order_acquire) != nullptr)
        drainVoicePendingBatches();
    {
        int h = meterHold.load (std::memory_order_relaxed);
        sourceMeters = h > 0;
        if (sourceMeters)
            meterHold.compare_exchange_strong (h, h - 1, std::memory_order_relaxed);   // (a request made since the load stays whole)
    }

    // ---- preset change: the order of the three loads matters (see beginPreset)
    uint32_t genSeen = paramGen.load (std::memory_order_acquire);
    const uint32_t stagedSeen = presetStaged.load (std::memory_order_acquire);
    const uint32_t requestSeen = presetRequest.load (std::memory_order_acquire);
    if (presetFading && presetFadeLeft <= 0)
    {
        applyPresetBoundary();   // the old output is gone: the swap, at the start of this block
        genSeen = paramGen.load (std::memory_order_acquire);
    }
    else if (! presetFading && requestSeen != presetSeen)
    {
        presetSeen = requestSeen;
        if (snapValid && lastOutputPeak > kPresetSilentPeak)
        {
            presetFading = true;
            presetFadeLeft = presetFadeTotal;
        }
        else
        {
            applyPresetBoundary();   // nothing is sounding: no ramp
            genSeen = paramGen.load (std::memory_order_acquire);
        }
    }
    // the parameters and the content of a state that is staged but not swapped yet stay out of the snapshot
    const bool holdState = snapValid && stagedSeen != presetApplied;
    if (presetFading)
    {
        for (int i = 0; i < numEvents && presetDeferredCount < kPresetDeferredEvents; ++i)
            presetDeferred[presetDeferredCount++] = events[i];
        if (numEvents > 0 && presetDeferredCount >= kPresetDeferredEvents)
            presetDropped.fetch_add (1u, std::memory_order_relaxed);
        events = nullptr;
        numEvents = 0;
    }
    // ---- block snapshot
    const uint32_t gen = holdState ? snapGen : genSeen;
    const auto content = holdState ? lastContentSnap : contentHub.acquire();
    lastContentSnap = content;
    const bool contentChanged = content.generation != snapContentGen;
    blockDirty = !snapValid || gen != snapGen || contentChanged;
    // What the changed parameters can reach (kParamSlot / kParamTuning / kParamVoice, see classifyParams): the matrix is compiled again only when a slot parameter or the content changed,
    // the tuning table only when a tuning parameter or the content changed, the voices drop what they derived from the parameters only when a parameter they can read changed.
    // kSavingParamDiff off (measurements, the bit identity test): everything is rebuilt on every change, as it was before.
    bool matrixDirty = true, tuningDirty = true, voicesDirty = true, noopGeneration = false;
    if (blockDirty)
    {
        const bool full = !snapValid || (savingsOff.load (std::memory_order_relaxed) & kSavingParamDiff) != 0 || paramClass.size() != base.size();
        if (full)
        {
            for (size_t i = 0; i < base.size(); ++i)
                base[i] = params[i].load (std::memory_order_relaxed);
        }
        else
        {
            uint8_t changed = 0;
            bool anyChanged = false;
            for (size_t i = 0; i < base.size(); ++i)
            {
                const float v = params[i].load (std::memory_order_relaxed);
                uint32_t a, b;
                std::memcpy (&a, &v, sizeof a);
                std::memcpy (&b, &base[i], sizeof b);
                if (a != b) // bit pattern: a value that is only equal as a float (-0 / +0) counts as changed
                {
                    base[i] = v;
                    changed |= paramClass[i];
                    anyChanged = true;
                }
            }
            matrixDirty = contentChanged || content.content != snapContentPtr || (changed & kParamSlot) != 0;
            tuningDirty = contentChanged || (changed & kParamTuning) != 0;
            voicesDirty = contentChanged || (changed & kParamVoice) != 0;
            // a generation that moved without a value or the content changing (a write of the value a parameter already had, a tuning source that was set again): the snapshot is the one
            // of the block before, so nothing it feeds is derived again (the FX budget, the idle effect racks, the master gains and the latency plan keep their inputs)
            noopGeneration = !anyChanged && !contentChanged && content.content == snapContentPtr;
        }
        if (noopGeneration)
        {
            snapGen = gen;
            blockDirty = false;
            matrixDirty = tuningDirty = voicesDirty = false;
        }
        else
        {
            matrix.setContent (content.content);
            statSnapshots.fetch_add (1u, std::memory_order_relaxed);
            if (matrixDirty)
            {
                matrix.compile (base.data());
                statMatrixCompiles.fetch_add (1u, std::memory_order_relaxed);
            }
            if (contentChanged)
                morphCache.clear(); // setContent can also replace the user wavetables
            snapContentPtr = content.content;
            snapGen = gen;
            snapContentGen = content.generation;
            snapValid = true;
            ++snapEpoch;
            if (voicesDirty)
            {
                ++baseEpoch;
                statVoiceEpochs.fetch_add (1u, std::memory_order_relaxed);
            }
        }
    }
    const ParamIndex& pi = paramIndex();
    globals.base = base.data();
    globals.matrix = &matrix;
    globals.lfoContent = content.content;
    globals.monoCore = monoCore;
    globals.sampleRate = sampleRate;
    globals.bpm = tpBpm.load (std::memory_order_relaxed);
    if (tpPlaying.load (std::memory_order_relaxed))
    {
        globals.playing = true;
        globals.songBeats = tpPos.load (std::memory_order_relaxed);
    }
    else
        globals.playing = false;
    globals.songSeconds = globals.songBeats * 60.0 / std::max (globals.bpm, 1.0);
    {
        const bool mpe = base[static_cast<size_t> (pi.master.mpeOn)] >= 0.5f;
        const int xyz = mpe ? static_cast<int> (base[static_cast<size_t> (pi.master.mpeXyz)] + 0.5f) : 0;
        if (xyz != lastXyzMode) // a changed mapping gives the macros back to their knobs
        {
            for (int m = 0; m < 8; ++m)
                macroOverridden[m] = false;
            lastXyzMode = xyz;
        }
        if (blockDirty && (! mpe || base[static_cast<size_t> (pi.master.mpeYModwheel)] < 0.5f))
            std::copy_n (cc1ModWheel, numChannels, modWheel);
    }
    for (int m = 0; m < 8; ++m)
        globals.macro[m] = macroOverridden[m] ? macroOverride[m] : (pi.macro[m] >= 0 ? clamp01 (base[static_cast<size_t> (pi.macro[m])] * 0.01f) : 0.0f);
    if ((blockDirty && tuningDirty) || base[static_cast<size_t> (pi.master.tuningMts)] >= 0.5f) // a live MTS-ESP source is asked every block
    {
        statTuningComputes.fetch_add (1u, std::memory_order_relaxed);
        noteTuning.compute (tunedNotes, static_cast<int> (base[static_cast<size_t> (pi.master.tuningScale)] + 0.5f), base[static_cast<size_t> (pi.master.tuningA4)],
                            base[static_cast<size_t> (pi.master.tuningMts)] >= 0.5f);
    }
    globals.noSmoothing = noSmoothingIndex >= 0 && base[static_cast<size_t> (noSmoothingIndex)] >= 0.5f;
    globals.tunedNotes = tunedNotes;
    globals.tuningNoteOnOnly = base[static_cast<size_t> (pi.master.tuningMts)] >= 0.5f && pi.master.tuningMtsNoteOnOnly >= 0 && base[static_cast<size_t> (pi.master.tuningMtsNoteOnOnly)] >= 0.5f
                               && noteTuning.mtsConnected();
    if (blockDirty)
    {
        // Only FXHyperD (among all FX unit types, regardless of enable state or voice count) advances the shared oscillator-start PRNG cursor;
        // Chorus, Delay, Conv, Reverb, EQ, Filter, Comp, Dist, Flanger, Bode, and Utils advance by 0.
        bool hasHyper = false;
        if (base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f)
            for (int slot = 0; slot < kNumFxInstances; ++slot)
                if (fxItemType (base.data(), FxRackItem{ true, slot }) == kFxTypeHyperDimension)
                {
                    hasHyper = true;
                    break;
                }
        classicNoiseGenContext = base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f && pi.noise.classicPlayback >= 0 && pi.noise.type >= 0
                                 && base[static_cast<size_t> (pi.noise.classicPlayback)] >= 0.5f && base[static_cast<size_t> (pi.noise.type)] < 0.5f;
        if (!hasHyper)
            classicPrngProfile = 0;
        else
        {
            bool hasRandomSh = false;
            for (int r = 0; r < 4; ++r)
                if (pi.rlfo[r].style >= 0 && static_cast<int> (base[static_cast<size_t> (pi.rlfo[r].style)] + 0.5f) == 1)
                    hasRandomSh = true;
            classicPrngProfile = hasRandomSh ? 2 : 1;
        }
    }
    globals.channelBendSemis = effBend;
    globals.channelModWheel = modWheel;
    globals.channelAftertouch = aftertouch;
    globals.lfoPhase = lfoPhase;
    globals.rlfoValue = rlfoValue;
    globals.rlfoValueY = rlfoValueY;
    globals.rlfoUnits = rlfoUnits;
    {
        int mu = unisonCap.load (std::memory_order_relaxed);
        const int lowCap = lowUnisonCap.load (std::memory_order_relaxed);
        if (tierLowCap.load (std::memory_order_relaxed) && lowCap > 0)
            mu = std::min (mu, lowCap);
        globals.maxUnison = mu;
    }
    // pin the content set this block reads (hazard slots: the message thread frees a set only when it is neither current nor pinned; a fixed number of steps, see announceContent)
    // While the crossfade of a table switch may run in a voice (tableSwitchHold) the tables and the content stay as they are: the voices get the next switch when this one is over, and the
    // set the old table belongs to stays pinned until then.
    const bool switchOpen = tableSwitchHold > 0;
    globals.content = holdState || switchOpen ? contentHeld : announceContent();
    bool tablesMoved = false;
    for (int o = 0; o < 4; ++o)
        switchKeySnap[o] = switchKeyAtomic[o].load (std::memory_order_relaxed);
    globals.switchKey = switchKeySnap;
    // The table of each oscillator for this block, from the same snapshot of the parameters the voices read: the built-in table the choice names when it is built, else the one the oscillator had
    // (never a substitute; the finished table is handed over by the bank's atomic pointer, so a voice sees an index and a table that belong together or the previous pair), or the user table of
    // the content (null without one: the voice plays the saw).
    if (! switchOpen)
        for (int o = 0; o < 4; ++o)
        {
            const int idx = wtParamIdx[o];
            if (idx < 0)
                continue;
            const int choice = std::clamp (static_cast<int> (base[static_cast<size_t> (idx)] + 0.5f), 0, kNumWavetableChoices - 1);
            const Wavetable* w = wtHeld[o];
            if (choice == kWavetablePresetTable)
                w = contentHeld != nullptr ? contentHeld->userTable[o].get() : nullptr;
            else if (const Wavetable* built = builtinWavetableIfReady (choice))
                w = built;
            tablesMoved = tablesMoved || w != wtHeld[o];
            wtHeld[o] = w;
        }
    if (tablesMoved && activeMask != 0)   // (no voice: nothing crossfades, a note that starts now starts on the new table)
        tableSwitchHold = kTableSwitchFadeSamples + kControlPeriod;   // the voices take the switch at their next control period start, their crossfade ends kTableSwitchFadeSamples later
    globals.wtResolved = wtHeld;
    globals.userSpecSlot = userSpecSlot;
    globals.lazySpectra = lazyBank;
    globals.quality = qualityTier.load (std::memory_order_relaxed);
    globals.economy = economyMask.load (std::memory_order_relaxed);
    globals.scalarFilters = (savingsOff.load (std::memory_order_relaxed) & kSavingVectorFilters) != 0;
    globals.scalarWarp = (savingsOff.load (std::memory_order_relaxed) & kSavingVectorWarp) != 0;
    globals.scalarContent = (savingsOff.load (std::memory_order_relaxed) & kSavingContentKernels) != 0;
    globals.referenceControl = (savingsOff.load (std::memory_order_relaxed) & kSavingVoiceControl) != 0;
    globals.simpleOsc = (savingsOff.load (std::memory_order_relaxed) & kSavingOscSimple) == 0;
    globals.usedSources = matrix.sourceMask();
    globals.morphCache = &morphCache;
    globals.killSeconds = (globals.economy & kEconomyControl) != 0 ? lowKillSeconds.load (std::memory_order_relaxed) : 0.05f;
    globals.lowShareMorph = !lowKeepMorphSpread.load (std::memory_order_relaxed);
    globals.baseEpoch = baseEpoch;
    globals.oversample = fxOversampleIndex >= 0 && base[static_cast<size_t> (fxOversampleIndex)] >= 0.5f;
    globals.spectralScratch = spectralScratch.get();
    globals.chokeLatest = &chokeLatest[0][0];
    globals.chokeCounter = chokeCounter;
    globals.padPressureToCutoff = padPressureToCutoff.load (std::memory_order_relaxed);
    globals.shapeScratch = &engineShapeScratch;
    globals.needSourceMeters = sourceMeters;

    const MasterIdx& mi = pi.master;
    const int fxReverbForce = fxReverbForceIndex;
    int pos = 0, ei = 0;
    bool blockClipped = false;
    const bool eventGrid = (globals.economy & kEconomyControl) != 0;
    while (pos < numFrames)
    {
        if (controlPos == 0)
        {
            soundingAtPeriodStart = 0;
            forEachActive ([&] (int i)
            {
                const Voice* v = voices[static_cast<size_t> (i)].get();
                if (!v->killing() && v->countLevel() > 0.0f)
                    ++soundingAtPeriodStart;
            });
            // the start ledger: configured from the quality here (it changes only when the quality does), one tick per control period before the voices tick
            {
                const int budget = spectralStartBudget.load (std::memory_order_relaxed);
                spectralScratch->start.configure (spectralStartOn.load (std::memory_order_relaxed), budget > 0 ? budget : spectral::kStartBudgetUs);
            }
            spectralScratch->startCache = spectralStartCacheOn.load (std::memory_order_relaxed);
            spectralScratch->start.beginTick();
            controlTick();
            // contentHold[contentHeldSlot ^ 1] remains pinned across the voices' render of this control period so any table-switch crossfade
            // reading the prior ContentSet's userTable stays valid until controlPos wraps to 0.
            // everything below that reads only parameters (and the global modulation) is redone only when one of them changed since the last period
            const bool reverbForceOn = fxReverbForce >= 0 && base[static_cast<size_t> (fxReverbForce)] >= 0.5f;
            const uint32_t mask = effectiveFxMask (fxMask.load (std::memory_order_relaxed), reverbForceOn);
            // the FX budget: admitted again only when the snapshot of the parameters (the effect configuration), the mask or the budget changed; the chains see a changed result like a changed parameter
            const int budgetPct = fxBudgetPct.load (std::memory_order_relaxed);
            bool budgetChanged = false;
            if (snapEpoch != budgetEpoch || mask != lastFxMask || budgetPct != lastFxBudgetPct)
            {
                budgetEpoch = snapEpoch;
                lastFxBudgetPct = budgetPct;
                const synth::FxBudgetResult now = synth::FxBudget::evaluate (base.data(), mask, budgetPct, reverbForceOn);
                budgetChanged = now != fxBudget;
                fxBudget = now;
                if (budgetChanged)
                {
                    budgetStatus[0].store (now.admittedCenti, std::memory_order_relaxed);
                    budgetStatus[1].store (now.requestedCenti, std::memory_order_relaxed);
                    budgetStatus[2].store (static_cast<int> (now.overModules), std::memory_order_relaxed);
                    budgetStatus[3].store (static_cast<int> (now.overSlots), std::memory_order_relaxed);
                    for (auto& f : fx)
                        f.setOverBudget (now.overModules, now.overSlots);
                }
            }
            const bool snapChangedHere = (snapEpoch != lastControlSnapEpoch);
            lastControlSnapEpoch = snapEpoch;
            const bool modActiveOrEnded = (gnumTouched != 0) || prevGTouched;
            prevGTouched = (gnumTouched != 0);
            const bool inputsSame = !snapChangedHere && !modActiveOrEnded && mask == lastFxMask && !budgetChanged;
            const bool mixSame = inputsSame && mixCached;
            lastFxMask = mask;
            // master volume with the global modulation
            if (!mixSame)
            {
                const size_t vi = static_cast<size_t> (mi.volume);
                float db = base[vi];
                if (gdelta[vi] != 0.0f)
                    db = modulatedValue (paramTable()[vi], destLawOf (vi), db, gdelta[vi]);
                const float gain = db > -60.0f ? dbToGain (db) : 0.0f;
                useClassicMasterGain = base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f;
                if (useClassicMasterGain)
                    classicMasterGain.setTarget (gain);
                else if (globals.noSmoothing || snapMasterGain)
                    smoothedGain.setCurrentAndTarget (gain);
                else
                    smoothedGain.setTarget (gain);
                snapMasterGain = false;
                {
                    // master.stereo_routing: 100 % leaves the channels alone, 0 % sums them to mono at -3 dB
                    const size_t ri = static_cast<size_t> (mi.stereoRouting);
                    float r = base[ri] * 0.01f;
                    if (gdelta[ri] != 0.0f)
                        r = modulatedValue (paramTable()[ri], destLawOf (ri), base[ri], gdelta[ri]) * 0.01f;
                    const float phi = (1.0f - clamp01 (r)) * 0.78539816f;
                    routeCos = std::cos (phi);
                    routeSin = std::sin (phi);
                }
            }
            FxFrame frame;
            frame.bpm = globals.bpm;
            frame.period = kControlPeriod;
            frame.lastNote = lastNoteSemis;
            frame.noteOns = noteCounter;
            frame.noSmoothing = globals.noSmoothing;
            frame.songBeats = globals.songBeats;
            frame.content = globals.content;
            frame.realtime = realtimeFlag;
            frame.makeup = fxMakeup.load (std::memory_order_relaxed);
            frame.lowCost = (globals.economy & kEconomyMath) != 0;
            frame.distOs2 = (globals.economy & kEconomyWarp) == 0;
            frame.scalarLoops = (savingsOff.load (std::memory_order_relaxed) & kSavingVectorFilters) != 0;
            frame.muteSkip = (globals.economy & kEconomyControl) != 0 && (savingsOff.load (std::memory_order_relaxed) & kSavingFxMute) == 0;
            const bool latencyKey = (savingsOff.load (std::memory_order_relaxed) & kSavingLatencyKey) == 0;
            for (auto& f : fx)
            {
                f.setLatencyKey (latencyKey);
                f.setSilentSkip ((savingsOff.load (std::memory_order_relaxed) & kSavingFxSilentRack) == 0);
                f.update (base.data(), gdelta.data(), frame, mask, inputsSame);
            }
            // the mixer: the levels of the buses and of the Direct output, their destinations and the rack bypasses
            auto levelOf = [&] (int idx) -> float
            {
                if (idx < 0)
                    return 1.0f;
                float db = base[static_cast<size_t> (idx)];
                if (gdelta[static_cast<size_t> (idx)] != 0.0f)
                    db += gdelta[static_cast<size_t> (idx)];
                return db > -59.99f ? dbToGain (std::min (db, 6.0f)) : 0.0f;
            };
            busGainPrev[1] = busGain[1];
            busGainPrev[2] = busGain[2];
            directGainPrev = directGain;
            if (!mixSame)
            {
                busGain[1] = levelOf (pi.bus1Level);
                busGain[2] = levelOf (pi.bus2Level);
                directGain = levelOf (pi.directLevel);
                busDest[0] = pi.bus1Dest >= 0 ? static_cast<int> (base[static_cast<size_t> (pi.bus1Dest)] + 0.5f) : 0;
                busDest[1] = pi.bus2Dest >= 0 ? static_cast<int> (base[static_cast<size_t> (pi.bus2Dest)] + 0.5f) : 0;
                busBypass[0] = pi.bus1Bypass >= 0 && base[static_cast<size_t> (pi.bus1Bypass)] >= 0.5f;
                busBypass[1] = pi.bus2Bypass >= 0 && base[static_cast<size_t> (pi.bus2Bypass)] >= 0.5f;
                mainBypass = pi.mainBypass >= 0 && base[static_cast<size_t> (pi.mainBypass)] >= 0.5f;
                if (globals.noSmoothing)
                {
                    busGainPrev[1] = busGain[1];
                    busGainPrev[2] = busGain[2];
                    directGainPrev = directGain;
                }
                mixCached = gnumTouched == 0;
            }
            // the latency of the racks and the delays that line the paths up: it changes only with the mixer settings, a chain that was configured in this period, or a latency
            // that the modules of a settled chain report differently (FxChain::configuredNow compares the reported latencies of the rack)
            if (!(mixSame && latCached && !fx[0].configuredNow() && !fx[1].configuredNow() && !fx[2].configuredNow()))
            {
                statLatencyPlans.store (statLatencyPlans.load (std::memory_order_relaxed) + 1u, std::memory_order_relaxed);
                const int dest[2] = { busDest[0], busDest[0] == 2 && busDest[1] == 2 ? 0 : busDest[1] };
                const int lat[2] = { busBypass[0] ? 0 : fx[1].rackLatency (1, false), busBypass[1] ? 0 : fx[2].rackLatency (2, false) };
                const int lat0 = mainBypass ? 0 : fx[0].rackLatency (0, false);
                const LatencyPlan plan = LatencyPlan::compute (lat0, lat, dest);
                dlVoices.set (plan.voicesToMain);
                for (int b = 0; b < 2; ++b)
                {
                    dlBusOut[b].set (plan.busOut[b]);
                    dlBusIn[b].set (plan.busIn[b]);
                }
                dlMainOut.set (plan.mainOut);
                dlDirect.set (plan.direct);
                const int latR[2] = { busBypass[0] ? 0 : fx[1].rackLatency (1, true), busBypass[1] ? 0 : fx[2].rackLatency (2, true) };
                const LatencyPlan rep = LatencyPlan::compute (mainBypass ? 0 : fx[0].rackLatency (0, true), latR, dest);
                reportedLatency.store (rep.total, std::memory_order_relaxed);
                latCached = true;
            }
        }
        int end = std::min (numFrames, pos + (kControlPeriod - controlPos));
        blockFramesLeft = numFrames - pos;
        auto countSounding = [&] () -> int
        {
            int cnt = 0;
            forEachActive ([&] (int i)
            {
                const Voice* v = voices[static_cast<size_t> (i)].get();
                if (!v->killing() && v->countLevel() > 0.0f)
                    ++cnt;
            });
            return cnt;
        };
        int soundingBeforeMid = 0;
        bool midNoteOn = false;
        if (pos == 0 && ! presetFading && presetDeferredCount > 0)   // (while the old output ramps down they wait: the swap would end them)
        {
            for (int k = 0; k < presetDeferredCount; ++k)   // the events of the swap window play in the new state, before the events of this block
                handleEvent (presetDeferred[k]);
            presetDeferredCount = 0;
        }
        if (eventGrid)
        {
            // Tier low groups events on the control grid. Imported note gates
            // keep their event frames, including a pedal release and two gates
            // at the same sample.
            while (ei < numEvents && events[ei].frame < end)
            {
                const Event& event = events[ei];
                const bool timedGate = event.type == Event::NoteOn || event.type == Event::NoteOff
                    || event.type == Event::SustainPedal
                    || (event.type == Event::AllNotesOff && event.value < 0.5f);
                if (timedGate && event.frame > pos && base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f)
                {
                    end = event.frame;
                    break;
                }
                handleEvent (events[ei++]);
            }
        }
        else
        {
            if (controlPos != 0 && ei < numEvents && events[ei].frame <= pos)
                soundingBeforeMid = countSounding();
            while (ei < numEvents && events[ei].frame <= pos)
            {
                if (controlPos != 0 && events[ei].type == Event::NoteOn)
                    midNoteOn = true;
                handleEvent (events[ei++]);
            }
            if (ei < numEvents)
                end = std::min (end, std::max (events[ei].frame, pos + 1));
            end = nextSequencerFrames (pos, end);
        }
        if (arpRunning && numArpHeld > 0 && arpNextStepSample <= seqSampleClock + 1e-6)
            advanceSequencers (0);
        const int n = end - pos;
        auto updateVcg = [&] (int soundingBefore, int stepSamples)
        {
            voiceCountGainPrev = voiceCountGainCur;
            const bool importedNoVcg = !voiceCountAlphaExplicit.load (std::memory_order_relaxed)
                && base[static_cast<size_t> (pi.classicMatrixTransfer)] >= 0.5f;
            const float alpha = importedNoVcg ? 0.0f : voiceCountAlpha.load (std::memory_order_relaxed);
            if (alpha <= 0.0f)
            {
                voiceCountGainCur = 1.0f;
                voiceCountGainDb = 0.0f;
            }
            else
            {
                const MasterIdx& mIdx = paramIndex().master;
                const bool monoOrLegato = (base[static_cast<size_t> (mIdx.polyphony)] <= 1.0f) || (base[static_cast<size_t> (mIdx.legato)] >= 0.5f);
                float s1 = 0.0f, s2 = 0.0f;
                int counted = 0;
                forEachActive ([&] (int i)
                {
                    const Voice* v = voices[static_cast<size_t> (i)].get();
                    if (v->killing())
                        return;
                    const float a = v->countLevel();
                    if (a > 0.0f)
                    {
                        ++counted;
                        s1 += a;
                        s2 += a * a;
                    }
                });
                float n_eff = 1.0f;
                if (!monoOrLegato && counted > 1 && s2 >= 1e-12f)
                {
                    n_eff = (s1 * s1) / s2;
                    if (n_eff < 1.0f)
                        n_eff = 1.0f;
                }
                float T = 1.0f;
                float targetDb = 0.0f;
                const bool vcgCache = (savingsOff.load (std::memory_order_relaxed) & kSavingVcgCache) == 0;
                if (n_eff <= 1.0f)
                {
                    T = 1.0f;
                    targetDb = 0.0f;
                }
                else
                {
                    // T and targetDb are functions of n_eff and alpha alone, and those are the same period after period while the voices sound: the two libm calls are made when either changed
                    uint32_t nBits, aBits;
                    std::memcpy (&nBits, &n_eff, sizeof nBits);
                    std::memcpy (&aBits, &alpha, sizeof aBits);
                    if (vcgCache && vcgTargetOk && vcgKeyNeff == nBits && vcgKeyAlpha == aBits)
                    {
                        T = vcgT;
                        targetDb = vcgTargetDb;
                    }
                    else
                    {
                        T = std::pow (n_eff, -alpha);
                        targetDb = -alpha * (20.0f * std::log10 (n_eff));
                        vcgKeyNeff = nBits;
                        vcgKeyAlpha = aBits;
                        vcgT = T;
                        vcgTargetDb = targetDb;
                        vcgTargetOk = true;
                    }
                }
                if (soundingBefore == 0)
                {
                    voiceCountGainCur = T;
                    voiceCountGainPrev = T;
                    voiceCountGainDb = targetDb;
                }
                else
                {
                    const float dtMs = (static_cast<float> (stepSamples) / static_cast<float> (sampleRate)) * 1000.0f;
                    const float maxDownDb = 3.0f * dtMs;
                    const float maxUpDb = 0.15f * dtMs;
                    if (targetDb < voiceCountGainDb)
                        voiceCountGainDb = std::max (voiceCountGainDb - maxDownDb, targetDb);
                    else if (targetDb > voiceCountGainDb)
                        voiceCountGainDb = std::min (voiceCountGainDb + maxUpDb, targetDb);
                    // the third call: the gain of the stepped level, the same value once the level has reached its target
                    if (voiceCountGainDb == targetDb)
                        voiceCountGainCur = T;
                    else
                    {
                        uint32_t dBits;
                        std::memcpy (&dBits, &voiceCountGainDb, sizeof dBits);
                        if (vcgCache && vcgGainOk && vcgKeyDb == dBits)
                            voiceCountGainCur = vcgDbGain;
                        else
                        {
                            voiceCountGainCur = std::pow (10.0f, voiceCountGainDb * 0.05f);
                            vcgKeyDb = dBits;
                            vcgDbGain = voiceCountGainCur;
                            vcgGainOk = true;
                        }
                    }
                }
                if (std::fabs (voiceCountGainCur - T) < 1e-6f)
                {
                    voiceCountGainCur = T;
                    voiceCountGainDb = targetDb;
                }
            }
            lastVoiceCountGain.store (voiceCountGainCur, std::memory_order_relaxed);
        };
        if (controlPos == 0)
        {
            updateVcg (soundingAtPeriodStart, kControlPeriod);
            vcgRampStart = 0;
            vcgRampLen = kControlPeriod;
        }
        else if (midNoteOn)
        {
            const float curFrac = clamp01 (static_cast<float> (controlPos - vcgRampStart) / static_cast<float> (std::max (1, vcgRampLen)));
            const float curG = lerp (voiceCountGainPrev, voiceCountGainCur, curFrac);
            voiceCountGainCur = voiceCountGainPrev = curG;
            voiceCountGainDb = 20.0f * std::log10 (std::max (curG, 1.0e-6f));
            // the step and the ramp run to the end of the control period, not to the end of this segment: the segment ends at the next event or at the end of the host block, and the gain
            // must not depend on the host block size
            const int toPeriodEnd = std::max (1, kControlPeriod - controlPos);
            updateVcg (soundingBeforeMid, toPeriodEnd);
            vcgRampStart = controlPos;
            vcgRampLen = toPeriodEnd;
        }

        const uint32_t masks = mixerMasks.load (std::memory_order_relaxed);   // one load: the pair is consistent
        globals.mixerSoloMask = computeEffectiveSoloMask ((masks >> kMixerSoloShift) & kMixerMuteBits, base.data(), pi);
        globals.mixerMuteMask = masks & kMixerMuteBits;
        // the voices add to Main, Bus 1, Bus 2 and Direct; the buses run through their racks and go to their destination, Main through the Main rack
        for (int t = 0; t < 4; ++t)
        {
            std::fill (mixL[t], mixL[t] + n, 0.0f);
            std::fill (mixR[t], mixR[t] + n, 0.0f);
        }
        MixOut mo;
        for (int t = 0; t < 4; ++t)
        {
            mo.l[t] = mixL[t];
            mo.r[t] = mixR[t];
        }
        if (sourceMeters)
        {
            for (int s = 0; s < 7; ++s)
            {
                std::fill (stripMixL[s], stripMixL[s] + n, 0.0f);
                std::fill (stripMixR[s], stripMixR[s] + n, 0.0f);
            }
            mo.meterL = stripMixL;
            mo.meterR = stripMixR;
        }
        forEachActive ([&] (int i) { voices[static_cast<size_t> (i)]->render (mo, n, controlPos); });
        addGhosts (n);
        if (voiceCountGainPrev != 1.0f || voiceCountGainCur != 1.0f)
        {
            float gRamp[kControlPeriod];
            if (vcgRampStart == 0 && vcgRampLen == kControlPeriod)
            {
                const float invPeriod = 1.0f / static_cast<float> (kControlPeriod);
                for (int i = 0; i < n; ++i)
                    gRamp[i] = lerp (voiceCountGainPrev, voiceCountGainCur, static_cast<float> (controlPos + i + 1) * invPeriod);
            }
            else
            {
                const float invLen = 1.0f / static_cast<float> (vcgRampLen);
                for (int i = 0; i < n; ++i)
                    gRamp[i] = lerp (voiceCountGainPrev, voiceCountGainCur, clamp01 (static_cast<float> (controlPos - vcgRampStart + i + 1) * invLen));
            }
            for (int t = 0; t < 4; ++t)
            {
                simd::mulRamp (mixL[t], gRamp, n);
                simd::mulRamp (mixR[t], gRamp, n);
            }
        }
        if (sourceMeters)
            for (int s = 0; s < 7; ++s)
            {
                const auto peaks = peak::stereoPeaks (stripMixL[s], stripMixR[s], n);
                stereoBlock[0][s] = std::max (stereoBlock[0][s], peaks.left);
                stereoBlock[1][s] = std::max (stereoBlock[1][s], peaks.right);
                stripBlockPeak[s] = std::max (stripBlockPeak[s], std::max (peaks.left, peaks.right));
            }
        for (int b = 1; b <= 2; ++b)   // Bus 1, Bus 2: what the voices send into them, before the rack of the bus
        {
            const float pk = peak::peakAbsPair (mixL[b], mixR[b], n);
            stripBlockPeak[6 + b] = std::max (stripBlockPeak[6 + b], pk);
        }
        dlVoices.process (mixL[0], mixR[0], n);
        dlDirect.process (mixL[3], mixR[3], n);
        dlBusIn[0].process (mixL[1], mixR[1], n); // a bus that is fed by the other waits for what the first sends into it
        dlBusIn[1].process (mixL[2], mixR[2], n);
        auto computeBusSoloGain = [&] (int b) noexcept -> float
        {
            const int busStrip = 6 + b; // b=1 -> strip 7, b=2 -> strip 8
            const bool busMuted = (globals.mixerMuteMask & (1u << busStrip)) != 0;
            const bool busSolo = (globals.mixerSoloMask & (1u << busStrip)) != 0;
            const bool anySolo = (globals.mixerSoloMask & 0x1ffu) != 0;

            if (busMuted)
                return 0.0f;
            if (!anySolo)
                return 1.0f;

            bool busHasActiveSolo = busSolo;
            if (!busHasActiveSolo)
            {
                const uint32_t solo = globals.mixerSoloMask;
                const uint32_t mute = globals.mixerMuteMask;

                const auto sendVal = [&] (int p) { return (p >= 0 && base[static_cast<size_t> (p)] > 0.0f); };
                const auto destVal = [&] (int p) { return p >= 0 ? static_cast<int> (base[static_cast<size_t> (p)] + 0.5f) : 0; };

                const bool f0Muted = (mute & (1u << 5)) != 0;
                const bool f1Muted = (mute & (1u << 6)) != 0;
                const bool b1Muted = (mute & (1u << 7)) != 0;
                const bool b2Muted = (mute & (1u << 8)) != 0;

                const bool oscSolo[4] = { (solo & (1u << 0)) != 0, (solo & (1u << 1)) != 0, (solo & (1u << 2)) != 0, (solo & (1u << 3)) != 0 };
                const bool noiseSolo = (solo & (1u << 4)) != 0;

                auto feedsFilter = [] (int dest, int f) { return dest == f || dest == 2 || dest == 5; };

                bool f1Reached = (solo & (1u << 5)) != 0;
                bool f2Reached = (solo & (1u << 6)) != 0;

                for (int o = 0; o < 4; ++o)
                {
                    if (oscSolo[o])
                    {
                        const int d = destVal (pi.osc[o].destination);
                        if (feedsFilter (d, 0)) f1Reached = true;
                        if (feedsFilter (d, 1)) f2Reached = true;
                    }
                }
                if (noiseSolo)
                {
                    const int d = destVal (pi.noise.destination);
                    if (feedsFilter (d, 0)) f1Reached = true;
                    if (feedsFilter (d, 1)) f2Reached = true;
                }

                const int fRouting = destVal (pi.filterRouting);
                if (fRouting == 1 && f1Reached && !f0Muted)
                    f2Reached = true;
                else if (fRouting == 2 && f2Reached && !f1Muted)
                    f1Reached = true;

                if (b == 1)
                {
                    for (int o = 0; o < 4 && !busHasActiveSolo; ++o)
                        if (oscSolo[o] && sendVal (pi.osc[o].bus1Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && noiseSolo && sendVal (pi.noise.bus1Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && f1Reached && !f0Muted && sendVal (pi.filter[0].bus1Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && f2Reached && !f1Muted && sendVal (pi.filter[1].bus1Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && busDest[1] == 2 && busDest[0] != 2 && !b2Muted)
                    {
                        if (solo & (1u << 8)) busHasActiveSolo = true;
                        for (int o = 0; o < 4 && !busHasActiveSolo; ++o)
                            if (oscSolo[o] && sendVal (pi.osc[o].bus2Send)) busHasActiveSolo = true;
                        if (!busHasActiveSolo && noiseSolo && sendVal (pi.noise.bus2Send)) busHasActiveSolo = true;
                        if (!busHasActiveSolo && f1Reached && !f0Muted && sendVal (pi.filter[0].bus2Send)) busHasActiveSolo = true;
                        if (!busHasActiveSolo && f2Reached && !f1Muted && sendVal (pi.filter[1].bus2Send)) busHasActiveSolo = true;
                    }
                    if (!busHasActiveSolo && busDest[0] == 2 && (solo & (1u << 8)))
                        busHasActiveSolo = true;
                }
                else
                {
                    for (int o = 0; o < 4 && !busHasActiveSolo; ++o)
                        if (oscSolo[o] && sendVal (pi.osc[o].bus2Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && noiseSolo && sendVal (pi.noise.bus2Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && f1Reached && !f0Muted && sendVal (pi.filter[0].bus2Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && f2Reached && !f1Muted && sendVal (pi.filter[1].bus2Send)) busHasActiveSolo = true;
                    if (!busHasActiveSolo && busDest[0] == 2 && !b1Muted)
                    {
                        if (solo & (1u << 7)) busHasActiveSolo = true;
                        for (int o = 0; o < 4 && !busHasActiveSolo; ++o)
                            if (oscSolo[o] && sendVal (pi.osc[o].bus1Send)) busHasActiveSolo = true;
                        if (!busHasActiveSolo && noiseSolo && sendVal (pi.noise.bus1Send)) busHasActiveSolo = true;
                        if (!busHasActiveSolo && f1Reached && !f0Muted && sendVal (pi.filter[0].bus1Send)) busHasActiveSolo = true;
                        if (!busHasActiveSolo && f2Reached && !f1Muted && sendVal (pi.filter[1].bus1Send)) busHasActiveSolo = true;
                    }
                    if (!busHasActiveSolo && busDest[1] == 2 && busDest[0] != 2 && (solo & (1u << 7)))
                        busHasActiveSolo = true;
                }
            }
            return busHasActiveSolo ? 1.0f : 0.0f;
        };
        const float busSoloGains[2] = { computeBusSoloGain (1), computeBusSoloGain (2) };
        auto runBus = [&] (int b) // b = 1, 2
        {
            const int busStrip = 6 + b; // b=1 -> strip 7, b=2 -> strip 8
            const float busSoloGain = busSoloGains[b - 1];

            // the makeup of the bypassed effects of this bus (Quality::fxMakeup): the gain that makes what the bus adds to Main as loud as the active effects would have, given how much
            // of the bus input is a copy of what Main carries (a send of a source that also plays in Main): see makeupOfBus
            float mkGain = 1.0f, mkPrev = 1.0f;
            if (!busBypass[b - 1])
            {
                makeupOfBus (b, n, mkPrev, mkGain);
                fx[b].process (mixL[b], mixR[b], n, controlPos);
            }
            float outL[kControlPeriod], outR[kControlPeriod];
            if (busGainPrev[b] == busGain[b] && mkGain == 1.0f && mkPrev == 1.0f)
            {
                const float c = busGain[b] * busSoloGain;
                for (int i = 0; i < n; ++i)
                {
                    outL[i] = mixL[b][i] * c;
                    outR[i] = mixR[b][i] * c;
                }
            }
            else
            {
                for (int i = 0; i < n; ++i)
                {
                    const float g = lerp (busGainPrev[b], busGain[b], static_cast<float> (controlPos + i + 1) * (1.0f / static_cast<float> (kControlPeriod)));
                    const float mk = mkGain == 1.0f && mkPrev == 1.0f ? 1.0f : lerp (mkPrev, mkGain, static_cast<float> (i + 1) / static_cast<float> (n));
                    outL[i] = mixL[b][i] * g * mk * busSoloGain;
                    outR[i] = mixR[b][i] * g * mk * busSoloGain;
                }
            }
            const auto busPeaks = peak::stereoPeaks (outL, outR, n);
            stereoBlock[0][busStrip] = std::max (stereoBlock[0][busStrip], busPeaks.left);
            stereoBlock[1][busStrip] = std::max (stereoBlock[1][busStrip], busPeaks.right);
            dlBusOut[b - 1].process (outL, outR, n);
            const int dest = busDest[b - 1] == 2 && b == 2 && busDest[0] == 2 ? 0 : busDest[b - 1]; // both choose Other bus: bus 2 acts as Main (no feedback)
            const int to = dest == 1 ? 3 : (dest == 2 ? 3 - b : 0);
            for (int i = 0; i < n; ++i)
            {
                mixL[to][i] += outL[i];
                mixR[to][i] += outR[i];
            }
        };
        if (busDest[1] == 2 && busDest[0] != 2) // bus 2 feeds bus 1: it runs first
        {
            runBus (2);
            runBus (1);
        }
        else
        {
            runBus (1);
            runBus (2);
        }
        if (!mainBypass)
            fx[0].process (mixL[0], mixR[0], n, controlPos);
        {
            // the display's "rack asleep" bits (LiveValues::fxAsleep): a rack that was called and did not run (the silent rack rule); a bypassed rack is not called and
            // reports 0. Written only when a bit changes.
            const uint32_t asleep = (!mainBypass && fx[0].asleep() ? 1u : 0u) | (!busBypass[0] && fx[1].asleep() ? 2u : 0u) | (!busBypass[1] && fx[2].asleep() ? 4u : 0u);
            if (asleep != fxAsleepShown)
            {
                fxAsleepShown = asleep;
                liveFxAsleep.store (asleep, std::memory_order_relaxed);
            }
        }
        dlMainOut.process (mixL[0], mixR[0], n);
        float monoRight[kControlPeriod];   // n <= kControlPeriod: the right channel of a mono output, dropped after the fold below
        float* const chunkRight = right != nullptr ? right + pos : monoRight;
        std::copy (mixL[0], mixL[0] + n, left + pos);
        std::copy (mixR[0], mixR[0] + n, chunkRight);
        {
            // master volume (smoothed), stereo routing, Direct (past every rack and the routing, scaled by its own level), the master volume on everything that reaches the output, the Direct sum included
            // (it did not before: a Direct source ignored master.volume), and the safety stage: dsp/master_stage.h (the same samples as the per sample loop it replaced)
            master::Params mp;
            mp.routeCos = routeCos;
            mp.routeSin = routeSin;
            mp.directPrev = directGainPrev;
            mp.directNow = directGain;
            mp.controlPos = controlPos;
            mp.clipped = &blockClipped;
            if (useClassicMasterGain)
                master::stage (left + pos, chunkRight, mixL[3], mixR[3], end - pos, mp, classicMasterGain);
            else
                master::stage (left + pos, chunkRight, mixL[3], mixR[3], end - pos, mp, smoothedGain);
        }
        const bool masterMuted = (globals.mixerMuteMask & (1u << 9)) != 0;
        {
            // the master mute is a gain that goes to 0 (or back to 1) over this control chunk: a hard step to zero clicked when a load muted the master while a tail sounded
            const float target = masterMuted ? 0.0f : 1.0f;
            if (masterMuteGain != target)
            {
                const int len = end - pos;
                const float step = (target - masterMuteGain) / static_cast<float> (len);
                float g = masterMuteGain;
                for (int i = 0; i < len; ++i)
                {
                    g += step;
                    left[pos + i] *= g;
                    chunkRight[i] *= g;
                }
                masterMuteGain = target;
            }
            else if (masterMuted)
            {
                std::fill (left + pos, left + end, 0.0f);
                std::fill (chunkRight, chunkRight + (end - pos), 0.0f);
            }
        }
        if (presetFading)
        {
            // the old preset's output goes down linearly over presetFadeTotal samples, then stays at 0 until the swap at the next block start
            const float step = 1.0f / static_cast<float> (presetFadeTotal);
            for (int i = 0; i < n; ++i)
            {
                const float g = presetFadeLeft > 0 ? static_cast<float> (presetFadeLeft) * step : 0.0f;
                if (presetFadeLeft > 0)
                    --presetFadeLeft;
                left[pos + i] *= g;
                chunkRight[i] *= g;
            }
        }
        // Master L/R in one pass over the output, before any mono fold.
        const auto outputPeak = peak::stereoPeaks (left + pos, chunkRight, n);
        masterBlockPeakL = std::max (masterBlockPeakL, outputPeak.left);
        masterBlockPeakR = std::max (masterBlockPeakR, outputPeak.right);
        stereoBlock[0][LiveValues::kMasterStrip] = masterBlockPeakL;
        stereoBlock[1][LiveValues::kMasterStrip] = masterBlockPeakR;
        if (right == nullptr)
            for (int i = 0; i < n; ++i)
                left[pos + i] = 0.5f * (left[pos + i] + monoRight[i]);
        controlPos = (controlPos + n) % kControlPeriod;
        tableSwitchHold = std::max (0, tableSwitchHold - n);
        advanceSequencers (n);
        if (controlPos == 0 && tableSwitchHold == 0)
            contentHold[contentHeldSlot ^ 1].store (nullptr, std::memory_order_release);   // no crossfade reads the set of before any more
        pos = end;
    }
    if (blockClipped)
        clipFlag.store (true, std::memory_order_relaxed);
    lastOutputPeak = std::max (masterBlockPeakL, masterBlockPeakR);
    while (ei < numEvents)
        handleEvent (events[ei++]);
    if (arpRunning && numArpHeld > 0 && arpNextStepSample <= seqSampleClock + 1e-6)
        advanceSequencers (0);

    killExcess(); // the overflow of the Kill mode is resolved before the count is reported
    int count = 0;
    forEachActive ([&] (int i) { count += voices[static_cast<size_t> (i)]->killing() ? 0 : 1; }); // a voice in its 50 ms kill fade is on its way out: the count stays within the polyphony
    activeCount.store (count, std::memory_order_relaxed);
    bool writeNow = true;
    if ((savingsOff.load (std::memory_order_relaxed) & kSavingReadoutCadence) == 0)
    {
        int d = readoutDemand.load (std::memory_order_relaxed);
        if (d > 0)
            readoutDemand.compare_exchange_strong (d, d - 1, std::memory_order_relaxed); // (a poll since the load stays whole)
        else
            writeNow = false;
    }
    if (writeNow)
    {
        if (readoutIdle)
        {
            // blocks passed without a readout: the meters start again from nothing (their memory would show a peak from before the pause)
            std::fill (std::begin (stripShown), std::end (stripShown), 0.0f);
            masterShownL = masterShownR = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < LiveValues::kMaxStrips; ++s)
                {
                    stereoShown[ch][s] = stereoHold[ch][s] = 0.0f;
                    stereoHoldFrames[ch][s] = stereoClipFrames[ch][s] = 0;
                }
        }
        readoutIdle = false;
        publishStats();
        writeReadout();
    }
    else
    {
        readoutIdle = true;
        publishMissing();
    }
    blockCounter.fetch_add (1, std::memory_order_relaxed);
}

/** The content that no voice needs yet but the patch asks for, as the bits of missingContent (): a user table that is not there, the impulse of Convolve, the sample of the noise source. */
unsigned SynthEngine::contentAskedFor() const noexcept
{
    unsigned miss = 0;
    const ParamIndex& pi = paramIndex();
    const ContentSet* cs = globals.content;
    for (int o = 0; o < 4; ++o)
        if (base[static_cast<size_t> (pi.osc[o].on)] >= 0.5f && base[static_cast<size_t> (pi.osc[o].type)] < 0.5f
            && static_cast<int> (base[static_cast<size_t> (pi.osc[o].wavetable)] + 0.5f) == kWavetablePresetTable && (cs == nullptr || cs->userTable[o] == nullptr))
            miss |= o < 3 ? (8u << o) : (1u << 9);
    if (convolveOnIndex >= 0 && base[static_cast<size_t> (convolveOnIndex)] >= 0.5f && (cs == nullptr || cs->impulse == nullptr))
        miss |= 64u;
    return miss;
}

/** missingContent () for the blocks that do not publish the statistics: it is a state of the engine that any caller may read at any time, not a display value. */
void SynthEngine::publishMissing() noexcept
{
    unsigned miss = contentAskedFor();
    forEachActive ([&] (int i) { miss |= voices[static_cast<size_t> (i)]->missingMask(); });
    missingMask.store (miss, std::memory_order_relaxed);
}

/** The snapshot of voiceStats (): the voices, the keys the events say are held, and the bug state: a voice that is not released while its key is not held and the pedal is up. */
void SynthEngine::publishStats() noexcept
{
    int active = 0, released = 0, sustaining = 0, orphans = 0;
    unsigned miss = 0;
    forEachActive ([&] (int i)
    {
        const Voice* v = voices[static_cast<size_t> (i)].get();
        miss |= v->missingMask();
        ++active;
        if (v->isReleased() || v->killing())
        {
            ++released;
            return;
        }
        ++sustaining;
        bool held = sustainDown[std::clamp (v->channel(), 0, numChannels - 1)];
        for (int k = 0; k < numPressed && !held; ++k)
            held = pressed[k].playedKey == v->playedKey() && pressed[k].channel == v->channel();
        if (!held)
            ++orphans;
    });
    miss |= contentAskedFor();
    missingMask.store (miss, std::memory_order_relaxed);
    int lo = -1, hi = -1;
    for (int i = 0; i < numPressed; ++i)
    {
        lo = lo < 0 ? pressed[i].playedKey : std::min (lo, pressed[i].playedKey);
        hi = std::max (hi, pressed[i].playedKey);
    }
    bool pedal = false;
    for (int c = 0; c < numChannels; ++c)
        pedal = pedal || sustainDown[c];
    const int ints[8] = { active, released, sustaining, numPressed, lo, hi, orphans, pedal ? 1 : 0 };
    for (int i = 0; i < 8; ++i)
        stIntegers[i].store (ints[i], std::memory_order_relaxed);
    stCounters[0].store (cntNoteOns, std::memory_order_relaxed);
    stCounters[1].store (cntNoteOffs, std::memory_order_relaxed);
    stCounters[2].store (cntUnmatched, std::memory_order_relaxed);
    stCounters[3].store (cntStolen, std::memory_order_relaxed);
}

bool SynthEngine::voiceStats (VoiceStats& out) const noexcept
{
    std::memset (&out, 0, sizeof out);
    if (readoutDemand.load (std::memory_order_relaxed) < kReadoutDemandBlocks / 2)
        readoutDemand.store (kReadoutDemandBlocks, std::memory_order_relaxed);
    out.active = stIntegers[0].load (std::memory_order_relaxed);
    out.released = stIntegers[1].load (std::memory_order_relaxed);
    out.sustaining = stIntegers[2].load (std::memory_order_relaxed);
    out.heldKeys = stIntegers[3].load (std::memory_order_relaxed);
    out.lowestHeld = stIntegers[4].load (std::memory_order_relaxed);
    out.highestHeld = stIntegers[5].load (std::memory_order_relaxed);
    out.orphans = stIntegers[6].load (std::memory_order_relaxed);
    out.sustainPedal = stIntegers[7].load (std::memory_order_relaxed) != 0;
    out.noteOns = stCounters[0].load (std::memory_order_relaxed);
    out.noteOffs = stCounters[1].load (std::memory_order_relaxed);
    out.unmatchedNoteOffs = stCounters[2].load (std::memory_order_relaxed);
    out.stolen = stCounters[3].load (std::memory_order_relaxed);
    return true;
}

void SynthEngine::setReadoutTargets (const int* idx, int count) noexcept
{
    const int n = std::clamp (count, 0, LiveValues::kMaxTargets);
    for (int i = 0; i < n; ++i)
        pendingTargets[i].store (idx[i], std::memory_order_relaxed);
    pendingCount.store (n, std::memory_order_release);
    readoutDemand.store (kReadoutDemandBlocks, std::memory_order_relaxed);
}

bool SynthEngine::copyReadout (LiveValues& out) const noexcept
{
    if (readoutDemand.load (std::memory_order_relaxed) < kReadoutDemandBlocks / 2)
        readoutDemand.store (kReadoutDemandBlocks, std::memory_order_relaxed);
    out.block = blockCounter.load (std::memory_order_relaxed);
    out.activeVoices = activeCount.load (std::memory_order_relaxed);
    for (int i = 0; i < LiveValues::kMaxSources; ++i)
        out.source[i] = liveSource[i].load (std::memory_order_relaxed);
    for (int i = 0; i < LiveValues::kNumLfos; ++i)
        out.lfoPhase[i] = liveLfo[i].load (std::memory_order_relaxed);
    for (int i = 0; i < LiveValues::kNumEnvs; ++i)
    {
        out.envStage[i] = liveEnvStage[i].load (std::memory_order_relaxed);
        out.envPosition[i] = liveEnvPos[i].load (std::memory_order_relaxed);
        out.envFineStage[i] = liveEnvFine[i].load (std::memory_order_relaxed);
        out.envFineFraction[i] = liveEnvFineFrac[i].load (std::memory_order_relaxed);
    }
    out.numTargets = std::clamp (liveNumTargets.load (std::memory_order_acquire), 0, static_cast<int> (LiveValues::kMaxTargets));
    for (int i = 0; i < out.numTargets; ++i)
        out.target[i] = liveTarget[i].load (std::memory_order_relaxed);
    for (int v = 0; v < LiveValues::kReadVoices; ++v)
        out.voiceStep[v] = liveVoiceStep[v].load (std::memory_order_relaxed);
    out.noisePos = liveNoisePos.load (std::memory_order_relaxed);
    out.numLfoVoices = std::clamp (liveNumLfoVoices.load (std::memory_order_acquire), 0, static_cast<int> (LiveValues::kReadVoices));
    for (int l = 0; l < LiveValues::kNumLfos; ++l)
        for (int v = 0; v < LiveValues::kReadVoices; ++v)
            out.lfoVoicePhase[l][v] = liveLfoVoicePhase[l][v].load (std::memory_order_relaxed);
    for (int e = 0; e < LiveValues::kNumEnvs; ++e)
        for (int v = 0; v < LiveValues::kReadVoices; ++v)
        {
            out.envVoiceStage[e][v] = liveEnvVoiceStage[e][v].load (std::memory_order_relaxed);
            out.envVoiceFraction[e][v] = liveEnvVoiceFrac[e][v].load (std::memory_order_relaxed);
        }
    for (int o = 0; o < 4; ++o)
    {
        out.sampleHead[o] = liveSampleHead[o].load (std::memory_order_relaxed);
        for (int v = 0; v < LiveValues::kReadVoices; ++v)
            out.voicePos[o][v] = liveVoicePos[o][v].load (std::memory_order_relaxed);
        out.numGrains[o] = std::clamp (liveNumGrains[o].load (std::memory_order_acquire), 0, static_cast<int> (LiveValues::kReadGrains));
        for (int g = 0; g < out.numGrains[o]; ++g)
        {
            out.grainPos[o][g] = liveGrainPos[o][g].load (std::memory_order_relaxed);
            out.grainLife[o][g] = liveGrainLife[o][g].load (std::memory_order_relaxed);
        }
        out.multisampleZone[o] = multiZone[o].load (std::memory_order_relaxed);
        out.multisampleKey[o] = multiKey[o].load (std::memory_order_relaxed);
    }
    for (int s = 0; s < LiveValues::kMaxStrips; ++s)
        out.stripPeak[s] = liveStripPeak[s].load (std::memory_order_relaxed);
    for (int s = 0; s < LiveValues::kMaxStrips; ++s)
    {
        out.stripPeakL[s] = liveStereoMeter[0][s].load (std::memory_order_relaxed);
        out.stripPeakR[s] = liveStereoMeter[1][s].load (std::memory_order_relaxed);
        out.stripHoldL[s] = liveStereoMeter[2][s].load (std::memory_order_relaxed);
        out.stripHoldR[s] = liveStereoMeter[3][s].load (std::memory_order_relaxed);
        out.stripClipL[s] = liveStereoMeter[4][s].load (std::memory_order_relaxed);
        out.stripClipR[s] = liveStereoMeter[5][s].load (std::memory_order_relaxed);
    }
    out.masterPeakL = liveMasterPeakL.load (std::memory_order_relaxed);
    out.masterPeakR = liveMasterPeakR.load (std::memory_order_relaxed);
    out.fxAsleep = liveFxAsleep.load (std::memory_order_relaxed);
    return true;
}

/** End of a block: the display gets the sources of the voice played last (the global sources when none sounds), the LFO cycle positions, the envelope stages and the modulated knobs. */
void SynthEngine::writeReadout() noexcept
{
    const ParamIndex& pi = paramIndex();
    // the meters of the mixer: the peak of the block on a scale of 60 dB (0 = -60 dBFS, 1 = full scale), a fast attack and a release of about 300 ms; published to the display thread through atomics (no lock)
    {
        const int frames = std::max (lastBlockFrames, 1);
        if (frames != cachedReadoutFrames)
        {
            cachedReadoutFrames = frames;
            cachedReadoutRelease = std::exp (-static_cast<float> (frames) / static_cast<float> (std::max (sampleRate, 1.0) * 0.3));
        }
        const float release = cachedReadoutRelease;
        auto toNorm = [] (float pk) noexcept
        {
            return pk > 1.0e-3f ? std::clamp (1.0f + 20.0f * std::log10 (pk) / 60.0f, 0.0f, 1.0f) : 0.0f;
        };
        auto decayNorm = [release] (float level, float previous) noexcept
        {
            const float shown = std::max (level, previous * release);
            return shown < 0.002f ? 0.0f : shown;
        };
        auto shownPeak = [&toNorm, &decayNorm] (float pk, float previous) noexcept
        {
            return decayNorm (toNorm (pk), previous);
        };
        for (int s = 0; s < LiveValues::kMasterStrip; ++s)
        {
            if (s < 7 && ! sourceMeters)   // not measured this block: nothing to show (the memory of the release starts again at the next measured block)
            {
                stripShown[s] = 0.0f;
                liveStripPeak[s].store (0.0f, std::memory_order_relaxed);
                continue;
            }
            stripShown[s] = shownPeak (stripBlockPeak[s], stripShown[s]);
            liveStripPeak[s].store (stripShown[s], std::memory_order_relaxed);
        }
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < LiveValues::kMaxStrips; ++s)
            {
                const float raw = s < 7 && ! sourceMeters ? 0.0f : stereoBlock[ch][s];
                const float norm = toNorm (raw);
                stereoShown[ch][s] = s < 7 && ! sourceMeters ? 0.0f : decayNorm (norm, stereoShown[ch][s]);
                if (norm >= stereoHold[ch][s])
                {
                    stereoHold[ch][s] = norm;
                    stereoHoldFrames[ch][s] = static_cast<int> (sampleRate);
                }
                else
                {
                    stereoHoldFrames[ch][s] = std::max (0, stereoHoldFrames[ch][s] - lastBlockFrames);
                    if (stereoHoldFrames[ch][s] == 0) stereoHold[ch][s] = decayNorm (norm, stereoHold[ch][s]);
                }
                if (raw >= 1.0f) stereoClipFrames[ch][s] = static_cast<int> (2.0 * sampleRate);
                else stereoClipFrames[ch][s] = std::max (0, stereoClipFrames[ch][s] - lastBlockFrames);
                liveStereoMeter[ch][s].store (stereoShown[ch][s], std::memory_order_relaxed);
                liveStereoMeter[2 + ch][s].store (stereoHold[ch][s], std::memory_order_relaxed);
                liveStereoMeter[4 + ch][s].store (stereoClipFrames[ch][s] > 0 ? 1.0f : 0.0f, std::memory_order_relaxed);
            }
        masterShownL = shownPeak (masterBlockPeakL, masterShownL);
        masterShownR = shownPeak (masterBlockPeakR, masterShownR);
        liveMasterPeakL.store (masterShownL, std::memory_order_relaxed);
        liveMasterPeakR.store (masterShownR, std::memory_order_relaxed);
        liveStripPeak[LiveValues::kMasterStrip].store (std::max (masterShownL, masterShownR), std::memory_order_relaxed);
    }
    const Voice* newest = nullptr;
    forEachActive ([&] (int i)
    {
        const Voice* v = voices[static_cast<size_t> (i)].get();
        if (newest == nullptr || v->serial() > newest->serial())
            newest = v;
    });
    const int tc = pendingCount.load (std::memory_order_acquire);
    if (tc != activeTargetCount)
        activeTargetCount = tc;
    for (int i = 0; i < activeTargetCount; ++i)
        activeTargets[i] = pendingTargets[i].load (std::memory_order_relaxed);
    for (int i = 0; i < LiveValues::kMaxSources; ++i)
    {
        const int id = i + 1; // index k = choice value k + 1
        float v = 0.0f;
        if (newest != nullptr && id < kNumSourceIds)
            v = newest->sourceValues()[id];
        else if (id >= kSrcMacro1 && id < kSrcMacro1 + 4)
            v = globals.macro[id - kSrcMacro1];
        else if (id >= kSrcMacro5 && id < kSrcMacro5 + 4)
            v = globals.macro[4 + id - kSrcMacro5];
        else if (id == kSrcPitchWheel)
            v = 0.5f;
        const bool lfo = (id >= kSrcLfo1 && id < kSrcLfo1 + 8) || id == kSrcLfo9 || id == kSrcLfo10;
        liveSource[i].store (lfo ? 2.0f * v - 1.0f : v, std::memory_order_relaxed);
    }
    for (int o = 0; o < 4; ++o)
        liveSampleHead[o].store (newest != nullptr ? newest->sampleHead (o) : -1.0f, std::memory_order_relaxed);
    // the newest active voices (newest first, at most kReadVoices): the read positions of the sample based oscillators, the phase of the sub; the grains of the voice that is heard
    {
        // the newest kReadVoices serials, newest first: one pass over the active voices. A serial the voices share is taken once, by the first voice of the pool that has it (what the passes
        // for the largest serial below the last one gave).
        const Voice* order[LiveValues::kReadVoices] = {};
        int found = 0;
        if ((savingsOff.load (std::memory_order_relaxed) & kSavingReadoutCadence) != 0)
        {
            // the reference (the test of the one pass): one pass over the voices for each of the voices, the largest serial below the last one
            uint32_t bound = 0xffffffffu;
            for (; found < LiveValues::kReadVoices; ++found)
            {
                const Voice* best = nullptr;
                forEachActive ([&] (int i)
                {
                    const Voice* v = voices[static_cast<size_t> (i)].get();
                    if (v->serial() < bound && (best == nullptr || v->serial() > best->serial()))
                        best = v;
                });
                if (best == nullptr)
                    break;
                order[found] = best;
                bound = best->serial();
            }
        }
        else
        {
        forEachActive ([&] (int i)
        {
            const Voice* v = voices[static_cast<size_t> (i)].get();
            const uint32_t sv = v->serial();
            if (sv >= 0xffffffffu)
                return;
            int at = 0;
            while (at < found && order[at]->serial() > sv)
                ++at;
            if (at < found && order[at]->serial() == sv)
                return; // the serial is taken
            if (at >= LiveValues::kReadVoices)
                return;
            const int last = std::min (found, LiveValues::kReadVoices - 1);
            for (int k = last; k > at; --k)
                order[k] = order[k - 1];
            order[at] = v;
            found = std::min (found + 1, static_cast<int> (LiveValues::kReadVoices));
        });
        }
        for (int i = 0; i < LiveValues::kReadVoices; ++i)
        {
            for (int o = 0; o < 4; ++o)
                liveVoicePos[o][i].store (i < found ? order[i]->readPosition (o) : -1.0f, std::memory_order_relaxed);
            liveVoiceStep[i].store (i < found ? static_cast<float> (order[i]->voiceControlStep()) : -1.0f, std::memory_order_relaxed);
            for (int l = 0; l < LiveValues::kNumLfos; ++l)
                liveLfoVoicePhase[l][i].store (i < found ? order[i]->lfoReadout (l) : -1.0f, std::memory_order_relaxed);
            for (int e = 0; e < LiveValues::kNumEnvs; ++e)
            {
                float fs = 0.0f, ff = 0.0f;
                if (i < found)
                    order[i]->envReadoutFine (e, fs, ff);
                liveEnvVoiceStage[e][i].store (fs, std::memory_order_relaxed);
                liveEnvVoiceFrac[e][i].store (ff, std::memory_order_relaxed);
            }
        }
        liveNumLfoVoices.store (found, std::memory_order_release);
        float gp[LiveValues::kReadGrains], gl[LiveValues::kReadGrains];
        for (int o = 0; o < 4; ++o)
        {
            const int n = newest != nullptr ? newest->readGrains (o, gp, gl, LiveValues::kReadGrains) : 0;
            for (int g = 0; g < n; ++g)
            {
                liveGrainPos[o][g].store (gp[g], std::memory_order_relaxed);
                liveGrainLife[o][g].store (gl[g], std::memory_order_relaxed);
            }
            liveNumGrains[o].store (n, std::memory_order_release);
        }
        liveNoisePos.store (newest != nullptr ? newest->noisePosition() : -1.0f, std::memory_order_relaxed);
    }
    for (int l = 0; l < LiveValues::kNumLfos; ++l)
        liveLfo[l].store (newest != nullptr ? newest->lfoReadout (l) : -1.0f, std::memory_order_relaxed);
    for (int e = 0; e < LiveValues::kNumEnvs; ++e)
    {
        float st = 0.0f, ps = 0.0f;
        if (newest != nullptr)
            newest->envReadout (e, st, ps);
        liveEnvStage[e].store (st, std::memory_order_relaxed);
        liveEnvPos[e].store (ps, std::memory_order_relaxed);
        float fs = 0.0f, ff = 0.0f;
        if (newest != nullptr)
            newest->envReadoutFine (e, fs, ff);
        liveEnvFine[e].store (fs, std::memory_order_relaxed);
        liveEnvFineFrac[e].store (ff, std::memory_order_relaxed);
    }
    for (int i = 0; i < activeTargetCount; ++i)
    {
        const int idx = activeTargets[i];
        float v = idx >= 0 && static_cast<size_t> (idx) < base.size() ? base[static_cast<size_t> (idx)] : 0.0f;
        if (idx >= 0 && static_cast<size_t> (idx) < base.size())
        {
            if (gdelta[static_cast<size_t> (idx)] != 0.0f)
                v = modulatedValue (paramTable()[idx], destLawOf (static_cast<size_t> (idx)), v, gdelta[static_cast<size_t> (idx)]);
            else if (newest != nullptr)
                v = newest->modulatedParam (idx);
            else if (pdelta[static_cast<size_t> (idx)] != 0.0f)
                v = modulatedValue (paramTable()[idx], destLawOf (static_cast<size_t> (idx)), v, pdelta[static_cast<size_t> (idx)]);
        }
        liveTarget[i].store (v, std::memory_order_relaxed);
    }
    liveNumTargets.store (activeTargetCount, std::memory_order_release);
    (void) pi;
}
} // namespace synth
} // namespace synthyboy
