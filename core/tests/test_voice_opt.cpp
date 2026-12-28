// SynthyBoy - engine tests: curves and polarity of the modulation matrix, cutoff modulation and key tracking of the voice filters, the source meters of the mixer.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "osc/wavetable_bank.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/modulation.h"
#include "synthyboy/params.h"
#include "synthyboy/preset.h"
#include "synthyboy/readout.h"
#include "synthyboy/user_content.h"
#include "voice/param_index.h"
#include "voice/voice.h"
#include "matrix/mod_matrix.h"
#include "fp_flush_mode.h"
#include "test_runner.h"

namespace synthyboy
{
namespace synth
{
/** Reads the state of a voice (friend of Voice): 0 when two voices are the same in everything their future output and their display depend on, else the number of the first field that differs. */
struct VoiceOptTest
{
    static bool same (const void* a, const void* b, size_t n) { return std::memcmp (a, b, n) == 0; }
    /** The sources and the output of the LFOs in `ignoreLfo` (bit l = LFO l + 1) are not compared: nothing reads them (no slot), only a display, and a voice that is not the newest does not make them. */
    static bool sameSources (const float* x, const float* y, uint32_t ignoreLfo)
    {
        for (int i = 0; i < kNumSourceIds; ++i)
        {
            bool skip = false;
            for (int l = 0; l < 10; ++l)
                skip = skip || (((ignoreLfo >> l) & 1u) != 0 && srcLfo (l) == i);
            if (!skip && std::memcmp (x + i, y + i, sizeof (float)) != 0)
                return false;
        }
        return true;
    }
    static int diff (const Voice& a, const Voice& b, uint32_t ignoreLfo = 0)
    {
        if (a.active != b.active || a.released != b.released) return 1;
        if (!a.active)
            return 0;
        if (!sameSources (a.src, b.src, ignoreLfo)) return 2;
        if (!sameSources (a.srcR, b.srcR, ignoreLfo)) return 3;
        if (!same (a.envOut, b.envOut, sizeof a.envOut)) return 4;
        for (int e = 0; e < 6; ++e)
        {
            const Envelope& x = a.env[e];
            const Envelope& y = b.env[e];
            const double px = x.stageSeconds(), py = y.stageSeconds();
            const float vx = x.current(), vy = y.current();
            if (x.fineStage() != y.fineStage() || x.held() != y.held() || !same (&px, &py, sizeof px) || !same (&vx, &vy, sizeof vx)) return 5;
            const float fx = x.fineFraction (1.0f), fy = y.fineFraction (1.0f);
            if (!same (&fx, &fy, sizeof fx)) return 6;
        }
        if (!same (a.envLen, b.envLen, sizeof a.envLen)) return 7;
        if (!same (a.envRetrig, b.envRetrig, sizeof a.envRetrig)) return 8;
        for (int l = 0; l < 10; ++l)
        {
            if (((ignoreLfo >> l) & 1u) != 0)
                continue;
            if (!same (a.lfoOut + l, b.lfoOut + l, 4) || !same (a.lfoOutR + l, b.lfoOutR + l, 4)) return 9;
            if (!same (a.lfoSmoothL + l, b.lfoSmoothL + l, 4) || !same (a.lfoSmoothR + l, b.lfoSmoothR + l, 4)) return 10;
        }
        if (!same (a.lfoAge, b.lfoAge, sizeof a.lfoAge) || !same (a.lfoReadPos, b.lfoReadPos, sizeof a.lfoReadPos)) return 11;
        for (int l = 0; l < 10; ++l)
            if (!same (&a.lfoCore[l].offset, &b.lfoCore[l].offset, 4) || !same (&a.lfoCore[l].age, &b.lfoCore[l].age, 4)) return 12;
        if (!same (a.rlfoOut, b.rlfoOut, sizeof a.rlfoOut) || !same (a.rlfoOutR, b.rlfoOutR, sizeof a.rlfoOutR)) return 13;
        if (a.mod.size() != b.mod.size() || !same (a.mod.data(), b.mod.data(), a.mod.size() * 4)) return 14;
        if (!same (a.modR.data(), b.modR.data(), a.modR.size() * 4)) return 15;
        if (a.padCutTouched != b.padCutTouched) return 16;
        for (int o = 0; o < 4; ++o)
            if (a.oscOn[o] != b.oscOn[o] || a.oscWarpOnly[o] != b.oscWarpOnly[o] || (a.oscOn[o] && !same (&a.oscTick[o], &b.oscTick[o], sizeof (OscTick)))) return 17;
        if (!same (a.pitchTap, b.pitchTap, sizeof a.pitchTap) || !same (a.pitchTapOn, b.pitchTapOn, sizeof a.pitchTapOn)) return 19;
        for (int f = 0; f < 2; ++f)
        {
            if (a.filtOn[f] != b.filtOn[f])
                return 20;
            if (a.filtOn[f])
            {
                const FilterSettings& x = a.filtSet[f];
                const FilterSettings& y = b.filtSet[f];
                if (x.model != y.model || x.style != y.style || !same (&x.cutoffHz, &y.cutoffHz, 24)
                    || x.clean != y.clean || x.noSmoothing != y.noSmoothing || x.fast != y.fast || x.scalarOnly != y.scalarOnly
                    || !same (&x.cutoffHzR, &y.cutoffHzR, 36))
                    return 20;
            }
        }
        if (!same (a.filtLevel, b.filtLevel, sizeof a.filtLevel) || !same (a.filtLevelPrev, b.filtLevelPrev, sizeof a.filtLevelPrev)) return 21;
        if (!same (&a.ampCur, &b.ampCur, 4) || !same (&a.ampPrev, &b.ampPrev, 4) || !same (&a.velGain, &b.velGain, 4)) return 22;
        if (!same (&a.noiseGain, &b.noiseGain, 4) || a.noiseCh.on != b.noiseCh.on) return 23;
        // field by field: VoiceCtl ends in bool mask[5] and 3 bytes of padding that nobody writes (a memcmp of the whole struct compared heap garbage and failed with 3 bytes 0 vs 53, 44, 34)
        if (!same (&a.vc.pan, &b.vc.pan, 4) || !same (&a.vc.detuneSemis, &b.vc.detuneSemis, 4) || !same (&a.vc.cutoffSemis, &b.vc.cutoffSemis, 4) || !same (&a.vc.envFactor, &b.vc.envFactor, 4)
            || !same (&a.vc.lfoFactor, &b.vc.lfoFactor, 4) || !same (&a.vc.mod1, &b.vc.mod1, 4) || !same (&a.vc.mod2, &b.vc.mod2, 4) || !same (&a.vc.index, &b.vc.index, 4)
            || !same (a.vc.mask, b.vc.mask, sizeof a.vc.mask))
            return 24;
        if (!same (a.extMono, b.extMono, sizeof a.extMono) || !same (a.oscMono, b.oscMono, sizeof a.oscMono)) return 25;
        if (!same (a.srcLevel, b.srcLevel, sizeof a.srcLevel)) return 26;
        if (!same (a.lastBusL, b.lastBusL, sizeof a.lastBusL) || !same (a.lastBusR, b.lastBusR, sizeof a.lastBusR)) return 27;
        return 0;
    }
    /** 0 when two parts are the same field for field (the library keys only where both hold them), else the number of the first field that differs. */
    static int partDiff (const Voice::OscPart& x, const Voice::OscPart& y)
    {
        int n = 0;
#define SB_SAME(f) do { ++n; if (std::memcmp (&x.f, &y.f, sizeof x.f) != 0) return n; } while (0)
        SB_SAME (dest); SB_SAME (wtChoice); SB_SAME (pmode); SB_SAME (ratioSrc); SB_SAME (transposeSnap); SB_SAME (voicesRaw); SB_SAME (stack); SB_SAME (stackRepeat); SB_SAME (mode);
        SB_SAME (law); SB_SAME (morphType); SB_SAME (remapSlot); SB_SAME (warp); SB_SAME (blend); SB_SAME (send); SB_SAME (fixedNote); SB_SAME (coarseSemis); SB_SAME (transpose);
        SB_SAME (tune001); SB_SAME (frame); SB_SAME (frameSpread); SB_SAME (level); SB_SAME (pan); SB_SAME (panRight); SB_SAME (detuneSemis); SB_SAME (curve);
        SB_SAME (spread); SB_SAME (uniBlend); SB_SAME (morphAmount); SB_SAME (morphSpread); SB_SAME (remapRise); SB_SAME (remapFall); SB_SAME (warpAmount); SB_SAME (warpPhase);
        SB_SAME (warpSpread); SB_SAME (envSel); SB_SAME (track); SB_SAME (bendTrack); SB_SAME (smooth); SB_SAME (remapOn);
#undef SB_SAME
        if (x.libValid && y.libValid && std::memcmp (x.libV, y.libV, sizeof x.libV) != 0)
            return 100;
        return 0;
    }
    /** What `v` kept of oscillator o against the whole part read again from every key now (what the reference reads every period): 0 when the same. */
    static int oscPartVsWhole (Voice& v, int o)
    {
        Voice::OscPart whole;
        v.fillOscPart (o, whole, kOfAll);
        return partDiff (v.oscPart[o], whole);
    }
    static uint32_t lfoSkippedMask (const Voice& v) { return v.lfoSkipped; }
    static bool classicAmpFiltered (const Voice& v) { return v.classicAmpFiltered; }
};
} // namespace synth
} // namespace synthyboy

