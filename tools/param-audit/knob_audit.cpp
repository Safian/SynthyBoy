// SynthyBoy - param-audit: the knobs without effect. Sets every switch and list of a page to every value, asks the page which parameters its Q-Links and rows edit in that state (a control the page
// dims is left out) and turns each of them over its range: a knob that changes nothing in the sound is a control the page should dim, or a value it binds wrongly.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Usage: synthyboy_knob_audit [--page REGEX] [--base REGEX] [--dimmed] [--list]
// Prints one line per finding: page, base, the switch and its value, the knob. Exit code 1 when there is a finding.
// --dimmed looks for the opposite: a knob the page has in another state of the switches and leaves out in this one, although it would change the sound.
// --list prints the pages, their bases and the knobs, one line per base, and measures nothing: run the bases as parallel processes.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <regex>
#include <set>

#include "audit.h"
#include "overlay/arp_seq_ui.h"
#include "overlay/env_ui.h"
#include "overlay/filter_ui.h"
#include "overlay/fx_ui.h"
#include "overlay/lfo_ui.h"
#include "overlay/macro_ui.h"
#include "overlay/master_ui.h"
#include "overlay/mixer_ui.h"
#include "overlay/mod_ui.h"
#include "overlay/osc_page.h"
#include "overlay/play_view.h"
#include "overlay/tests/demo_common.h"
#include "overlay/view_cast.h"
#include "overlay/voice_ui.h"

