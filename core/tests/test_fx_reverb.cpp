// SynthyBoy - engine tests, effects, reverb.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_fx_common.h"

TEST (imported_delay_and_reverb_mix_preserve_the_dry_and_wet_controls)
{
    // wet sin^2 (mix pi / 2), dry 1 - sin^4: at 50 % three quarters dry and half the fully wet signal
    for (const float mix : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const synthyboy::synth::MixGains g (mix);
        const double s = std::sin (mix * 1.5707963267948966), wet = s * s;
        CHECK_NEAR (g.wet, wet, 1e-6);
        CHECK_NEAR (g.dry, 1.0 - wet * wet, 1e-6);
    }
}

TEST (fx_reverb_predelay_and_mix_r2)
{
    // pre-delay 100 ms: the onset moves by 100 ms and the silence before it is exact; mix 50 %: the dry burst at 0.75
    auto render = [&] (float predelay, float mix)
    {
        auto e = make();
        burstPatch (*e);
        set (*e, "reverb.on", 1);
        set (*e, "reverb.mix", mix);
        set (*e, "reverb.decay", 40);
        set (*e, "reverb.size", 50);
        set (*e, "reverb.predelay", predelay);
        return sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60), sbtest::noteOff (static_cast<int> (0.12 * kSr), 60) }, static_cast<int> (1.0 * kSr), 256);
    };
    const auto a = render (0, 100), b = render (100, 100);
    auto onset = [&] (const std::vector<float>& x) { for (size_t i = 0; i < x.size(); ++i) if (std::fabs (x[i]) > 1.0e-5f) return static_cast<double> (i) / kSr; return -1.0; };
    const double oa = onset (a.left), ob = onset (b.left);
    if (verbose())
        std::printf ("    onset %.4f / %.4f\n", oa, ob);
    // the pre-delay is a whole number of samples and the two renders share the onset detector: within one sample (measured exact, m-142)
    CHECK (std::fabs ((ob - oa) - 0.1) <= 1.0 / kSr);
    const auto half = render (0, 50), dry = [&] { auto e = make(); burstPatch (*e); return sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60) }, static_cast<int> (0.3 * kSr), 256); }();
    double pd = 0.0, ph = 0.0;
    for (size_t i = 0; i < dry.left.size(); ++i)
    {
        pd = std::max (pd, static_cast<double> (std::fabs (dry.left[i])));
        ph = std::max (ph, static_cast<double> (std::fabs (half.left[i])));
    }
    CHECK (ph > 0.6 * pd && ph < 0.85 * pd); // the dry part is 0.75 (plus the wet at 0.5)
}

TEST (fx_convolve_impulse_from_the_store_and_the_two_laws)
{
    // an impulse response: a single click 100 ms in, then exponentially decaying noise
    std::vector<float> ir (static_cast<size_t> (0.4 * kSr), 0.0f);
    sbtest::Rng rng (7);
    for (size_t i = static_cast<size_t> (0.1 * kSr); i < ir.size(); ++i)
        ir[i] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f * std::exp (-static_cast<float> (i - 0.1 * kSr) / 4000.0f);
    ir[static_cast<size_t> (0.1 * kSr)] = 0.8f;
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    ref.name = "test";
    content.impulses.push_back (ref);

    auto run = [&] (int on, int ir_, float gain, bool withContent)
    {
        auto e = make();
        if (withContent)
        {
            e->setContentStore (&store);
            e->setContent (content);
        }
        burstPatch (*e, 0);
        set (*e, "master.volume", -30.0f);
        set (*e, "convolve.on", static_cast<float> (on));
        set (*e, "convolve.ir", static_cast<float> (ir_));
        set (*e, "convolve.mix", 100);
        set (*e, "convolve.ir_gain", gain);
        set (*e, "convolve.decay", 40000); // the end of the knob: no decay
        return sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.13 * kSr), 69) }, static_cast<int> (1.0 * kSr), 256);
    };
    auto energy = [&] (const sbtest::Rendered& r, double from, double to)
    {
        double s = 0;
        for (size_t i = static_cast<size_t> (from * kSr); i < static_cast<size_t> (to * kSr); ++i)
            s += static_cast<double> (r.left[i]) * r.left[i];
        return s;
    };
    const auto none = run (1, 0, 0, true);                    // convolve.ir = None: no impulse, no wet signal
    const auto standard = run (1, 1, 0, true);
    CHECK (energy (none, 0.35, 0.8) < 1.0e-9);
    // the click of the impulse arrives 100 ms after the note and a tail follows
    CHECK (energy (standard, 0.35, 0.8) > 1.0e-6);
    CHECK (energy (standard, 0.0, 0.17) < 1.0e-12); // nothing before the Stage 1 block [8192, 10240) containing the 0.2 s onset
    CHECK (energy (standard, 0.0, 0.2) < 1.0e-9);   // float32 2048-pt FFT quantization floor inside [8192, 9600) is ~1.8e-11 (-107 dB)
    // the helper thread: an offline render is the same twice (the audio thread waits for the build)
    const auto again = run (1, 1, 0, true);
    for (size_t i = 0; i < again.left.size(); i += 97)
        CHECK_EQ (again.left[i], standard.left[i]);
    // without the content store the key has nothing to convolve with: the dry signal only
    const auto missing = run (1, 1, 0, false);
    CHECK (energy (missing, 0.35, 0.8) < 1.0e-9);
    // IR Gain is the peak of the finished impulse: the wet level follows it at 1 dB/dB (+24 dB = 10^2.4 power ratio)
    const auto loud = run (1, 1, 6.0f, true);
    const auto refLow = run (1, 1, -18.0f, true);
    const double eLoud = energy (loud, 0.2, 0.8), eRefLow = energy (refLow, 0.2, 0.8);
    CHECK (eRefLow > 0.0);
    CHECK_NEAR (10.0 * std::log10 (eLoud / eRefLow), 24.0, 0.05);
}