using namespace synthyboy;
using namespace synthyboy::synth;

TEST (modulation_matrix_curves_and_polarity)
{
    auto base = ParamValues::defaults();
    const auto& indices = paramIndex();
    const auto& slot = indices.slot[0];
    const int dest = indices.filter[0].cutoff;
    base.plain[slot.source] = static_cast<float> (kSrcMacro1);
    base.plain[slot.destination] = static_cast<float> (modDestinationChoiceOf (dest));
    base.plain[slot.amount] = 100.0f;

    ModMatrix matrix;
    std::array<float, kNumSourceIds> source = {};
    std::vector<float> delta (paramCount(), 0.0f);
    int touched[kNumModSlots] = {}, count = 0;
    EvalContext context;
    context.src = source.data();
    context.delta = delta.data();
    context.touched = touched;
    context.numTouched = &count;
    context.maxTouched = kNumModSlots;
    auto read = [&] (const VoiceContent* content = nullptr)
    {
        matrix.setContent (content);
        matrix.compile (base.plain);
        delta[dest] = 0.0f;
        count = 0;
        matrix.evaluate (context);
        return delta[dest] / 136.8f; // the whole cutoff knob: 11.4 octaves
    };

    source[kSrcMacro1] = 64.0f / 127.0f;
    CHECK_NEAR (read(), source[kSrcMacro1], 1.0e-6f);
    base.plain[slot.power] = 5.0f;
    CHECK_NEAR (read(), 0.94122f, 0.002f);
    base.plain[slot.bipolar] = 1.0f;
    CHECK_NEAR (read(), 0.44122f, 0.002f);
    base.plain[slot.bipolar] = 0.0f;
    base.plain[slot.auxSource] = kSrcMacro1 + 1;
    source[kSrcMacro1 + 1] = 32.0f / 127.0f;
    base.plain[slot.auxPower] = -5.0f;
    CHECK_NEAR (read(), 0.94122f * 0.01327f, 0.002f);
    base.plain[slot.auxInv] = 1.0f;
    CHECK_NEAR (read(), 0.94122f * (1.0f - 0.01327f), 0.002f);

    StateContent content;
    auto& curve = content.modCurves.emplace_back();
    curve.slot = 1;
    curve.points = { { 0, 0.1f }, { 1, 0.1f } };
    curve.auxPoints = { { 0, 0.8f }, { 1, 0.8f } };
    ContentHub hub;
    hub.publish (content);
    CHECK_NEAR (read (hub.acquire().content), 0.1f * (1.0f - 0.8f), 1.0e-5f);
}