namespace
{
using namespace synthyboy;
using namespace synthyboy_mpc;
using namespace synthyboy_mpc::overlay;
using paudit::Ovs;

Ovs operator+ (Ovs a, const Ovs& b)
{
    a.insert (a.end(), b.begin(), b.end());
    return a;
}

class Inst final : public demo::Inst
{
public:
    Inst() { contentV = std::make_shared<StateContent> (paudit::Fixtures::shared().content); }
    void begin (const Ovs& ov)
    {
        for (size_t i = 0; i < paramCount(); ++i)
            set (paramTable()[i].key, paramTable()[i].def);
        for (const auto& o : ov)
            set (o.key, o.value);
    }
    /** The tab of the effect panel the page shows. */
    bool takeNativeFxHeader (int field, const nativeui::fxheader::State&, float& value) noexcept override
    {
        if (field != nativeui::fxheader::Page || fxTab < 0)
            return false;
        value = static_cast<float> (fxTab) / 2.0f;
        fxTab = -1;
        return true;
    }
    const IContentStore* contentStore() const noexcept override { return &paudit::Fixtures::shared().store; }
    int fxTab = -1;
};

struct Base { std::string name; Ovs ov; };

/** One page in one arrangement: `update` shows it for the values of the instance, `knobs` lists the parameters it edits. */
struct Page
{
    std::string name;
    std::string switches;   // the keys of the switches and lists that change the page (a regular expression)
    std::vector<Base> bases;
    std::function<void (Inst&)> update;
};

template <class Ui>
std::function<void (Inst&)> pageOf (int instance, int detail = -1, int fxTab = -1)
{
    auto rig = std::make_shared<demo::Rig<Ui, Inst>> (instance);
    return [rig, detail, fxTab] (Inst& inst)
    {
        auto refresh = [&] (int times)
        {
            for (int i = 0; i < times; ++i)
            {
                rig->now += 150.0;
                rig->ui.update (inst, rig->stack, rig->now, rig->in);
            }
        };
        std::fill (std::begin (inst.q), std::end (inst.q), -1);
        rig->ui.forgetQGroup();
        rig->stack.closeAll();
        rig->stack.openFull (Ui::kElementPage);
        refresh (2);
        if (fxTab >= 0)
            inst.fxTab = fxTab;
        if (detail >= 0)
            rig->stack.openDetail (detail);
        refresh (3);
    };
}

std::function<void (Inst&)> playPage (int lfo)
{
    auto view = std::make_shared<PlayView> (1, -1.0);
    auto stack = std::make_shared<UiStack>();
    auto now = std::make_shared<double> (1000.0);
    return [=] (Inst& inst)
    {
        uibind::chooseLfo (inst, lfo <= uibind::kSelLfos ? lfo : uibind::kRndBase + lfo - uibind::kSelLfos);
        view->onHidden();
        std::fill (std::begin (inst.q), std::end (inst.q), -1);
        for (int i = 0; i < 3; ++i)
        {
            ViewInput in;
            in.instance = in.io = &inst;
            in.ui = stack.get();
            in.nowMs = *now += 150.0;
            view->update (in);
        }
    };
}

int modSource (const char* key)
{
    for (size_t i = 0; i < modSourceCount(); ++i)
        if (std::strcmp (modSourceTable()[i].key, key) == 0)
            return static_cast<int> (i) + 1;
    std::fprintf (stderr, "no modulation source %s\n", key);
    return 0;
}

std::vector<Page> pages()
{
    using paudit::routeOverrides;
    const Ovs voice { { "osc1.on", 1 }, { "osc1.wavetable", 3 }, { "osc1.frame", 30 }, { "osc1.unison.voices", 4 }, { "osc1.unison.detune", 30 }, { "osc1.unison.blend", 60 }, { "osc1.unison.spread", 60 },
                      { "osc1.bus1_send", 30 }, { "osc1.bus2_send", 30 }, { "osc1.filter_blend", 50 }, { "env1.sustain", 60 }, { "env1.decay", 200 } };
    const Ovs filter { { "filter1.on", 1 }, { "filter1.cutoff", 900 }, { "filter1.resonance", 35 }, { "filter1.drive", 30 }, { "filter1.mix", 80 }, { "filter1.var", 40 }, { "filter1.keytrack", 40 } };
    const Ovs effect = paudit::fxSlot (1, static_cast<int> (kFxTypeDistortion), { { "distortion.drive", 20.0f } });
    const Ovs warps { { "osc1.warp.amount", 45 }, { "osc1.warp2.amount", 45 }, { "osc1.warp.phase", 30 }, { "osc1.warp2.phase", 30 }, { "osc1.warp.spread", 30 }, { "osc1.warp2.spread", 30 } };
    std::vector<Page> out;

    // ---- the oscillator and its detail pages
    const Ovs warped = warps + Ovs { { "osc1.warp.type", 3 }, { "osc1.warp2.type", 5 } };
    const Ovs others { { "osc2.on", 1 }, { "osc2.destination", 6 }, { "osc3.on", 1 }, { "osc3.destination", 6 }, { "osc4.on", 1 }, { "osc4.destination", 6 }, { "noise.on", 1 }, { "noise.destination", 6 } };   // heard only through a warp
    const Ovs grains { { "osc1.gran.rand_offset", 20 }, { "osc1.gran.rand_pitch", 20 }, { "osc1.gran.rand_pan", 40 }, { "osc1.gran.rand_level", 40 }, { "osc1.gran.rand_length", 40 }, { "osc1.gran.rand_warp", 40 },
                       { "osc1.gran.rand_warp2", 40 }, { "osc1.gran.window_amount", 60 } };
    std::vector<Base> types;
    for (int t = 0; t < (kOscTypeSub + 1); ++t)
    {
        const Ovs type = voice + warped + others + filter + Ovs { { "filter2.on", 1 }, { "filter2.cutoff", 3000 } } + Ovs { { "osc1.type", static_cast<float> (t) } };
        types.push_back ({ "type" + std::to_string (t), type });
        if (t == kOscTypeGranular)
            types.push_back ({ "type" + std::to_string (t) + "+random", type + grains });
        if (t == kOscTypeWavetable)
            types.push_back ({ "table", type + Ovs { { "osc1.wavetable", static_cast<float> (kWavetablePresetTable) }, { "osc1.remap.on", 1 }, { "osc1.morph.type", 1 }, { "osc1.morph.amount", 40 } } });
        if (t == kOscTypeSample)
        {
            types.push_back ({ "sample+loop", type + Ovs { { "osc1.sample.loop_mode", 1 }, { "osc1.sample.start", 5 }, { "osc1.sample.end", 60 }, { "osc1.sample.loop_start", 10 }, { "osc1.sample.loop_end", 25 } } });
            types.push_back ({ "sample+slices", type + Ovs { { "osc1.sample.slice_mode", 1 }, { "osc1.sample.slice_root", 48 } } });
        }
    }
    for (auto& b : types)
        b.ov = b.ov + Ovs { { "osc1.multi.sustain", 40 }, { "osc1.multi.decay", 200 }, { "osc1.multi.attack", 20 }, { "osc1.multi.hold", 50 } };
    const std::string oscSwitches = "^osc1\\.(?!wavetable$|on$|env$|spec\\.flt_table$)|^master\\.stereo_routing$";
    out.push_back ({ "osc", oscSwitches, types, pageOf<OscPageUi> (1) });
    for (int d = 1; d <= ui::oscdetail::kPages; ++d)
    {
        std::vector<Base> fitting;
        for (const auto& b : types)
            for (const auto& o : b.ov)
                if (o.key == "osc1.type" && OscDetailRules::fits (static_cast<ui::oscdetail::Page> (d), static_cast<int> (o.value)))
                    fitting.push_back (b);
        // the warps and the unison matter on the pages that show them
        using DetailPage = ui::oscdetail::Page;
        const auto detail = static_cast<DetailPage> (d);
        const bool withWarps = detail == DetailPage::SetupUnison || detail == DetailPage::GrainWarp;
        out.push_back ({ "osc." + std::to_string (d), withWarps ? oscSwitches : "^osc1\\.(?!wavetable$|on$|env$|spec\\.flt_table$|warp|unison)", fitting, pageOf<OscPageUi> (1, OscUi::pageId (static_cast<ui::oscdetail::Page> (d))) });
    }
    // the oscillator without the other sources: a warp from one of them has nothing to read
    {
        const Ovs alone = voice + warped + Ovs { { "osc1.type", static_cast<float> (kOscTypeWavetable) } }, grain = voice + warped + Ovs { { "osc1.type", static_cast<float> (kOscTypeGranular) } };
        const char* const warps = "^osc1\\.warp2?\\.type$";
        out.push_back ({ "osc.alone", warps, { { "wave", alone }, { "grain", grain } }, pageOf<OscPageUi> (1) });
        out.push_back ({ "osc.2.alone", warps, { { "wave", alone } }, pageOf<OscPageUi> (1, OscUi::pageId (ui::oscdetail::Page::SetupUnison)) });
        out.push_back ({ "osc.11.alone", warps, { { "grain", grain } }, pageOf<OscPageUi> (1, OscUi::pageId (ui::oscdetail::Page::GrainWarp)) });
    }
    out.push_back ({ "noise", "^noise\\.(?!on$|sample$|env$)", { { "noise", { { "noise.on", 1 }, { "noise.level", 70 }, { "osc1.on", 0 } } } }, pageOf<OscPageUi> (5) });

    // ---- the filters
    out.push_back ({ "filter1", "^filter1\\.(?!on$|env1$)|^filter\\.routing$|^filter2\\.on$", { { "one", voice + filter }, { "two", voice + filter + Ovs { { "filter2.on", 1 }, { "filter2.cutoff", 3000 } } } }, pageOf<FilterUi> (1) });

    // ---- the modulators: each on a target that is heard
    out.push_back ({ "env1", "^env1\\.|^master\\.(legato|voice_override|polyphony)$", { { "amp", voice }, { "beats", voice + Ovs { { "env1.units", 1 } } } }, pageOf<EnvUi> (1) });
    const Ovs env2 { { "env2.attack", 80 }, { "env2.hold", 80 }, { "env2.decay", 200 }, { "env2.sustain", 30 }, { "env2.release", 200 }, { "env2.delay", 20 }, { "env2.start", 10 },
                     { "env2.attack_beats", 0.125f }, { "env2.hold_beats", 0.125f }, { "env2.decay_beats", 0.5f }, { "env2.release_beats", 0.5f } };
    out.push_back ({ "env2", "^env2\\.", { { "cutoff", voice + env2 + filter + routeOverrides (1, modSource ("env2"), "filter1.cutoff", 60) },
                                           { "cutoff+beats", voice + env2 + filter + Ovs { { "env2.units", 1 } } + routeOverrides (1, modSource ("env2"), "filter1.cutoff", 60) } }, pageOf<EnvUi> (2) });
    for (const char* source : { "lfo1", "rlfo1" })
    {
        const std::string s = source;
        const Ovs route = voice + routeOverrides (1, modSource (source), "osc1.level", 80) + Ovs { { s + ".rate", 6 } };
        std::vector<Base> bases;
        for (int sync : { 0, 1, 2 })
            bases.push_back ({ s + ".sync" + std::to_string (sync), route + Ovs { { s + ".sync", static_cast<float> (sync) }, { s + ".smooth_time", 20 }, { s + ".smooth", 1 }, { s + ".phase", 90 }, { s + ".rate_beat", static_cast<float> (synthyboy::notes::at (synthyboy::notes::kSixteenth)) } } });
        out.push_back ({ s, "^" + s + "\\.", bases, pageOf<LfoUi> (s == "lfo1" ? 1 : 11) });
        out.push_back ({ "play." + s, "^(osc1\\.type|env1\\.units|" + s + "\\..*)$", bases, playPage (s == "lfo1" ? 1 : 11) });
    }
    std::vector<Base> playing = types;
    for (auto& b : playing)
        b.ov = b.ov + routeOverrides (1, modSource ("lfo1"), "osc1.level", 80);
    out.push_back ({ "play.osc", "^osc1\\.(type|destination|pitch_mode|unison\\.stack)$", playing, playPage (1) });

    // ---- the effects: every type and every tab of its panel
    for (int type = 1; type < kNumFxInstanceTypes; ++type)
        for (int tab = 0; tab < 3; ++tab)
        {
            std::vector<Base> bases { { "default", voice + paudit::fxSlot (1, type) } };
            Ovs strong = voice + Ovs { { "fxi01.type", static_cast<float> (type) }, { "fxi01.on", 1 } };
            for (int n = 0; n < kFxInstanceParams; ++n)
                if (const auto* p = fxInstanceSource (type, n))
                {
                    char key[16];
                    std::snprintf (key, sizeof key, "fxi01.p%02d", n + 1);
                    const bool stepped = p->scale == Scale::stepped;
                    strong.push_back ({ key, stepped ? toNormalised (*p, p->def) : 0.6f });
                }
            bases.push_back ({ "strong", strong });
            out.push_back ({ "fx." + std::to_string (type) + ".tab" + std::to_string (tab), "^fxi01\\.p", bases, pageOf<FxUi> (1, -1, tab) });
        }

    // ---- the rest
    out.push_back ({ "mixer", "^(osc1|bus1|bus2|filter1|filter2|noise)\\.(destination|on)$|^filter\\.routing$|^main\\.fx_bypass$", { { "mix", voice + filter + effect } }, pageOf<MixerUi> (1) });
    out.push_back ({ "master", "^master\\.|^mpe\\.|^curve\\.|^quality\\.oversample$", { { "default", voice }, { "mono", voice + Ovs { { "master.voice_override", 1 }, { "master.legato", 1 }, { "master.portamento.time", 200 } } } }, pageOf<MasterUi> (1) });
    out.push_back ({ "tuning", "^master\\.", { { "scale", voice + Ovs { { "master.scale.type", 2 }, { "master.scale.mode", 1 } } }, { "mpe", voice + Ovs { { "master.mpe.on", 1 } } } }, pageOf<MasterUi> (2) });
    out.push_back ({ "voice", "^voicectl\\.(?!on$|s\\d)", { { "on", voice + filter + routeOverrides (1, modSource ("lfo1"), "osc1.level", 80) + Ovs { { "voicectl.on", 1 }, { "voicectl.length", 4 }, { "voicectl.rand.pan", 40 }, { "voicectl.rand.detune", 40 }, { "voicectl.scale.lfo", 50 }, { "voicectl.s1.pan", 50 }, { "voicectl.s2.pan", -50 }, { "voicectl.s3.detune", 50 } } } }, pageOf<VoiceUi> (1) });
    out.push_back ({ "arpseq", "^seq\\.(?!on$|step_action$)", { { "arp", voice + Ovs { { "seq.on", 1 }, { "seq.engine", 0 }, { "seq.range", 2 } } }, { "seq", voice + Ovs { { "seq.on", 1 }, { "seq.engine", 1 } } } }, pageOf<ArpSeqUi> (1) });
    out.push_back ({ "macros", "^$", { { "routed", voice + routeOverrides (1, modSource ("macro1"), "osc1.level", 80) } }, pageOf<MacroUi> (1) });
    out.push_back ({ "mod", "^mod01\\.(bipolar|invert|stereo|sync|scale|curve|type|aux.*)", { { "lfo", voice + filter + routeOverrides (1, modSource ("lfo1"), "filter1.cutoff", 60) } }, pageOf<ModUi> (1) });
    return out;
}

/** The values of a switch or list; empty for a dial. */
std::vector<float> stepsOf (const ParamInfo& p)
{
    if (p.scale != Scale::stepped)
        return {};
    std::vector<float> out;
    for (double v = p.min; v <= p.max + 1e-6 && out.size() < 80; v += 1.0)
        out.push_back (static_cast<float> (v));
    return out;
}

double differenceDb (const paudit::Audio& a, const paudit::Audio& b)
{
    double peak = 1e-9, diff = 0.0;
    for (size_t i = 0; i < a.l.size() && i < b.l.size(); ++i)
    {
        peak = std::max ({ peak, std::fabs (static_cast<double> (a.l[i])), std::fabs (static_cast<double> (a.r[i])) });
        diff = std::max ({ diff, std::fabs (static_cast<double> (a.l[i]) - b.l[i]), std::fabs (static_cast<double> (a.r[i]) - b.r[i]) });
    }
    return 20.0 * std::log10 (std::max (diff, 1e-12) / peak);
}

/** True when some value of `key` changes the sound of one of the scripts, or `inSilence` when nothing is heard at all (a patch sent nowhere says nothing about a knob). */
bool heard (paudit::Rig& rig, const Ovs& state, const ParamInfo& p, bool inSilence)
{
    static const char* const kScripts[] = { "default", "legatoVel", "scale", "seq", "host", "mpe", "chord8", "echo" };
    bool silent = true;
    for (const char* name : kScripts)
    {
        auto script = paudit::scriptByName (std::strcmp (name, "echo") == 0 ? "fast" : name);
        if (std::strcmp (name, "echo") == 0)
            script.frames = static_cast<int> (6.0 * paudit::kSr);   // slow delays and rates of several beats
        rig.begin (state);
        const auto reference = rig.render (script);
        for (size_t i = 0; i < reference.l.size() && silent; ++i)
            silent = std::fabs (reference.l[i]) < 1e-5f && std::fabs (reference.r[i]) < 1e-5f;
        for (float norm : { 1.0f, 0.0f, 0.37f, 0.72f })
        {
            rig.begin (state);
            rig.set (p.key, constrainValue (p, fromNormalised (p, norm)));
            if (differenceDb (reference, rig.render (script)) > paudit::kNoiseFloorDb)
                return true;
        }
    }
    return silent && inSilence;
}
} // namespace