// The Convolve Wet law on the knob: wet gain sin^2 (pi w / 200), dry 1 - sin^4.
TEST (fx_convolve_classic_mix_evaluates_the_source_wet_law_on_the_modulated_knob)
{
    std::vector<float> ir (static_cast<size_t> (0.4 * kSr), 0.0f);
    sbtest::Rng rng (11);
    for (size_t i = static_cast<size_t> (0.1 * kSr); i < ir.size(); ++i)
        ir[i] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f * std::exp (-static_cast<float> (i - 0.1 * kSr) / 4000.0f);
    ir[static_cast<size_t> (0.1 * kSr)] = 0.8f;
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    ref.name = "test";
    content.impulses.push_back (ref);

    auto wetEnergy = [&] (float mixKnob)
    {
        auto e = make();
        e->setContentStore (&store);
        e->setContent (content);
        burstPatch (*e, 0);
        set (*e, "master.volume", -30.0f);
        set (*e, "convolve.on", 1);
        set (*e, "convolve.ir", 1);
        set (*e, "convolve.ir_gain", -18.0f);
        set (*e, "convolve.mix", mixKnob);
        const auto r = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.13 * kSr), 69) }, static_cast<int> (1.0 * kSr), 256);
        double s = 0;
        for (size_t i = static_cast<size_t> (0.35 * kSr); i < static_cast<size_t> (0.9 * kSr); ++i)
            s += static_cast<double> (r.left[i]) * r.left[i];   // the dry burst has ended: only the wet tail is left
        return s;
    };
    const auto db = [] (double a, double b) { return 10.0 * std::log10 (a / b); };
    const double e16 = wetEnergy (16.89f), e9 = wetEnergy (8.92f), e40 = wetEnergy (40.0f), e20 = wetEnergy (20.0f);
    const auto wetGain = [] (double w) { const double s = std::sin (3.14159265358979 * w / 200.0); return s * s; };
    CHECK_NEAR (db (e16, e9), 20.0 * std::log10 (wetGain (16.89) / wetGain (8.92)), 0.05);
    CHECK_NEAR (db (e40, e20), 20.0 * std::log10 (wetGain (40.0) / wetGain (20.0)), 0.05);
}

// Size s (percent) stretches the impulse by 5 ^ log10 (s / 100) (the duration of the source impulse against ours stayed within 2e-5 for the source Size 30 .. 150 percent), and the
// source impulse starts one sample after the resampled file. A click 0.1 s into the file arrives at 0.1 s x factor + 1 sample after the note.
TEST (fx_convolve_size_follows_five_to_the_knob_law)
{
    std::vector<float> ir (static_cast<size_t> (0.15 * kSr), 0.0f);
    ir[static_cast<size_t> (0.1 * kSr)] = 0.8f;
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    ref.name = "test";
    content.impulses.push_back (ref);

    const auto onset = [&] (float sizeKnob)
    {
        auto e = make();
        e->setContentStore (&store);
        e->setContent (content);
        burstPatch (*e, 0);
        set (*e, "master.volume", -30.0f);
        set (*e, "convolve.on", 1);
        set (*e, "convolve.ir", 1);
        set (*e, "convolve.ir_gain", -18.0f);
        set (*e, "convolve.mix", 100);
        set (*e, "convolve.decay", 40000);
        set (*e, "convolve.size", sizeKnob);
        const int noteAt = static_cast<int> (0.1 * kSr);
        const auto r = sbtest::render (*e, { sbtest::noteOn (noteAt, 69), sbtest::noteOff (noteAt + 48, 69) }, static_cast<int> (1.6 * kSr), 256);
        float peak = 0.0f;
        for (const float v : r.left)
            peak = std::max (peak, std::fabs (v));
        for (size_t i = static_cast<size_t> (noteAt); i < r.left.size(); ++i)
            if (std::fabs (r.left[i]) > 0.5f * peak)
                return static_cast<double> (i) - noteAt;
        return -1.0;
    };
    // the onset at 100 % (factor 1) is the reference: the burst of the note rises over a few samples, so only the differences are exact
    const double base = onset (100.0f);
    for (const float knob : { 400.0f, 40.0f })
    {
        const double expected = 0.1 * kSr * (std::pow (5.0, std::log10 (knob / 100.0)) - 1.0);
        const double got = onset (knob) - base;
        if (verbose())
            std::printf ("    Size %.0f: onset %.0f samples after the factor 1 onset, expected %.1f\n", static_cast<double> (knob), got, expected);
        CHECK (std::fabs (got - expected) < 4.0);
    }
}