TEST (voice_filter_cutoff_modulation_keeps_the_full_bipolar_span)
{
    auto base = ParamValues::defaults();
    const auto& indices = paramIndex();
    for (int i = 0; i < 2; ++i)
    {
        const auto& slot = indices.slot[i];
        base.plain[slot.source] = static_cast<float> (kSrcMacro1);
        base.plain[slot.destination] = static_cast<float> (modDestinationChoiceOf (indices.filter[i].cutoff));
        base.plain[slot.bipolar] = 1.0f;
        base.plain[slot.amount] = 100.0f;
    }

    ModMatrix matrix;
    std::array<float, kNumSourceIds> source = {};
    std::vector<float> delta (paramCount(), 0.0f);
    int touched[kNumModSlots] = {}, count = 0;
    EvalContext context;
    context.src = source.data();
    context.delta = delta.data();
    context.touched = touched;
    context.numTouched = &count;
    context.maxTouched = kNumModSlots;
    matrix.compile (base.plain);
    for (const float value : { 0.0f, 1.0f })
    {
        source[kSrcMacro1] = value;
        std::fill (delta.begin(), delta.end(), 0.0f);
        count = 0;
        matrix.evaluate (context);
        for (const auto& filter : indices.filter)
            CHECK_NEAR (delta[filter.cutoff], (value - 0.5f) * 136.8f, 1.0e-4f); // 11.4 octaves, the whole cutoff knob
    }
}