int main (int argc, char** argv)
{
    std::regex only (".*"), onlyBase (".*");
    bool list = false, dimmed = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--page") == 0 && i + 1 < argc)
            only = std::regex (argv[++i]);
        else if (std::strcmp (argv[i], "--base") == 0 && i + 1 < argc)
            onlyBase = std::regex (argv[++i]);
        else if (std::strcmp (argv[i], "--dimmed") == 0)
            dimmed = true;
        else if (std::strcmp (argv[i], "--list") == 0)
            list = true;
        else
        {
            std::puts ("usage: synthyboy_knob_audit [--page REGEX] [--base REGEX] [--dimmed] [--list]");
            return 2;
        }
    }
    ui::QGroup::setWideDevice (true);   // sixteen knobs: every group of a page is published at once
    paudit::Rig rig;
    if (! rig.ok())
        return 3;
    int findings = 0, checked = 0;
    for (auto& page : pages())
    {
        if (! std::regex_search (page.name, only))
            continue;
        const std::regex switches (page.switches);
        for (const auto& base : page.bases)
        {
            if (! std::regex_search (base.name, onlyBase))
                continue;
            Inst inst;
            int fxType = 0;
            for (const auto& o : base.ov)
                if (o.key == "fxi01.type")
                    fxType = static_cast<int> (o.value);
            struct State { std::string name; Ovs ov; };
            std::vector<State> states { { "-", base.ov } };
            for (size_t i = 0; i < paramCount(); ++i)
            {
                const auto& p = paramTable()[i];
                if (! std::regex_search (p.key, switches))
                    continue;
                int row = 0;
                if (fxType > 0 && std::sscanf (p.key, "fxi01.p%2d", &row) == 1)
                {
                    if (const auto* s = fxInstanceSource (fxType, row - 1))
                        for (float v : stepsOf (*s))
                            states.push_back ({ std::string (s->key) + "=" + paudit::fmtG (v), base.ov + Ovs { { p.key, toNormalised (*s, v) } } });
                    continue;
                }
                for (float v : stepsOf (p))
                    if (std::strcmp (p.key, "osc1.type") != 0)
                        states.push_back ({ std::string (p.key) + "=" + paudit::fmtG (v), base.ov + Ovs { { p.key, v } } });
            }
            const auto targetsOf = [&] (const State& state)
            {
                inst.begin (state.ov);
                page.update (inst);
                std::set<int> targets;
                for (int code : inst.q)
                    if (const int t = QRouter::targetOfCode (code); t >= 0)
                        targets.insert (t);
                return targets;
            };
            const auto shownKey = [&] (int t) -> std::string
            {
                int row = 0;
                if (fxType > 0 && std::sscanf (paramTable()[t].key, "fxi01.p%2d", &row) == 1)
                    if (const auto* s = fxInstanceSource (fxType, row - 1))
                        return s->key;
                return paramTable()[t].key;
            };
            std::set<int> ofBase;   // every knob of the page in some state
            if (list || dimmed)
                for (const auto& state : states)
                    for (int t : targetsOf (state))
                        ofBase.insert (t);
            if (list)
            {
                std::printf ("%s | %s |", page.name.c_str(), base.name.c_str());
                for (int t : ofBase)
                    std::printf (" %s", shownKey (t).c_str());
                std::puts ("");
                continue;
            }
            std::set<std::string> deadInBase;
            for (const auto& state : states)
            {
                std::set<int> targets = targetsOf (state);
                if (dimmed)
                {
                    std::set<int> left;
                    std::set_difference (ofBase.begin(), ofBase.end(), targets.begin(), targets.end(), std::inserter (left, left.end()));
                    targets = left;
                }
                for (int t : targets)
                {
                    const auto shown = shownKey (t);
                    if (deadInBase.count (shown) != 0)
                        continue;
                    ++checked;
                    if (heard (rig, state.ov, paramTable()[t], ! dimmed) != dimmed)
                        continue;
                    if (state.name == "-")
                        deadInBase.insert (shown);   // reported once for the base
                    ++findings;
                    std::printf ("%s | %s | %s | %s\n", page.name.c_str(), base.name.c_str(), state.name.c_str(), shown.c_str());
                    std::fflush (stdout);
                }
            }
        }
    }
    if (! list)
        std::fprintf (stderr, "%d knob states checked, %d %s\n", checked, findings, dimmed ? "dimmed although heard" : "without effect");
    return findings > 0 ? 1 : 0;
}