// ---- The delay lines of the five reverb networks share one arena ----
namespace
{
constexpr int kArenaLen = 8192;
constexpr int kArenaChunk = 128;

struct ArenaSignal
{
    std::vector<float> l, r;
};

// an impulse plus a stereo noise burst, deterministic
ArenaSignal arenaSignal()
{
    ArenaSignal s;
    s.l.assign (static_cast<size_t> (kArenaLen), 0.0f);
    s.r.assign (static_cast<size_t> (kArenaLen), 0.0f);
    sbtest::Rng rng (0x4eaa5eull);
    s.l[0] = 1.0f;
    s.r[0] = -0.5f;
    for (int i = 64; i < 1500; ++i)
    {
        s.l[static_cast<size_t> (i)] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f;
        s.r[static_cast<size_t> (i)] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f;
    }
    return s;
}

void arenaProcess (synth::Reverb& r, std::vector<float>& l, std::vector<float>& rr)
{
    for (size_t pos = 0; pos < l.size(); pos += static_cast<size_t> (kArenaChunk))
        r.process (l.data() + pos, rr.data() + pos, std::min (kArenaChunk, static_cast<int> (l.size() - pos)));
}

uint64_t arenaHashOf (const std::vector<float>& a, const std::vector<float>& b)
{
    uint64_t h = 1469598103934665603ull;
    for (const std::vector<float>* v : { &a, &b })
        for (const float x : *v)
        {
            uint32_t bits;
            std::memcpy (&bits, &x, sizeof (bits));
            for (int k = 0; k < 4; ++k)
            {
                h ^= (bits >> (8 * k)) & 0xffu;
                h *= 1099511628211ull;
            }
        }
    return h;
}

synth::Reverb::Params arenaParams (int type)
{
    synth::Reverb::Params p;
    p.type = type;
    p.mix = 0.5f;
    p.decay = 0.5f;
    p.width = 0.3f;   // the modulated reads
    return p;
}
} // namespace

TEST (fx_reverb_delays_are_one_block_and_every_type_sounds)
{
    for (const double sr : { 44100.0, 48000.0 })
    {
        synth::Reverb r;
        r.prepare (sr);
        std::printf ("    reverb delay memory at %.0f Hz: %zu bytes in %d block(s)\n", sr, r.memoryBytes(), r.bufferAllocCount());
        CHECK_EQ (r.bufferAllocCount(), 1);
    }

    const ArenaSignal in = arenaSignal();
    for (int type = 0; type < synth::reverbmodel::kTypes; ++type)
    {
        synth::Reverb r;
        r.prepare (44100.0);
        r.set (arenaParams (type));
        std::vector<float> l = in.l, rr = in.r;
        arenaProcess (r, l, rr);
        float peak = 0.0f;
        for (size_t i = 2000; i < l.size(); ++i)   // behind the input: the wet part alone
            peak = std::max (peak, std::fabs (l[i]));
        CHECK (peak > 0.0f);
    }
}

