// SynthyBoy - engine: the effect racks and the instance pool.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include "fx_chain.h"
#include "../dsp/section_timing.h"
#include "../dsp/peak.h"
#include "fx_dsp.h"

#include <algorithm>

#include <cstdio>

namespace synthyboy
{
namespace synth
{
namespace
{
int K (const char* key) noexcept { return findParamIndex (hashKey (key)); }

FxIndex build()
{
    FxIndex f {};
    static const char* const prefixes[kNumFxSplitters] = { "splitter_lh", "splitter_lmh", "splitter_ms" };
    for (int s = 0; s < kNumFxSplitters; ++s)
    {
        char key[48];
        const auto field = [&] (const char* name) { std::snprintf (key, sizeof key, "%s.%s", prefixes[s], name); return K (key); };
        f.on[s] = field ("on");
        f.rack[s] = field ("rack");
        f.order[s] = field ("order");
        f.level[s] = field ("level");
    }
    static const char* const bands[kNumFxRacks - kNumBusRacks] = { "splitter_lh.low_bypass", "splitter_lh.high_bypass", "splitter_lmh.low_bypass", "splitter_lmh.mid_bypass",
                                                                   "splitter_lmh.high_bypass", "splitter_ms.mid_bypass", "splitter_ms.side_bypass" };
    for (int b = 0; b < kNumFxRacks - kNumBusRacks; ++b)
        f.bandBypass[b] = K (bands[b]);
    f.lhFreq = K ("splitter_lh.freq");
    f.lmhFreqLow = K ("splitter_lmh.freq_low");
    f.lmhFreqHigh = K ("splitter_lmh.freq_high");
    f.filterCutoff = fxSchemaNumber (kFxTypeFilter, "fxfilter.cutoff");
    return f;
}

/** The plain value of a table parameter with its modulation. */
float modValue (const float* base, const float* delta, int idx) noexcept
{
    if (idx < 0)
        return 0.0f;
    const float d = delta != nullptr ? delta[idx] : 0.0f;
    return d == 0.0f ? base[idx] : modulatedValue (paramTable()[static_cast<size_t> (idx)], destLawOf (static_cast<size_t> (idx)), base[idx], d);
}

/** The splitter (0 L/H, 1 L/M/H, 2 M/S) a band rack belongs to, -1 for a bus. */
constexpr int splitterOfRack (int rack) noexcept { return rack < kNumBusRacks ? -1 : rack <= 4 ? 0 : rack <= 7 ? 1 : 2; }

bool finiteBlock (const float* l, const float* r, int n) noexcept
{
    int i = 0;
#if SB_PEAK_NEON
    if (n >= 4)
    {
        const uint32x4_t expMask = vdupq_n_u32 (0x7f800000u);
        uint32x4_t bad = vdupq_n_u32 (0u);
        for (; i + 4 <= n; i += 4)
        {
            const uint32x4_t el = vandq_u32 (vreinterpretq_u32_f32 (vld1q_f32 (l + i)), expMask);
            const uint32x4_t er = vandq_u32 (vreinterpretq_u32_f32 (vld1q_f32 (r + i)), expMask);
            bad = vorrq_u32 (bad, vorrq_u32 (vceqq_u32 (el, expMask), vceqq_u32 (er, expMask)));
        }
        const uint32x2_t any = vorr_u32 (vget_low_u32 (bad), vget_high_u32 (bad));
        if ((vget_lane_u32 (any, 0) | vget_lane_u32 (any, 1)) != 0u)
            return false;
    }
#endif
    for (; i < n; ++i)
    {
        uint32_t ul, ur;
        std::memcpy (&ul, l + i, 4);
        std::memcpy (&ur, r + i, 4);
        if ((ul & 0x7f800000u) == 0x7f800000u || (ur & 0x7f800000u) == 0x7f800000u)
            return false;
    }
    return true;
}
} // namespace

const FxIndex& fxIndex() noexcept
{
    static const FxIndex index = build();
    return index;
}

// ---------------------------------------------------------------------------------------------------------------------------------- pool
FxPool::~FxPool()
{
    for (int i = 0; i < kSlots; ++i)
    {
        Slot& s = slots[static_cast<size_t> (i)];
        delete s.pending.exchange (nullptr);
        delete s.next;
        collect (i);
        if (s.from != nullptr && s.from != s.cur)
            delete s.from;
        delete s.cur;
    }
}

void FxPool::prepare (double sampleRate, const int* types)
{
    sr = sampleRate;
    for (int i = 0; i < kSlots; ++i)
    {
        Slot& s = slots[static_cast<size_t> (i)];
        // the modules are rebuilt for the new rate: the old ones go
        delete s.pending.exchange (nullptr);
        collect (i);
        if (s.from != nullptr && s.from != s.cur)
            delete s.from;
        delete s.cur;
        delete s.next;
        s.cur = s.running = s.from = s.next = nullptr;
        s.delayedDry = false;
        s.fading = false;
        s.curType = 0;
        const int t = std::clamp (types[i], 0, kNumFxInstanceTypes - 1);
        {
            std::lock_guard<std::mutex> lock (typeMutex);
            s.typeSeen = 0;
            s.handedOver = false;
        }
        prepared.store (true);
        if (t > 0)
            typeChanged (i, t);
    }
    prepared.store (true);
}

void FxPool::collect (int slot) noexcept
{
    Slot& s = slots[static_cast<size_t> (slot)];
    FxModule* m = s.retired.exchange (nullptr, std::memory_order_acquire);
    while (m != nullptr)
    {
        FxModule* next = m->retiredNext;
        delete m;
        m = next;
    }
}

void FxPool::retire (Slot& s, FxModule* m) noexcept
{
    if (m == nullptr)
        return;
    // Only the audio thread pushes. A failed strong CAS means the collector
    // detached the list, so the head stays null until this thread publishes.
    FxModule* head = s.retired.load (std::memory_order_relaxed);
    m->retiredNext = head;
    if (! s.retired.compare_exchange_strong (head, m, std::memory_order_release, std::memory_order_relaxed))
    {
        m->retiredNext = nullptr;
        s.retired.store (m, std::memory_order_release);
    }
}

void FxPool::typeChanged (int slot, int type)
{
    if (slot < 0 || slot >= kSlots)
        return;
    Slot& s = slots[static_cast<size_t> (slot)];
    collect (slot);
    type = std::clamp (type, 0, kNumFxInstanceTypes - 1);
    std::lock_guard<std::mutex> lock (typeMutex);
    // `handedOver` replaces the old `s.pending.load() != nullptr || s.cur != nullptr`: `cur` is the audio thread's (FxChain::configureSlot writes it), reading it here was a data race
    if (type == s.typeSeen && (type == 0 || s.handedOver))
        return;
    s.typeSeen = type;
    s.handedOver = false;
    if (!prepared.load())
        return;
    std::unique_ptr<FxModule> m;
    if (type > 0)
    {
        m = makeFxModule (type - 1);
        if (m != nullptr)
        {
            m->prepare (sr);
            m->setSampleRate (sr);
            m->reset(); // initialise the module before handing it to the audio thread
            m->typeKey = type;
        }
    }
    s.handedOver = m != nullptr;
    FxModule* old = s.pending.exchange (m.release(), std::memory_order_acq_rel);
    delete old;
}

void FxPool::resetAll() noexcept
{
    for (auto& s : slots)
    {
        if (s.cur != nullptr)
            s.cur->resetIfConfigured();
        if (s.from != nullptr && s.from != s.cur)
            retire (s, s.from); // do not leak an outgoing crossfade module on reset/silence
        s.delayedDry = false;
        s.fading = false;
        s.from = nullptr;
        s.running = nullptr;
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------- chain
FxChain::FxChain() = default;
FxChain::~FxChain() = default;

void FxChain::prepare (double sampleRate, int maxBlk)
{
    (void) fxIndex(); // build the key positions before the first audio-thread update
    sr = sampleRate;
    maxBlock = maxBlk;
    splitLh.prepare (sr, std::max (maxBlk, kControlPeriod));
    splitLmh.prepare (sr, std::max (maxBlk, kControlPeriod));
    splitMs.prepare (sr, std::max (maxBlk, kControlPeriod));
    for (auto& m : slotMeter) m.prepare (sr);
    for (auto& d : dlLh) d.prepare();
    for (auto& d : dlLmh) d.prepare();
    for (auto& d : dlMs) d.prepare();
    reset();
}

void FxChain::reset() noexcept
{
    splitLh.reset();
    splitLmh.reset();
    splitMs.reset();
    for (auto& d : dlLh) { d.set (0); d.clear(); }
    for (auto& d : dlLmh) { d.set (0); d.clear(); }
    for (auto& d : dlMs) { d.set (0); d.clear(); }
    for (int i = 0; i < kBands; ++i) bandBypass[i] = prevBandBypass[i] = false;
    idleSettled = 0;
    for (int& a : awakeBehind) a = 0;
    quietRun = 0;
    asleepNow = false;
    derivedSettled = 0;
    derivedKeyValid = false;
    latencyKeyValid = false;
    for (int i = 0; i < kNumFxSplitters; ++i)
    {
        levelGain[i] = levelGainPrev[i] = 1.0f;
        splitOn[i] = splitPrevOn[i] = splitFadeOut[i] = false;
        splitFadePos[i] = splitFadeLen[i] = splitFadeRack[i] = 0;
    }
    for (int r = 0; r < kNumFxRacks; ++r)
    {
        plan[r].count = pendingPlan[r].count = 0;
        planValid[r] = false;
        reorderState[r] = reorderPos[r] = reorderLen[r] = 0;
    }
    for (int s = 0; s < FxPool::kSlots; ++s)
    {
        slotBypassed[s] = slotMakeupSeen[s] = false;
        slotMakeupNow[s] = slotMakeupPrev[s] = 1.0f;
        slotMeter[s].reset();
    }
    if (pool != nullptr && rackId == 0)
        pool->resetAll();
}

void FxChain::slotValues (int s, int typeKey, const float* base, const float* delta, float* values) const noexcept
{
    // The plain values by schema row, what the module reads. A route adds to the knob position of the pool parameter: its table entry has the scale of the knob (log, level, power).
    const FxInstanceKeys& keys = fxInstanceKeys (s);
    const FxTypeDescriptor& d = fxTypeDescriptor (typeKey);
    const ParamInfo* const ptbl = paramTable();
    for (int k = 0; k < d.count; ++k)
    {
        const int pk = keys.p[k];
        const float dval = delta != nullptr ? delta[pk] : 0.0f;
        if (typeKey == kFxTypeFilter && k == fxIndex().filterCutoff && dval != 0.0f)
        {
            const ParamInfo& cutoff = *fxInstanceSource (typeKey, k);
            const float hz = fxInstancePlain (typeKey, k, base[pk]);
            values[k] = std::clamp (hz * semitonesToRatio (kFxFilterCutoffSpan * dval), cutoff.min, cutoff.max);
            continue;
        }
        const float norm = clamp01 (dval == 0.0f ? base[pk] : modulatedValue (ptbl[static_cast<size_t> (pk)], destLawOf (static_cast<size_t> (pk)), base[pk], dval));
        values[k] = fxInstancePlain (typeKey, k, norm);
    }
}

void FxChain::configureSlot (int s, const float* base, const float* delta, const FxFrame& frame, uint32_t fxMask) noexcept
{
    FxPool::Slot& sl = pool->slot (s);
    const FxInstanceKeys& keys = fxInstanceKeys (s);
    const int typeKey = std::clamp (static_cast<int> (base[keys.type] + 0.5f), 0, kNumFxInstanceTypes - 1);
    slotType[s] = typeKey;
    slotOn[s] = base[keys.on] >= 0.5f;
    slotRack[s] = std::clamp (static_cast<int> (base[keys.rack] + 0.5f), 0, kNumFxRacks - 1);
    slotOrder[s] = std::clamp (static_cast<int> (base[keys.order] + 0.5f), 0, kFxOrderMax);
    const int splitter = splitterOfRack (slotRack[s]);   // the slot sits in a band of this one
    slotMine[s] = (splitter < 0 ? slotRack[s] : splitRack[splitter]) == rackId;
    if (!slotMine[s])
    {
        slotBypassed[s] = false;
        return;
    }
    const bool delayed = typeKey == kFxTypeDistortion; // its transport stays when it is bypassed
    if (delayed && !sl.delayedDry)
    {
        for (auto& side : sl.dryHistory) std::fill_n (side, Distortion::kLatency, 0.0f);
        sl.dryPos = 0;
        sl.dryStarted = false;
    }
    sl.delayedDry = delayed;
    // a slot without a type that is not running, not fading, has nothing waiting to be taken over and has no makeup state: everything below would find nothing to do (no module to
    // take over, `want` and `prevRunning` both null, no bypass, the makeup state already at rest), so the atomic exchange and the rest are left out
    if (typeKey == 0 && sl.running == nullptr && !sl.fading && sl.pending.load (std::memory_order_acquire) == nullptr && (sl.cur == nullptr || sl.curType != typeKey)
        && !slotMakeupSeen[s] && slotMakeupNow[s] == 1.0f && slotMakeupPrev[s] == 1.0f)
    {
        slotBypassed[s] = false;
        return;
    }
    // the module the audio thread works with: take over a freshly created one once the parameters name its type. While a preset change is staged they are still those of the old
    // preset: its effects sound on until the swap
    FxModule* prevRunning = sl.running;
    if (FxModule* fresh = sl.pending.exchange (nullptr, std::memory_order_acq_rel))
    {
        pool->retire (sl, sl.next);
        sl.next = fresh;
    }
    if (sl.next != nullptr && sl.next->typeKey == typeKey)
    {
        FxModule* fresh = sl.next;
        sl.next = nullptr;
        const int t = fresh->typeKey;
        if (sl.cur != nullptr && sl.cur != prevRunning && sl.cur != sl.from)
            pool->retire (sl, sl.cur); // the old module was not sounding: it can go
        sl.cur = fresh;
        sl.curType = t;
        sl.running = nullptr;
    }
    const bool maskOk = typeKey > 0 && (fxMask & (1u << (typeKey - 1))) != 0 && (overSlots & (1u << s)) == 0; // (the FX budget bypasses an instance like the mask does)
    const bool reached = splitter < 0 || splitOn[splitter];   // in the band of a splitter that is off nothing runs
    const bool shouldRun = slotOn[s] && reached && maskOk && sl.cur != nullptr && sl.curType == typeKey;
    FxModule* want = shouldRun ? sl.cur : nullptr;
    if (want != prevRunning)
    {
        // linear 10 ms crossfade from the module that sounded (nullptr: the dry input) to the new one; a change within the previous fade drops the earlier outgoing module at once
        if (sl.fading && sl.from != nullptr && sl.from != prevRunning && sl.from != sl.cur)
            pool->retire (sl, sl.from);
        sl.from = prevRunning;
        sl.fading = true;
        sl.fadePos = 0;
        sl.fadeLen = std::max (1, static_cast<int> (sr * 0.01));
        if (want != nullptr)
            want->resetIfConfigured();
        sl.running = want;
    }
    // an effect of the slot that is on but bypassed by the mask leaves its loudness behind (Quality::fxMakeup)
    const bool bypass = frame.makeup && slotOn[s] && reached && !maskOk && sl.cur != nullptr && sl.curType == typeKey && sl.cur->hasMakeup();
    slotBypassed[s] = bypass;
    if (sl.running != nullptr || bypass)
    {
        float values[kFxInstanceParams] = {};
        slotValues (s, typeKey, base, delta, values);
        if (sl.running != nullptr)
        {
            FxFrame f = frame;
            f.sampleRate = sr;
            sl.running->update (f, values);
        }
        else
        {
            slotMakeupPrev[s] = slotMakeupNow[s];
            slotMeter[s].endPeriod (frame.period);
            float g, pw, co;
            sl.cur->makeup (frame, values, slotMeter[s].desc(), g, pw, co);
            slotMakeupPow[s] = pw;
            slotMakeupCoh[s] = co;
            stepMakeup (g, slotMakeupSeen[s], slotMakeupPrev[s], slotMakeupNow[s], frame);
        }
    }
    if (!bypass)
    {
        slotMakeupSeen[s] = false;
        slotMakeupPrev[s] = slotMakeupNow[s] = 1.0f;
    }
}

void FxChain::stepMakeup (float target, bool& seen, float& prev, float& now, const FxFrame& frame) const noexcept
{
    target = std::clamp (target, 0.03f, 16.0f); // -30 .. +24 dB: a model that is far off must not silence or blow up the sound
    if (!seen)
    {
        prev = 1.0f; // the effect has just been bypassed (a preset load, a mask change): the gain comes in across one control period
        now = target;
        seen = true;
    }
    else if (frame.noSmoothing)
        prev = now = target;
    else
    {
        // 20 ms: a knob that moves the model's inputs, the build of an impulse that comes in late (the constant is made again only when the period or the rate changes)
        if (smoothPeriod != frame.period || smoothRate != sr)
        {
            smoothStep = 1.0f - std::exp (-static_cast<float> (frame.period) / (0.02f * static_cast<float> (sr)));
            smoothPeriod = frame.period;
            smoothRate = sr;
        }
        now += (target - now) * smoothStep;
    }
}

template <typename PlanT>
static bool plansReordered (const PlanT& prev, const PlanT& next) noexcept
{
    constexpr int kIndices = FxPool::kSlots; // there are fewer splitters than slots
    int prevPos[2][kIndices]; // [splitter or slot][index]
    for (int p = 0; p < 2; ++p)
        for (int i = 0; i < kIndices; ++i)
            prevPos[p][i] = -1;
    for (int i = 0; i < prev.count; ++i)
        if (!prev.item[static_cast<size_t> (i)].bypass)
            prevPos[prev.item[static_cast<size_t> (i)].pool ? 1 : 0][prev.item[static_cast<size_t> (i)].index] = i;
    int lastSeen = -1;
    int shared = 0;
    for (int i = 0; i < next.count; ++i)
    {
        const auto& it = next.item[static_cast<size_t> (i)];
        if (it.bypass)
            continue;
        const int p = prevPos[it.pool ? 1 : 0][it.index];
        if (p < 0)
            continue;
        ++shared;
        if (p < lastSeen && shared >= 2)
            return true;
        lastSeen = p;
    }
    return false;
}

void FxChain::buildPlan() noexcept
{
    for (auto& p : pendingPlan)
        p.count = 0;
    auto add = [&] (int rack, bool isPool, int index, int key, bool bypass = false)
    {
        Plan& p = pendingPlan[static_cast<size_t> (rack)];
        if (p.count >= kMaxRackItems)
            return;
        Item it { isPool, index, key, bypass };
        int at = p.count;
        // stable insertion: ascending key; on a tie a splitter first, then the slots by number
        while (at > 0)
        {
            const Item& prev = p.item[static_cast<size_t> (at - 1)];
            const bool before = it.key < prev.key || (it.key == prev.key && !it.pool && prev.pool);
            if (!before)
                break;
            p.item[static_cast<size_t> (at)] = prev;
            --at;
        }
        p.item[static_cast<size_t> (at)] = it;
        ++p.count;
    };
    for (int s = 0; s < kNumFxSplitters; ++s)
    {
        if (splitOn[s])
            add (splitRack[s], false, s, splitOrder[s]);
        else if (splitFadeOut[s])
            add (splitFadeRack[s], false, s, splitOrder[s]);
    }
    if (pool != nullptr)
        for (int s = 0; s < FxPool::kSlots; ++s)
        {
            if (slotMine[s] && (pool->slot (s).running != nullptr || pool->slot (s).fading || pool->slot (s).delayedDry))
                add (slotRack[s], true, s, slotOrder[s]);
            else if (slotMine[s] && slotBypassed[s])
                add (slotRack[s], true, s, slotOrder[s], true);
        }
}

void FxChain::update (const float* base, const float* delta, const FxFrame& frame, uint32_t fxMask, bool inputsSame) noexcept
{
    SB_SECTION (sections::fxUpdate);
    if (inputsSame && idleSettled >= 2 && !active && (pool == nullptr || !pool->anyPending()))
    {
        configured = false; // nothing is on, nothing changed, and the bookkeeping below has already reached its fixed point
        return;
    }
    // The derivation below (which splitters are on and where, the pool slots, the splitter settings, the plan of the racks, the latency delays, the echo scan) is a function of the
    // parameters, the modulation, the mask, the budget and a few fields of the frame, and of state that is quiet when no slot fades or is bypassed and no splitter is on. After two periods in a row
    // with the same inputs it has reached its fixed point (the level gains' previous value equals the current one), and it is not redone.
    DerivedKey key;
    key.mask = fxMask;
    key.overSlots = overSlots;
    key.period = frame.period;
    key.makeup = frame.makeup;
    key.noSmoothing = frame.noSmoothing;
    key.rate = sr;
    const bool keySame = derivedKeyValid && key == derivedKey;
    if (inputsSame && keySame && derivedSettled >= 2 && !derivedBusy && (pool == nullptr || !pool->anyPending()))
    {
        // the modules' own update () runs every period: it reads the song position, the last note and the note counter
        if (pool != nullptr)
            for (int s = 0; s < FxPool::kSlots; ++s)
                if (slotMine[s] && pool->slot (s).running != nullptr)
                {
                    float values[kFxInstanceParams] = {};
                    slotValues (s, slotType[s], base, delta, values);
                    FxFrame f = frame;
                    f.sampleRate = sr;
                    pool->slot (s).running->update (f, values);
                }
        // a latency can follow the content or the quality, so it is compared here: the engine derives the latency plan again only when it moved
        const bool latencyMoved = refreshLatencyKey();
        configured = latencyMoved || !latencyKeyOn;
        idleSettled = (inputsSame && !active) ? idleSettled + 1 : 0;
        return;
    }
    configured = true;
    const FxIndex& f = fxIndex();
    period = frame.period;
    active = false;
    bool wasOn[kNumFxSplitters] = {};
    // the splitters: they only sit in a bus, and run in the chain of their rack
    for (int s = 0; s < kNumFxSplitters; ++s)
    {
        const int r = static_cast<int> (base[f.rack[s]] + 0.5f);
        splitRack[s] = r >= 0 && r < kNumBusRacks ? r : 0;
        splitOrder[s] = std::clamp (static_cast<int> (base[f.order[s]] + 0.5f), 0, kFxOrderMax);
        splitOn[s] = base[f.on[s]] >= 0.5f && (fxMask & (1u << (kNumFxInstanceTypes - 1 + s))) != 0 && splitRack[s] == rackId;
        levelGainPrev[s] = levelGain[s];
        // the power of ten is made again only when the dB value changed (the exact bits; a splitter that is off is looked at every period too)
        const float db = modValue (base, delta, f.level[s]);
        if (!levelKeyValid[s] || std::memcmp (&db, &levelDbKey[s], 4) != 0)
        {
            levelGainKey[s] = dbToGain (db);
            levelDbKey[s] = db;
            levelKeyValid[s] = true;
        }
        levelGain[s] = levelGainKey[s];
        active = active || splitOn[s];
        // turning off fades out over 10 ms
        wasOn[s] = splitPrevOn[s];
        if (splitOn[s])
        {
            splitFadeOut[s] = false;
            splitFadeRack[s] = splitRack[s];
        }
        else if (splitPrevOn[s] && !frame.noSmoothing)
        {
            splitFadeOut[s] = true;
            splitFadePos[s] = 0;
            splitFadeLen[s] = std::max (1, static_cast<int> (sr * 0.01));
        }
        if (splitFadeOut[s])
            active = true;
        splitPrevOn[s] = splitOn[s];
    }
    // the pool
    if (pool != nullptr)
        for (int s = 0; s < FxPool::kSlots; ++s)
        {
            configureSlot (s, base, delta, frame, fxMask);
            if (slotMine[s] && (pool->slot (s).running != nullptr || pool->slot (s).fading || pool->slot (s).delayedDry || slotBypassed[s]))
                active = true;
        }
    // the band switches of the splitters that are on (one that fades out keeps its own); a change crossfades over the period
    for (int b = 0; b < kBands; ++b)
    {
        const int s = splitterOfRack (kNumBusRacks + b);
        if (!splitOn[s])
        {
            prevBandBypass[b] = bandBypass[b];
            continue;
        }
        const bool now = base[f.bandBypass[b]] >= 0.5f;
        prevBandBypass[b] = wasOn[s] && !frame.noSmoothing ? bandBypass[b] : now;
        bandBypass[b] = now;
    }
    if (splitOn[0])
    {
        fx::SplitterLH::Params p;
        p.enabled = true;
        p.splitFreq = modValue (base, delta, f.lhFreq);
        splitLh.setParams (p);
    }
    if (splitOn[1])
    {
        fx::SplitterLMH::Params p;
        p.enabled = true;
        p.splitFreq1 = modValue (base, delta, f.lmhFreqLow);
        p.splitFreq2 = modValue (base, delta, f.lmhFreqHigh);
        splitLmh.setParams (p);
    }
    if (splitOn[2])
    {
        fx::SplitterMS::Params p;
        p.enabled = true;
        splitMs.setParams (p);
    }
    buildPlan();
    for (int r = 0; r < kNumFxRacks; ++r)
    {
        if (!planValid[r] || frame.noSmoothing)
        {
            plan[r] = pendingPlan[r];
            planValid[r] = true;
            reorderState[r] = 0;
        }
        else if (reorderState[r] == 0)
        {
            if (plansReordered (plan[r], pendingPlan[r]))
            {
                reorderState[r] = 1;
                reorderPos[r] = 0;
                reorderLen[r] = std::max (1, static_cast<int> (sr * 0.005));
            }
            else
                plan[r] = pendingPlan[r];
        }
        else if (reorderState[r] == 2)
            plan[r] = pendingPlan[r];
        if (reorderState[r] != 0)
            active = true;
    }
    {
        const int l0 = rackLatency (3), l1 = rackLatency (4), mx = std::max (l0, l1);
        dlLh[0].set (mx - l0);
        dlLh[1].set (mx - l1);
    }
    {
        const int l0 = rackLatency (5), l1 = rackLatency (6), l2 = rackLatency (7);
        const int mx = std::max ({ l0, l1, l2 });
        dlLmh[0].set (mx - l0);
        dlLmh[1].set (mx - l1);
        dlLmh[2].set (mx - l2);
    }
    {
        const int l0 = rackLatency (8), l1 = rackLatency (9), mx = std::max (l0, l1);
        dlMs[0].set (mx - l0);
        dlMs[1].set (mx - l1);
    }
    {
        // The rack rests when it was silent for longer than any effect on it can stay silent between two sounds: the longest time its delay lines reach, whatever the knobs say now.
        double longest = 0.0;
        if (pool != nullptr)
            for (int s = 0; s < FxPool::kSlots; ++s)
                if (slotMine[s])
                {
                    const double seconds = slotType[s] == kFxTypeDelay ? 4.2       // its lines
                                         : slotType[s] == kFxTypeReverb ? 3.0      // pre-delay 2.5 s and the longest line of a network
                                         : slotType[s] == kFxTypeBode ? 5.1        // 5 s of delay
                                         : slotType[s] == kFxTypeConvolve ? 19.5 : 0.0;   // an impulse with gaps
                    longest = std::max (longest, seconds);
                }
        holdSamples = static_cast<int> ((0.5 + longest) * sr);
    }
    idleSettled = (inputsSame && !active) ? idleSettled + 1 : 0;
    // the derivation is settled once it ran twice in a row on the same inputs with nothing in the state that moves on its own: no slot that has a type, runs, fades or holds a
    // makeup, no splitter on or fading (its bands' racks and delays)
    bool busy = false;
    for (int s = 0; s < kNumFxSplitters && !busy; ++s)
        busy = splitOn[s] || splitFadeOut[s];
    for (int r = 0; r < kNumFxRacks && !busy; ++r)
        busy = reorderState[r] != 0;
    if (pool != nullptr)
        for (int s = 0; s < FxPool::kSlots && !busy; ++s)
        {
            const FxPool::Slot& sl = pool->slot (s);
            busy = slotMine[s] && (sl.fading || slotBypassed[s] || slotMakeupSeen[s]);
        }
    derivedBusy = busy;
    derivedSettled = (inputsSame && keySame && !busy) ? derivedSettled + 1 : 0;
    derivedKey = key;
    derivedKeyValid = true;
    refreshLatencyKey();
}

bool FxChain::refreshLatencyKey() noexcept
{
    const int now = rackLatency (rackId);
    const bool moved = !latencyKeyValid || now != latencyKey;
    latencyKey = now;
    latencyKeyValid = true;
    return moved;
}

int FxChain::rackLatency (int rack) const noexcept
{
    if (rack < 0 || rack >= kNumFxRacks || (rack >= kNumBusRacks && bandBypass[rack - kNumBusRacks]))
        return 0;
    int sum = 0;
    const Plan& p = plan[static_cast<size_t> (rack)];
    for (int i = 0; i < p.count; ++i)
    {
        const Item& it = p.item[static_cast<size_t> (i)];
        if (it.bypass)
            continue; // the gain of a bypassed effect has no latency
        if (it.pool)
        {
            const FxPool::Slot& sl = pool->slot (it.index);
            if (sl.running != nullptr)
                sum += sl.running->latency();
            else if (sl.delayedDry)
                sum += Distortion::kLatency;
        }
        else if (it.index == 0)
            sum += std::max (rackLatency (3), rackLatency (4));
        else if (it.index == 1)
            sum += std::max ({ rackLatency (5), rackLatency (6), rackLatency (7) });
        else
            sum += std::max (rackLatency (8), rackLatency (9));
    }
    return rack == rackId ? sum + latencyOffsetForTest : sum;
}

void FxChain::resetSplitter (int s, float* l, float* r, int n) noexcept
{
    std::fill (l, l + n, 0.0f);
    std::fill (r, r + n, 0.0f);
    if (s == 0) { splitLh.reset(); for (auto& d : dlLh) d.clear(); }
    else if (s == 1) { splitLmh.reset(); for (auto& d : dlLmh) d.clear(); }
    else { splitMs.reset(); for (auto& d : dlMs) d.clear(); }
}

void FxChain::runSplitter (int s, float* l, float* r, int n, int t0, int depth) noexcept
{
    SB_SECTION (sections::fxSplitters);
    float splitDryL[kControlPeriod], splitDryR[kControlPeriod];
    if (splitFadeOut[s])
    {
        std::copy (l, l + n, splitDryL);
        std::copy (r, r + n, splitDryR);
    }
    const float invP = 1.0f / static_cast<float> (period);
    // a bypassed band passes dry (with the delay of the slowest band), its effects are skipped
    auto runBand = [&] (int rack, float* bl, float* br, IntDelay& dl) noexcept
    {
        const bool now = bandBypass[rack - kNumBusRacks], was = prevBandBypass[rack - kNumBusRacks];
        if (now && was)
            idleRack (rack, n, depth + 1);
        else if (now == was)
            runRack (rack, bl, br, n, t0, depth + 1);
        else
        {
            float dryL[kControlPeriod], dryR[kControlPeriod];
            std::copy (bl, bl + n, dryL);
            std::copy (br, br + n, dryR);
            runRack (rack, bl, br, n, t0, depth + 1);
            for (int i = 0; i < n; ++i)
            {
                const float t = clamp01 (static_cast<float> (t0 + i + 1) * invP);
                const float wet = now ? 1.0f - t : t;
                bl[i] = dryL[i] + (bl[i] - dryL[i]) * wet;
                br[i] = dryR[i] + (br[i] - dryR[i]) * wet;
            }
        }
        dl.process (bl, br, n);
    };
    // a NaN or an infinity at the input would stay in the crossover filters (the band racks reset their own modules and hide it from the merge): clean state and a silent block
    if (!finiteBlock (l, r, n))
    {
        resetSplitter (s, l, r, n);
        std::fill (splitDryL, splitDryL + n, 0.0f);
        std::fill (splitDryR, splitDryR + n, 0.0f);
    }
    switch (s)
    {
        case 0: // L/H: the bands run through their racks (3 low, 4 high) and are summed again
        {
            float bl[2][kControlPeriod], br[2][kControlPeriod];
            splitLh.split (l, r, bl[0], br[0], bl[1], br[1], n);
            runBand (3, bl[0], br[0], dlLh[0]);
            runBand (4, bl[1], br[1], dlLh[1]);
            splitLh.merge (bl[0], br[0], bl[1], br[1], l, r, n);
            break;
        }
        case 1:
        {
            float bl[3][kControlPeriod], br[3][kControlPeriod];
            splitLmh.split (l, r, bl[0], br[0], bl[1], br[1], bl[2], br[2], n);
            runBand (5, bl[0], br[0], dlLmh[0]);
            runBand (6, bl[1], br[1], dlLmh[1]);
            runBand (7, bl[2], br[2], dlLmh[2]);
            splitLmh.merge (bl[0], br[0], bl[1], br[1], bl[2], br[2], l, r, n);
            break;
        }
        default:
        {
            float bl[2][kControlPeriod], br[2][kControlPeriod];
            splitMs.split (l, r, bl[0], br[0], bl[1], br[1], n);
            runBand (8, bl[0], br[0], dlMs[0]);
            runBand (9, bl[1], br[1], dlMs[1]);
            splitMs.merge (bl[0], br[0], bl[1], br[1], l, r, n);
            break;
        }
    }
    if (!finiteBlock (l, r, n))
        resetSplitter (s, l, r, n);   // a splitter's own filters produced a NaN or an infinity
    if (levelGain[s] != 1.0f || levelGainPrev[s] != 1.0f)
    {
        if (levelGainPrev[s] == levelGain[s])
        {
            const float g = levelGain[s];
            for (int i = 0; i < n; ++i)
            {
                l[i] *= g;
                r[i] *= g;
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = lerp (levelGainPrev[s], levelGain[s], static_cast<float> (t0 + i + 1) * invP);
                l[i] *= g;
                r[i] *= g;
            }
        }
    }
    if (splitFadeOut[s])
    {
        const float inv = 1.0f / static_cast<float> (splitFadeLen[s]);
        for (int i = 0; i < n; ++i)
        {
            const float t = clamp01 (static_cast<float> (splitFadePos[s] + i + 1) * inv);
            l[i] = l[i] * (1.0f - t) + splitDryL[i] * t;
            r[i] = r[i] * (1.0f - t) + splitDryR[i] * t;
        }
        splitFadePos[s] += n;
        if (splitFadePos[s] >= splitFadeLen[s])
            splitFadeOut[s] = false;
    }
}

bool FxChain::busMakeup (float& power, float& coherent, float& amplitude) const noexcept
{
    const Plan& p = plan[static_cast<size_t> (rackId)];
    bool any = false;
    power = coherent = amplitude = 1.0f;
    for (int i = 0; i < p.count; ++i)
    {
        const Item& it = p.item[static_cast<size_t> (i)];
        if (!it.bypass)
            continue;
        any = true;
        power *= slotMakeupPow[it.index];
        coherent *= slotMakeupCoh[it.index];
        amplitude *= slotMakeupNow[it.index];
    }
    return any;
}

void FxChain::runMakeup (float prev, float now, float* l, float* r, int n, int t0, makeup::ProgramMeter& meter) noexcept
{
    meter.accumulate (l, r, n); // the input of the gain: the program the effect would have seen
    if (prev == 1.0f && now == 1.0f)
        return;
    if (prev == now)
    {
        for (int i = 0; i < n; ++i)
        {
            l[i] *= now;
            r[i] *= now;
        }
        return;
    }
    const float invP = 1.0f / static_cast<float> (period);
    for (int i = 0; i < n; ++i)
    {
        const float g = lerp (prev, now, static_cast<float> (t0 + i + 1) * invP);
        l[i] *= g;
        r[i] *= g;
    }
}

/** A slot: a linear 10 ms crossfade between the outgoing and the incoming module (nullptr = the dry input), both fed with the same input. */
void FxChain::runSlot (int s, float* l, float* r, int n, int t0) noexcept
{
    SB_SECTION (sections::fxPool);
    FxPool::Slot& sl = pool->slot (s);
    auto runOne = [&] (FxModule* m, float* a, float* b)
    {
        SB_SECTION (static_cast<sections::Id> (sections::fxModule0 + m->moduleIndex()));
        m->process (a, b, n, t0, period);
        if (!finiteBlock (a, b, n))
        {
            std::fill (a, a + n, 0.0f);
            std::fill (b, b + n, 0.0f);
            m->reset();
        }
    };
    if (!sl.fading)
    {
        if (sl.delayedDry)
            sl.clockDry (l, r, sl.running ? nullptr : l, sl.running ? nullptr : r, n);
        if (sl.running != nullptr)
            runOne (sl.running, l, r);
        return;
    }
    float* fa = scratchA[0];
    float* fb = scratchA[1];
    float* ta = scratchB[0];
    float* tb = scratchB[1];
    std::copy (l, l + n, fa);
    std::copy (r, r + n, fb);
    std::copy (l, l + n, ta);
    std::copy (r, r + n, tb);
    if (sl.delayedDry)
        sl.clockDry (l, r, !sl.from ? fa : !sl.running ? ta : nullptr, !sl.from ? fb : !sl.running ? tb : nullptr, n);
    if (sl.from != nullptr)
        runOne (sl.from, fa, fb);
    if (sl.running != nullptr)
        runOne (sl.running, ta, tb);
    const float inv = 1.0f / static_cast<float> (sl.fadeLen);
    for (int i = 0; i < n; ++i)
    {
        const float t = clamp01 (static_cast<float> (sl.fadePos + i + 1) * inv);
        l[i] = fa[i] * (1.0f - t) + ta[i] * t;
        r[i] = fb[i] * (1.0f - t) + tb[i] * t;
    }
    sl.fadePos += n;
    if (sl.fadePos >= sl.fadeLen)
    {
        sl.fading = false;
        if (sl.from != nullptr && sl.from != sl.cur)
            pool->retire (sl, sl.from);
        sl.from = nullptr;
    }
}

/** The slots and splitters of one rack in the order of their order values. */
void FxChain::runRack (int rack, float* l, float* r, int n, int t0, int depth) noexcept
{
    if (depth > 2)
        return;
    const Plan& p = plan[static_cast<size_t> (rack)];
    const bool clock = depth == 0 && rack == rackId; // the imported rack clock follows the units of the main rack only
    int lastOut[kMaxRackItems];
    for (int& v : lastOut)
        v = -1;
    for (int i = 0; i < p.count; ++i)
    {
        const Item& it = p.item[static_cast<size_t> (i)];
        if (clock && !it.bypass && it.pool && pool->slot (it.index).running != nullptr)
            pool->slot (it.index).running->rackAwakeSamples = awakeBehind[i];
        if (it.bypass)
        {
            const bool defer = busDeferred && rack == rackId && depth == 0; // the engine applies the gain of a bus rack (busMakeup)
            runMakeup (defer ? 1.0f : slotMakeupPrev[it.index], defer ? 1.0f : slotMakeupNow[it.index], l, r, n, t0, slotMeter[it.index]);
        }
        else if (it.pool)
            runSlot (it.index, l, r, n, t0);
        else
            runSplitter (it.index, l, r, n, t0, depth);
        if (clock && !it.bypass)
            lastOut[i] = lastAboveRest (l, r, n);
    }
    if (clock)
    {
        const int hold = static_cast<int> (kRackHoldSec * static_cast<float> (sr));
        int later = -1; // the last sample of this block with signal above the rest level at the output of a unit behind the place i
        for (int i = p.count - 1; i >= 0; --i)
        {
            awakeBehind[i] = later >= 0 ? std::max (0, hold - (n - later)) : std::max (0, awakeBehind[i] - n);
            later = std::max (later, lastOut[i]);
        }
    }
    const int rState = reorderState[rack];
    if (rState != 0)
    {
        const float inv = 1.0f / static_cast<float> (reorderLen[rack]);
        if (rState == 1)
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = 1.0f - clamp01 (static_cast<float> (reorderPos[rack] + i + 1) * inv);
                l[i] *= g;
                r[i] *= g;
            }
            reorderPos[rack] += n;
            if (reorderPos[rack] >= reorderLen[rack])
            {
                plan[rack] = pendingPlan[rack];
                reorderState[rack] = 2;
                reorderPos[rack] = 0;
            }
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = clamp01 (static_cast<float> (reorderPos[rack] + i + 1) * inv);
                l[i] *= g;
                r[i] *= g;
            }
            reorderPos[rack] += n;
            if (reorderPos[rack] >= reorderLen[rack])
                reorderState[rack] = 0;
        }
    }
}

void FxChain::idleRack (int rack, int n, int depth) noexcept
{
    if (depth > 2)
        return;
    const Plan& p = plan[static_cast<size_t> (rack)];
    for (int i = 0; i < p.count; ++i)
    {
        const Item& it = p.item[static_cast<size_t> (i)];
        if (it.bypass)
            continue;
        if (it.pool)
        {
            auto& sl = pool->slot (it.index);
            if (sl.delayedDry) sl.clockDry (nullptr, nullptr, nullptr, nullptr, std::min (n, Distortion::kLatency));
            if (sl.running) sl.running->idleAdvance (n);
        }
        else if (it.index == 0)
            idleRack (3, n, depth + 1), idleRack (4, n, depth + 1);
        else if (it.index == 1)
            idleRack (5, n, depth + 1), idleRack (6, n, depth + 1), idleRack (7, n, depth + 1);
        else
            idleRack (8, n, depth + 1), idleRack (9, n, depth + 1);
    }
}

int FxChain::lastAboveRest (const float* l, const float* r, int n) const noexcept
{
    for (int i = n - 1; i >= 0; --i)
        if (std::max (std::fabs (l[i]), std::fabs (r[i])) > kRackRestLevel)
            return i;
    return -1;
}

void FxChain::process (float* l, float* r, int n, int t0) noexcept
{
    if (!active)
    {
        asleepNow = false;
        return;
    }
    if (!silentSkip)
    {
        asleepNow = false;
        runRack (rackId, l, r, n, t0, 0);
        return;
    }
    const float peakIn = peak::peakAbsPair (l, r, n);
    bool settling = false; // a crossfade of a slot, a fade out of a splitter or a reorder in progress needs every block
    for (int s = 0; s < kNumFxSplitters && !settling; ++s)
        settling = splitFadeOut[s];
    for (int r = 0; r < kNumFxRacks && !settling; ++r)
        settling = reorderState[r] != 0;
    if (pool != nullptr)
        for (int s = 0; s < FxPool::kSlots && !settling; ++s)
            settling = slotMine[s] && pool->slot (s).fading;
    if (peakIn == 0.0f && !settling && quietRun >= holdSamples)
    {
        idleRack (rackId, n, 0); // the input is zero, the output would be below -120 dBFS: it stays as it is (zero)
        asleepNow = true;
        return;
    }
    asleepNow = false;
    runRack (rackId, l, r, n, t0, 0);
    const float peakOut = peak::peakAbsPair (l, r, n);
    quietRun = (peakIn == 0.0f && peakOut < 1.0e-6f) ? std::min (quietRun + n, holdSamples + kControlPeriod) : 0;
}
} // namespace synth
} // namespace synthyboy