namespace
{
constexpr double kSr = 44100.0;

/** xorshift: the patches of a seed are the same on every run. */
struct Rand
{
    uint32_t s;
    explicit Rand (uint32_t seed) : s (seed * 2654435761u + 12345u) { if (s == 0) s = 1; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return static_cast<float> (next() >> 8) * (1.0f / 16777216.0f); }
    int range (int lo, int hi) { return lo + static_cast<int> (next() % static_cast<uint32_t> (hi - lo + 1)); }
    bool chance (float p) { return uni() < p; }
};

bool startsWith (const char* s, const char* p) { return std::strncmp (s, p, std::strlen (p)) == 0; }

/** The keys of the voice (and of the master keys a voice reads) that the random patches move. */
bool voiceKey (const char* k)
{
    static const char* const prefixes[] = { "osc1.", "osc2.", "osc3.", "osc4.", "noise.", "filter1.", "filter2.", "filter.routing", "env", "lfo", "rlfo", "voicectl.", "macro.",
                                            "master.portamento", "master.velocity", "master.transpose", "master.tune", "master.stereo_spread", "master.legato", "curve." };
    for (const char* p : prefixes)
        if (startsWith (k, p))
            return true;
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Engine level: the output and the whole display readout, block by block

struct EnginePair
{
    std::unique_ptr<IEngine> opt, ref;
    std::vector<int> targets;

    /** `refSavings`: the savings the reference engine has off (the old code of the item under test); `optSavings`: the savings both engines have off. Every test that edits the patch while voices sound
        keeps the display only evaluation of unused LFOs off in both (an edit that newly routes an LFO starts its smoothing from the value, not from the state of an earlier period: not bit identical by
        design, see the tests of kSavingLfoDisplay). */
    EnginePair (const std::vector<float>& plain, Tier tier, Rand& r, uint32_t refSavings = kSavingVoiceControl, uint32_t optSavings = kSavingLfoDisplay | kSavingZeroVoice)
    {
        opt = createEngine();
        ref = createEngine();
        setSavingsOff (*ref, refSavings | optSavings);
        setSavingsOff (*opt, optSavings);
        Quality q = qualityForTier (tier);
        q.realtime = false;
        for (IEngine* e : { opt.get(), ref.get() })
        {
            e->prepare (kSr, 128, q);
            setAll (*e, plain);
        }
        // the display subscribes knobs: the modulated value of each (the newest voice's P (), or the idle evaluation)
        const ParamInfo* table = paramTable();
        for (size_t i = 0; i < paramCount() && static_cast<int> (targets.size()) < LiveValues::kMaxTargets; ++i)
            if (voiceKey (table[i].key) && r.chance (0.15f))
                targets.push_back (static_cast<int> (i));
        opt->setReadoutTargets (targets.data(), static_cast<int> (targets.size()));
        ref->setReadoutTargets (targets.data(), static_cast<int> (targets.size()));
    }
    static void setAll (IEngine& e, const std::vector<float>& plain)
    {
        const ParamInfo* table = paramTable();
        for (size_t i = 0; i < paramCount(); ++i)
            e.setParam (table[i].id, plain[i]);
    }
};

} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Voice level: the whole state of two voices after every period (the old code against the new one), with the voice driven directly

namespace
{
struct VoiceRig
{
    Voice v;
    TickGlobals g;
    float mixL[4][kControlPeriod] = {}, mixR[4][kControlPeriod] = {};
    float meterL[7][kControlPeriod] = {}, meterR[7][kControlPeriod] = {};
    void render (int n, int t0, bool meters = true)
    {
        MixOut mo;
        for (int t = 0; t < 4; ++t)
        {
            mo.l[t] = mixL[t];
            mo.r[t] = mixR[t];
            std::fill (mixL[t], mixL[t] + kControlPeriod, 0.0f);
            std::fill (mixR[t], mixR[t] + kControlPeriod, 0.0f);
        }
        for (int s = 0; s < 7; ++s)
        {
            std::fill (std::begin (meterL[s]), std::end (meterL[s]), 0.0f);
            std::fill (std::begin (meterR[s]), std::end (meterR[s]), 0.0f);
        }
        if (meters)
        {
            mo.meterL = meterL;
            mo.meterR = meterR;
        }
        v.render (mo, n, t0);
    }
};
} // namespace

TEST (mixer_source_meter_does_not_change_classic_carrier_state)
{
    ensureAllBuiltinWavetables();
    auto base = ParamValues::defaults();
    const auto set = [&] (const char* key, float value) { base.plain[findParamIndex (hashKey (key))] = value; };
    set ("osc1.unison.voices", 1.0f);
    set ("osc1.on", 1.0f);
    set ("osc1.level", 100.0f);
    set ("osc2.on", 0.0f);
    set ("osc3.on", 0.0f);
    set ("osc4.on", 0.0f);
    set ("noise.on", 0.0f);
    set ("filter1.on", 0.0f);
    set ("filter2.on", 0.0f);
    set ("env1.attack", 20.0f);
    ModMatrix matrix;
    matrix.compile (base.plain);
    VoiceRig a, b;
    float bends[16] = {}, wheel[16] = {}, after[16] = {}, tuned[128], lfoPhase[10] = {}, rlfoValue[4] = {};
    for (int k = 0; k < 128; ++k) tuned[k] = static_cast<float> (k);
    for (VoiceRig* rig : { &a, &b })
    {
        rig->v.prepare (48000.0);
        auto& g = rig->g;
        g.base = base.plain; g.matrix = &matrix; g.sampleRate = 48000.0; g.bpm = 120.0;
        g.channelBendSemis = bends; g.channelModWheel = wheel; g.channelAftertouch = after;
        g.tunedNotes = tuned; g.lfoPhase = lfoPhase; g.rlfoValue = rlfoValue;
        g.usedSources = matrix.sourceMask(); g.baseEpoch = 1; g.activeVoices = 1;
        NoteStart note; note.key = 69; note.tunedNote = 69; note.velocity = 1; note.serial = 1; note.sequence = 1;
        rig->v.start (note, 0, 0);
    }
    bool carrier = false, meter = false;
    for (int i = 0; i < 80; ++i)
    {
        a.v.tick (a.g, 0); b.v.tick (b.g, 0);
        a.render (kControlPeriod, 0, true); b.render (kControlPeriod, 0, false);
        carrier |= VoiceOptTest::classicAmpFiltered (a.v);
        for (float sample : a.meterL[0]) meter |= sample != 0.0f;
        CHECK_EQ (std::memcmp (a.mixL, b.mixL, sizeof a.mixL), 0);
        CHECK_EQ (std::memcmp (a.mixR, b.mixR, sizeof a.mixR), 0);
        CHECK_EQ (VoiceOptTest::diff (a.v, b.v), 0);
    }
    CHECK (carrier && meter);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// V7 by group: a period in which a slot touched a key of an oscillator reads only the field groups of that key (and of the keys touched in the period before); every key of every
// oscillator is touched alone, the part the voice keeps is compared field for field with the whole part read again, and the voice with the reference code (which reads the whole part
// every period) is compared in state and output.

namespace
{
} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The exp2 calls of fillFilterSettings () (key track, voice control cutoff, pan shift) are kept per voice and filter under the bit patterns of their arguments (+-0: no call)

TEST (voice_filter_stereo_uses_cubic_cutoff_offsets)
{
    const FilterIdx& fi = paramIndex().filter[0];
    std::vector<float> v (kMaxParams, 0.0f);
    for (size_t i = 0; i < paramCount(); ++i)
        v[i] = paramTable()[i].def;
    v[fi.cutoff] = 1000.0f;
    auto read = [&] (int idx) { return v[static_cast<size_t> (idx)]; };
    FilterSetupMemo memo;
    FilterSettings centre;
    fillFilterSettings (centre, fi, read, read, false, 32, 0.0f, false, nullptr); // the key track origin
    for (const float pan : { 100.0f, 50.0f, 0.0f, -50.0f, -100.0f })
    {
        v[fi.pan] = pan;
        FilterSettings s;
        fillFilterSettings (s, fi, read, read, false, 60, 0.0f, false, &memo);
        const float semis = 12.0f * std::log2 (s.cutoffHzR / s.cutoffHz);
        const float expected = pan == 0.0f ? 0.0f : std::copysign (std::fabs (pan) == 50.0f ? 8.0f : 64.0f, pan);
        CHECK_NEAR (semis, expected, 0.0002f);
        CHECK_NEAR (std::sqrt (s.cutoffHz * s.cutoffHzR) / centre.cutoffHz, 1.0f, 0.00001f);
    }
}

// Key track: the cutoff follows the note from key 32 by the percentage of the control, one octave per octave at 100 percent.
TEST (voice_filter_key_track_follows_the_note_from_key_32)
{
    const FilterIdx& fi = paramIndex().filter[0];
    std::vector<float> v (kMaxParams, 0.0f);
    for (size_t i = 0; i < paramCount(); ++i)
        v[i] = paramTable()[i].def;
    v[fi.cutoff] = 477.243f;
    auto read = [&] (int idx) { return v[static_cast<size_t> (idx)]; };
    auto cutoffAt = [&] (float keyTrack, int key)
    {
        v[fi.keytrack] = keyTrack;
        FilterSettings s;
        fillFilterSettings (s, fi, read, read, false, key, 0.0f, false, nullptr);
        return s.cutoffHz;
    };
    const float knob = cutoffAt (0.0f, 72);
    CHECK_NEAR (cutoffAt (100.0f, 32) / knob, 1.0f, 0.00001f);
    CHECK_NEAR (cutoffAt (100.0f, 72) / knob, std::exp2 (40.0f / 12.0f), 0.001f);
    CHECK_NEAR (cutoffAt (100.0f, 36) / knob, std::exp2 (4.0f / 12.0f), 0.0005f);
    CHECK_NEAR (cutoffAt (50.0f, 72) / knob, std::exp2 (20.0f / 12.0f), 0.0005f);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The voice count gain keeps the last results of its three libm calls (kSavingVcgCache): the same samples as the engine that calls them every control period

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// An LFO no slot reads is evaluated (shape, smoothing) only in the newest voice: the others advance its clock, its age and its display position. The sound, every clock and every source that
// something reads stay bit for bit those of the voice that evaluates everything; the display value of an unused LFO of a voice that is not the newest is not made.

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The display readout and the voice statistics are written while somebody asks (copyReadout, voiceStats, setReadoutTargets; kSavingReadoutCadence off = every block, as before), and the
// newest voices are found in one pass. The audio is the same in every case.

namespace
{
} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// V4: the zero skip of the matrix, every combination of the special values of what one () reads

namespace
{
struct SlotGridResult
{
    long long cases = 0, skipped = 0, failed = 0;
};

/** Bit for bit equal, except that any two NaNs are equal: the sign and payload of a NaN that the hardware makes (inf - inf, 0 * inf) are not defined by C++ and differ between the
    architectures (the x86 default NaN is negative, the ARM one positive), and the two evaluations of V4 reach the same NaN by different operations. */
/** One slot (slot 1: macro 1, aux macro 2, on `dest`), or with `viaAmount` that slot on the amount of slot 2 (slot 2: Fixed -> osc1.tune at 50 %); every source / aux value of `values`
    in both lanes; the reference evaluation against the one with the skip, delta, deltaRight, the touched list and the slot state compared bit for bit. */
} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// V5: the zero test of a parameter delta on its bits is the float compare d == 0.0f, for all 2^32 bit patterns

namespace
{
/** Calls fn (pattern) for the bit patterns of the 2^32 sweeps: every pattern with stride 1 (SB_TEST_FULL=1); in the quick run every stride-th pattern and, as no stride may skip
    the places where an off by one decides, also the 128 patterns around every binade boundary (exponent field e, both signs: 0x00800000, 0x3f800000, 0x4a800000 = 2^22 among
    them). A pattern is visited once (the neighbourhood skips the ones the stride has). */
template <class Fn>
void forEachSweepPattern (uint64_t stride, Fn fn)
{
    for (uint64_t i = 0; i <= 0xffffffffull; i += stride)
        fn (static_cast<uint32_t> (i));
    if (stride > 1)
        for (const uint32_t sign : { 0u, 0x80000000u })
            for (uint32_t e = 0; e < 256u; ++e)
                for (uint32_t d = 0; d < 128u; ++d)
                {
                    const uint32_t u = ((e << 23) | sign) + d - 64u;
                    if (u % stride != 0)
                        fn (u);
                }
}
} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// V12: ffloorBits and ffloor are std::floor for every one of the 2^32 bit patterns (signed zeros, denormals, infinities, every NaN), in the default mode and with flush-to-zero
// (dsp/util.h: "the same value for every input, in every floating point mode")

namespace
{
} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The engine comparisons again with flush-to-zero on, as the MPC audio thread and the bench run (the compares and the arithmetic treat denormals as zero there)

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// V13: an envelope with the curve denominators given (and the decay to a sustain of 1 without its shape) against the same envelope without them

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The library oscillators (Sample, Granular, Spectral) with a file: their keys are read through the kept oscillator part (V7) too

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// Precomputed expm1 denominators and cached slew alphas (ModMatrix::compile / evaluate)