// The network is switched while the reverb runs, 0 -> 1 -> 2 -> 3 -> 4 -> 0: a network that takes the arena over finds silence in it, not what the one before it left.
// The input is silent for the check, so whatever the new network says is stale data.
TEST (fx_reverb_arena_topology_switch_leaves_no_stale_bleed)
{
    const ArenaSignal in = arenaSignal();
    synth::Reverb r;
    r.prepare (44100.0);
    for (const int type : { 0, 1, 2, 3, 4, 0 })
    {
        synth::Reverb::Params silent = arenaParams (type);
        silent.mix = 1.0f;
        r.set (silent);
        std::vector<float> l (static_cast<size_t> (32768), 0.0f), rr (static_cast<size_t> (32768), 0.0f);
        arenaProcess (r, l, rr);
        float peak = 0.0f;
        for (size_t i = 16384; i < l.size(); ++i)   // behind the fade of the network before and the wiping of its rings
            peak = std::max ({ peak, std::fabs (l[i]), std::fabs (rr[i]) });
        CHECK (peak < 1.0e-9f);
        // and the step makes noise of its own: the lines of this type are dirty when the next one comes
        r.set (arenaParams (type));
        std::vector<float> a = in.l, b = in.r;
        arenaProcess (r, a, b);
        float loud = 0.0f;
        for (const float x : a)
            loud = std::max (loud, std::fabs (x));
        CHECK (loud > 0.01f);
    }
}

TEST (fx_imported_reverb_hall_and_plate_width_er_and_decay)
{
    synth::Reverb rv;
    rv.prepare (kSr);
    synth::Reverb::Params p;
    p.type = synth::reverbmodel::kHall;
    p.mix = 1.0f;
    p.size = 0.547f;
    p.decay = 0.45f;
    p.highCut = 0.0f;
    p.width = 0.0f;
    rv.set (p);
    const int n = static_cast<int> (kSr * 1.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    const int len = static_cast<int> (kSr * 0.05);
    for (int i = 0; i < len; ++i)
        l[i] = r[i] = 0.3f * (2.0f * std::fmod (440.0f * i / static_cast<float> (kSr), 1.0f) - 1.0f);
    for (int pos = 0; pos < n; pos += 128)
        rv.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    double sm = 0.0, ss = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double m = 0.5 * (l[i] + r[i]), s = 0.5 * (l[i] - r[i]);
        sm += m * m;
        ss += s * s;
    }
    // the Hall keeps full stereo even at width 0 %
    const double ratio = std::sqrt (ss / sm);
    CHECK (ratio > 0.70 && ratio < 1.25);
}

TEST (fx_imported_reverb_hall_shelves_cuts_size_and_decay)
{
    auto bandRmsDb = [] (const std::vector<float>& buf, int i0, int i1, double fLo, double fHi) -> double
    {
        double powSum = 0.0;
        const int n = i1 - i0;
        for (int k = 1; k < n / 2; ++k)
        {
            const double freq = static_cast<double> (k) * kSr / static_cast<double> (n);
            if (freq < fLo || freq > fHi)
                continue;
            double re = 0.0, im = 0.0;
            const double w0 = 2.0 * 3.14159265358979323846 * static_cast<double> (k) / static_cast<double> (n);
            for (int i = 0; i < n; ++i)
            {
                const double x = static_cast<double> (buf[static_cast<size_t> (i0 + i)]);
                re += x * std::cos (w0 * i);
                im -= x * std::sin (w0 * i);
            }
            powSum += re * re + im * im;
        }
        const double normalization = static_cast<double> (n) * n;
        return 10.0 * std::log10 (std::max (powSum / normalization, 1e-24));
    };

    auto runImpulse = [] (float lowCut, float highCut, float decay, float sizeNorm)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        CHECK_EQ (rv.bufferAllocCount(), 1);
        synth::Reverb::Params p;
        p.type = synth::reverbmodel::kHall;
        p.mix = 1.0f;
        p.size = sizeNorm;
        p.decay = decay;
        p.lowCut = lowCut;
        p.highCut = highCut;
        p.width = 0.0f;
        rv.settleHallGlide(); // before the first set: the delays start at the target size
        rv.set (p);
        const int total = static_cast<int> (kSr * 2.5);
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        l[0] = r[0] = 1.0f;
        for (int off = 0; off < total; off += 64)
            rv.process (l.data() + off, r.data() + off, std::min (64, total - off));
        return l;
    };

    // Imported Hall: 3 series Schroeder allpasses per channel in a Figure-8 loop produce -g^3 (~-0.14 at Pad shelves)
    // at sample 1, followed by discrete sparse echoes around [90.7, 114.3, 143.9] ms on L at Size 54.7% with silent gaps between.
    const auto base = runImpulse (0.0f, 0.0f, 0.45f, 0.547f);
    CHECK (std::fabs (base[1]) > 0.20f && std::fabs (base[1]) < 0.30f);
    double peak91ms = 0.0;
    for (int i = static_cast<int> (kSr * 0.088); i < static_cast<int> (kSr * 0.094); ++i)
        peak91ms = std::max (peak91ms, static_cast<double> (std::fabs (base[static_cast<size_t> (i)])));
    double gapFloor = 0.0;
    for (int i = static_cast<int> (kSr * 0.020); i < static_cast<int> (kSr * 0.075); ++i)
        gapFloor = std::max (gapFloor, static_cast<double> (std::fabs (base[static_cast<size_t> (i)])));
    CHECK (peak91ms > 0.10 && peak91ms < 0.30);
    CHECK (gapFloor < 0.01);

    // Low Cut is a soft low shelf (-24 dB at 360 Hz): LF drops >16 dB while 2..4 kHz stays within 2.5 dB.
    const auto lcHi = runImpulse (1.0f, 0.0f, 0.45f, 0.547f);
    const double lfDrop = bandRmsDb (base, 0, 8192, 60.0, 220.0) - bandRmsDb (lcHi, 0, 8192, 60.0, 220.0);
    const double hfShift = bandRmsDb (base, 0, 8192, 2000.0, 4500.0) - bandRmsDb (lcHi, 0, 8192, 2000.0, 4500.0);
    CHECK (lfDrop > 16.0);
    CHECK (std::fabs (hfShift) < 2.5);

    // High Cut at the top (-24 dB high shelf at 2.3 kHz) cuts >16 dB at 4..12 kHz while keeping 100..400 Hz within 3 dB.
    const auto damped = runImpulse (0.0f, 1.0f, 0.45f, 0.547f);
    const double hfDrop = bandRmsDb (base, 0, 8192, 4000.0, 12000.0) - bandRmsDb (damped, 0, 8192, 4000.0, 12000.0);
    const double lfHold = bandRmsDb (base, 0, 8192, 100.0, 400.0) - bandRmsDb (damped, 0, 8192, 100.0, 400.0);
    CHECK (hfDrop > 16.0);
    CHECK (std::fabs (lfHold) < 3.0);

    // A longer Decay stretches the LF tail more than the HF tail.
    const auto longDec = runImpulse (0.0f, 0.0f, 0.9f, 0.547f);
    const double tailLowDiff = bandRmsDb (longDec, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 100.0, 500.0)
                             - bandRmsDb (base, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 100.0, 500.0);
    const double tailHighDiff = bandRmsDb (longDec, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 5000.0, 12000.0)
                              - bandRmsDb (base, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 5000.0, 12000.0);
    CHECK (tailLowDiff > tailHighDiff + 1.0);

    // Size sweep keeps energy within 7 dB across 10 % .. 80 % (the loop of a small Size recirculates more often, as in the source) instead of exploding.
    const auto sz10 = runImpulse (0.0f, 0.5f, 0.45f, 0.10f);
    const auto sz80 = runImpulse (0.0f, 0.5f, 0.45f, 0.80f);
    const double rms10 = bandRmsDb (sz10, 0, static_cast<int> (kSr * 2.0), 80.0, 8000.0);
    const double rms80 = bandRmsDb (sz80, 0, static_cast<int> (kSr * 2.0), 80.0, 8000.0);
    CHECK (std::fabs (rms10 - rms80) < 7.0);
}

// Imported Hall modulation: the three allpass delays per channel sweep as a 0.5 Hz sine with 18.75 samples amplitude at Width 20 % (48 kHz, independent of Size),
// the right channel opposite to the left; static delays sit 0.9 samples below nominal (first tap, Size 0: 652.88 samples). Eight clicks 0.25 s apart cover one period.
TEST (fx_imported_hall_sweep_follows_the_source_rate_and_depth)
{
    auto run = [] (float width, bool left, std::vector<double>& moments)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = synth::reverbmodel::kHall;
        p.mix = 1.0f;
        p.size = 0.0f;
        p.decay = 0.45f;
        p.highCut = 0.0f;
        p.width = width;
        rv.settleHallGlide();
        rv.set (p);
        const int step = static_cast<int> (kSr * 0.25);
        const int total = step * 9;
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        for (int k = 0; k < 8; ++k)
            l[static_cast<size_t> (k * step)] = r[static_cast<size_t> (k * step)] = 1.0f;
        for (int off = 0; off < total; off += 64)
            rv.process (l.data() + off, r.data() + off, std::min (64, total - off));
        const std::vector<float>& ch = left ? l : r;
        moments.clear();
        const int lo = left ? 620 : 540, hi = left ? 690 : 625;
        for (int k = 0; k < 8; ++k)
        {
            int pk = lo;
            for (int i = lo; i < hi; ++i)
                if (std::fabs (ch[static_cast<size_t> (k * step + i)]) > std::fabs (ch[static_cast<size_t> (k * step + pk)]))
                    pk = i;
            double sw = 0.0, swn = 0.0;
            for (int i = pk - 6; i <= pk + 6; ++i)
            {
                const double h = static_cast<double> (ch[static_cast<size_t> (k * step + i)]);
                sw += h;
                swn += h * i;
            }
            moments.push_back (swn / sw);
        }
    };
    auto stats = [] (const std::vector<double>& m, double& mean, double& pp)
    {
        double lo = m[0], hi = m[0];
        mean = 0.0;
        for (double v : m) { mean += v; lo = std::min (lo, v); hi = std::max (hi, v); }
        mean /= static_cast<double> (m.size());
        pp = hi - lo;
    };
    std::vector<double> still, swept, sweptR;
    run (0.0f, true, still);
    run (0.2f, true, swept);
    run (0.2f, false, sweptR);
    std::vector<double> stillR;
    run (0.0f, false, stillR);
    for (size_t k = 0; k < 8; ++k)
    {
        swept[k] -= still[k];   // the window centroid of a static tap carries a bias of its own
        sweptR[k] -= stillR[k];
    }
    double meanS, ppS, meanW, ppW, meanR, ppR;
    stats (still, meanS, ppS);
    stats (swept, meanW, ppW);
    stats (sweptR, meanR, ppR);
    std::printf ("    still mean %.3f pp %.3f, swept L mean %.3f pp %.3f, swept R mean %.3f pp %.3f\n", meanS, ppS, meanW, ppW, meanR, ppR);
    CHECK (ppS < 2.0);                       // Width 0: no sweep (centroid noise of the windows)
    CHECK (ppW > 34.0 && ppW < 41.5);        // 2 x 18.75 samples, eight points of the sine, window centroid noise about 1.5 samples
    CHECK (ppR > 34.0 && ppR < 41.5);
    // opposite directions: where the left delay is longest than its mean, the right one is shortest
    double dot = 0.0;
    for (size_t k = 0; k < 8; ++k)
        dot += (swept[k] - meanW) * (sweptR[k] - meanR);
    CHECK (dot < 0.0);
    // the unit of the sweep: 0.5 Hz means the clicks 1 s apart (4 steps) are opposite, the clicks 2 s apart (a period) would equal
    for (size_t k = 0; k < 4; ++k)
        CHECK (std::fabs ((swept[k] - meanW) + (swept[k + 4] - meanW)) < 3.0);
}

// Imported Hall delay glide: the delays of a fresh Hall sit at the default size and glide to the target size while the stage is active; clicks through the source Hall (Size 30.6, Width 0, Wet 100)
// show the first allpass tap of a first click 14.7 ms behind the settled one (54.1 against 39.4 ms), the second click 0.5 s later at the settled place within 0.1 ms, and the first click wherever
// in the silence before it falls (0.02 .. 0.6 s) with the same response: the delays hold while the stage is silent.
TEST (fx_imported_hall_delays_glide_from_the_default_size_while_the_stage_is_active)
{
    auto firstTapMs = [] (bool settle, int clickAtSample, int earlierClickAt)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = synth::reverbmodel::kHall;
        p.mix = 1.0f;
        p.size = 0.30614f;
        p.decay = 0.3f;
        p.highCut = 0.0f;
        p.width = 0.0f;
        if (settle)
            rv.settleHallGlide();
        rv.set (p);
        const int total = clickAtSample + static_cast<int> (kSr * 0.2);
        std::vector<float> l (static_cast<size_t> (total), 0.0f), r (static_cast<size_t> (total), 0.0f);
        l[static_cast<size_t> (clickAtSample)] = r[static_cast<size_t> (clickAtSample)] = 1.0f;
        if (earlierClickAt >= 0)
            l[static_cast<size_t> (earlierClickAt)] = r[static_cast<size_t> (earlierClickAt)] = 1.0f;
        for (int off = 0; off < total; off += 64)
            rv.process (l.data() + off, r.data() + off, std::min (64, total - off));
        // the first tap: the first all-pass echo (0.24 of the click) behind the short echoes of the loop
        size_t pk = static_cast<size_t> (clickAtSample) + static_cast<size_t> (kSr * 0.020);
        const size_t end = static_cast<size_t> (clickAtSample) + static_cast<size_t> (kSr * 0.120);
        while (pk < end && std::fabs (l[pk]) < 0.1f)
            ++pk;
        CHECK (pk < end);
        while (pk + 1 < end && std::fabs (l[pk + 1]) > std::fabs (l[pk]))
            ++pk;
        return 1000.0 * static_cast<double> (pk - static_cast<size_t> (clickAtSample)) / kSr;
    };
    const double settled = firstTapMs (true, 100, -1);
    const double fresh = firstTapMs (false, 100, -1);
    const double freshLate = firstTapMs (false, static_cast<int> (kSr * 0.6), -1);
    const double second = firstTapMs (false, static_cast<int> (kSr * 0.6), 100);
    CHECK (std::fabs (settled - 39.38) < 0.1);                // the settled first tap (the source impulse response of this setting: 39.38 ms)
    CHECK (fresh - settled > 15.0 && fresh - settled < 25.0); // the delays of the fresh Hall are longer (the source clicks read +14.7 ms by the click cluster)
    CHECK (std::fabs (freshLate - fresh) < 0.1);              // the delays hold in silence
    CHECK (std::fabs (second - settled) < 0.2);               // a click 0.6 s after the first one meets the settled delays (the source: within 0.1 ms)
}

// Hall fall time: the loop gain is exp (-k 2^(5 Size - 10 Decay)) and the lengths are x 2^(5 Size) (docs/dsp-knowledge/reverb.md), so the loss per second does not depend on Size
// and halves with every +0.1 of Decay. The time is that of a 2.2 s noise burst's tail to fall 30 dB.
TEST (fx_imported_hall_fall_time_follows_the_size_and_delay_terms)
{
    auto fallSeconds = [] (float size, float decay, float drop, float freqB = 0.35f, float freq = 0.0f)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = synth::reverbmodel::kHall;
        p.lowCut = freq;
        p.highCut = freqB;
        p.mix = 1.0f;
        p.size = size;
        p.decay = decay;
        p.width = 0.0f;
        rv.set (p);
        const int hold = static_cast<int> (kSr * 2.2), total = static_cast<int> (kSr * 10.0), win = 2400;
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        uint32_t state = 12345u;
        for (int i = 0; i < hold; ++i)
        {
            state = state * 1664525u + 1013904223u;
            l[i] = r[i] = 0.25f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
        }
        for (int pos = 0; pos < total; pos += 64)
            rv.process (l.data() + pos, r.data() + pos, std::min (64, total - pos));
        auto windowDb = [&] (int index)
        {
            double sum = 0.0;
            for (int i = index * win; i < (index + 1) * win; ++i)
                sum += 0.5 * (static_cast<double> (l[i]) * l[i] + static_cast<double> (r[i]) * r[i]);
            return 10.0 * std::log10 (sum / win + 1e-20);
        };
        const int start = hold / win;
        const double base = (windowDb (start - 4) + windowDb (start - 3) + windowDb (start - 2) + windowDb (start - 1)) * 0.25;
        for (int w = start; w + 4 < total / win; ++w)
            if (0.2 * (windowDb (w) + windowDb (w + 1) + windowDb (w + 2) + windowDb (w + 3) + windowDb (w + 4)) < base - drop)
                return static_cast<double> ((w + 2) * win - hold) / kSr;
        return 99.0;
    };

    // Decay 45 -> 55 doubles the time, at Size 30 and at Size 50 the same time (window resolution: 20 %)
    const double a = fallSeconds (0.3f, 0.45f, 30.0f, 0.0f), b = fallSeconds (0.3f, 0.55f, 30.0f, 0.0f), c = fallSeconds (0.5f, 0.45f, 30.0f, 0.0f);
    CHECK_NEAR (b / a, 2.0, 0.4);
    CHECK_NEAR (c / a, 1.0, 0.2);
    // the two shelves are inside the loop: every round loses again, the tail is shorter
    const double open = fallSeconds (0.547f, 0.45f, 30.0f, 0.0f);
    CHECK (fallSeconds (0.547f, 0.45f, 30.0f, 1.0f) < open);
    CHECK (fallSeconds (0.547f, 0.45f, 30.0f, 0.0f, 1.0f) < open);
}

// The Hall loop loses more at high frequencies than at low ones by a law that does not move with Delay: at Size 35 the decay rate of a band over the
// 100 .. 200 Hz band is +3.4 dB per second at 2.4 kHz, +5.7 at 4.8 kHz, +8.1 at 9.6 kHz and +10.8 at 16 kHz in the source.
// The band decay rate is the slope of the band energy in dB between 0.5 s and 1.5 s after a 2.2 s noise burst.
TEST (fx_imported_hall_loop_loss_follows_the_band_decay_rates_of_the_source)
{
    const auto bandRates = [] (float decay)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = synth::reverbmodel::kHall;
        p.mix = 1.0f;
        p.size = 0.35f;
        p.decay = decay;
        p.width = 0.0f;
        rv.set (p);
        const int hold = static_cast<int> (kSr * 2.2), total = static_cast<int> (kSr * 5.0);
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        uint32_t state = 4321u;
        for (int i = 0; i < hold; ++i)
        {
            state = state * 1664525u + 1013904223u;
            l[i] = r[i] = 0.25f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
        }
        for (int pos = 0; pos < total; pos += 64)
            rv.process (l.data() + pos, r.data() + pos, std::min (64, total - pos));
        // Band energy: a pair of RBJ band passes (Q 1.4) run twice over the left channel, windows of 50 ms, linear fit of the dB values.
        const auto rate = [&] (double fc)
        {
            const double w0 = 2.0 * 3.14159265358979323846 * fc / kSr, alpha = std::sin (w0) / (2.0 * 1.4), a0 = 1.0 + alpha;
            const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w0) / a0, a2 = (1.0 - alpha) / a0;
            std::vector<double> y (l.begin(), l.end());
            for (int pass = 0; pass < 2; ++pass)
            {
                double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                for (auto& v : y)
                {
                    const double x0 = v, o = b0 * x0 + b2 * x2 - a1 * y1 - a2 * y2;
                    x2 = x1; x1 = x0; y2 = y1; y1 = o; v = o;
                }
            }
            const int win = static_cast<int> (kSr * 0.05);
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int n = 0;
            for (int w = static_cast<int> ((2.2 + 0.5) * kSr) / win; w < static_cast<int> ((2.2 + 1.5) * kSr) / win; ++w)
            {
                double e = 0.0;
                for (int i = w * win; i < (w + 1) * win; ++i) e += y[static_cast<size_t> (i)] * y[static_cast<size_t> (i)];
                const double t = (w + 0.5) * 0.05, db = 10.0 * std::log10 (e / win + 1e-30);
                sx += t; sy += db; sxx += t * t; sxy += t * db; ++n;
            }
            return -(n * sxy - sx * sy) / (n * sxx - sx * sx);
        };
        std::vector<double> out;
        for (const double fc : { 150.0, 2400.0, 4800.0, 9600.0, 16000.0 }) out.push_back (rate (fc));
        return out;
    };
    // The source measured with this method: extra rate over the 150 Hz band 5.3 / 7.4 / 9.2 / 10.8 dB per second at Delay 0.56 s and 5.1 / 7.0 / 9.8 / 11.4 at 1.67 s.
    const auto a = bandRates (0.25f), b = bandRates (0.45f);
    const double sourceShort[] = { 5.3, 7.4, 9.2, 10.8 }, sourceLong[] = { 5.1, 7.0, 9.8, 11.4 };
    for (int k = 0; k < 4; ++k)
    {
        const double ea = a[static_cast<size_t> (k + 1)] - a[0], eb = b[static_cast<size_t> (k + 1)] - b[0];
        CHECK_NEAR (ea, eb, 1.0);                    // the law does not move with Delay
        CHECK_NEAR (ea, sourceShort[k], 1.0);
        CHECK_NEAR (eb, sourceLong[k], 1.0);
        if (k > 0) CHECK (ea > a[static_cast<size_t> (k)] - a[0]);
    }
}

// A changed type while a sine is held: the wet part fades, no step is larger than the signal makes itself, and the new network ends up as one that was there from the start.
TEST (fx_reverb_type_change_fades_and_settles_on_the_new_network)
{
    synth::Reverb moved, fresh;
    moved.prepare (48000.0);
    fresh.prepare (48000.0);
    const auto params = [] (int type) { auto q = arenaParams (type); q.mix = 1.0f; q.decay = 0.2f; q.predelay = 0.0f; return q; };
    moved.set (params (synthyboy::synth::reverbmodel::kSpace));
    fresh.set (params (synthyboy::synth::reverbmodel::kPlate));
    const int n = 32 * 9000;
    std::vector<float> a (n), b (n), c (n), d (n);
    for (int i = 0; i < n; ++i) a[i] = b[i] = c[i] = d[i] = 0.2f * std::sin (0.02f * static_cast<float> (i));
    float still = 0.0f, change = 0.0f;
    for (int pos = 0; pos < n; pos += 32)
    {
        if (pos == 32 * 3000) moved.set (params (synthyboy::synth::reverbmodel::kPlate));
        moved.process (a.data() + pos, b.data() + pos, 32);
        fresh.process (c.data() + pos, d.data() + pos, 32);
    }
    for (int i = 32 * 2000; i < 32 * 3000; ++i) still = std::max (still, std::fabs (a[i] - a[i - 1]));
    for (int i = 32 * 7000; i < n; ++i) still = std::max (still, std::fabs (c[i] - c[i - 1]));
    for (int i = 32 * 3000; i < 32 * 4000; ++i) change = std::max (change, std::fabs (a[i] - a[i - 1]));
    CHECK (change < 1.5f * still);
    float worst = 0.0f;
    for (int i = 32 * 8000; i < n; ++i) worst = std::max (worst, std::fabs (a[i] - c[i]));
    std::printf ("TYPE step %.5f against %.5f, settled difference %.6f\n", change, still, worst);
    CHECK (worst < 0.02f);
}
