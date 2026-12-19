// Start-up work happens once per process or off the host's thread: the readout targets of the pages are built once however many instances ask and equal what an independent walk over the layout gives; a new
// instance builds no Play presentation in its constructor (the display thread's poll does, and the result equals a direct build); the constructor repeats only the default writes that carry a side effect.
// The preset index is parsed and hashed once per process.
// Usage: startup_once_host <repo>/content/presets
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

static int fails = 0;
static void check (bool ok, const char* what) { if (! ok) { std::printf ("FAIL %s\n", what); ++fails; } }

namespace ov = synthyboy_mpc::overlay;

/** The readout list as the layout says it: every view of overlay_layout.json built here, in layout order. */
static std::vector<int> targetsByWalk()
{
    std::vector<int> out, range;
    ov::FilterRendererStub stub;
    for (int i = 0; i < ov::layout::kNumViews; ++i)
    {
        range.clear();
        const ov::layout::View& v = ov::layout::kViews[i];
        if (v.kind == ov::layout::kKindFilter)
            ov::FilterView (stub, -1.0).targets (range);
        else if (v.kind == ov::layout::kKindPlay)
            ov::PlayView (v.index, -1.0).targets (range);
        else if (ov::layout::isPageKind (v.kind))
            ov::pages::make (v)->targets (range);
        mpckit::appendReadoutRange (out, range);
    }
    return out;
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: startup_once_host <presets dir>\n"); return 2; }

    // ---- the readout targets: built once per process, the values are the layout's
    {
        std::vector<int> a, b, c;
        const unsigned before = ov::SynthyBoyPageFactory::readoutBuilds();
        ov::SynthyBoyPageFactory::targetsOfAllPages (a);
        ov::SynthyBoyPageFactory::targetsOfAllPages (b);
        ov::SynthyBoyPageFactory().readoutTargets (c);
        check (ov::SynthyBoyPageFactory::readoutBuilds() == before + 1, "three requests for the readout targets construct the pages once");
        check (! a.empty() && a == b && a == c, "every request gets the same list");
        check (a == targetsByWalk(), "the list equals an independent walk over the layout");
        check (a.size() <= synthyboy::LiveValues::kMaxTargets, "the engine can publish the complete page readout plan");
    }

    // ---- the instance: the constructor builds no Play presentation and repeats only the default writes with a side effect
    {
        PluginInstance a, b;
        AEffect ea {}, eb {};
        ea.object = &a;
        eb.object = &b;
        check (a.engine != nullptr && b.engine != nullptr, "the instances have an engine");
        check (a.playPresentationRuns.load() == 0 && b.playPresentationRuns.load() == 0, "the constructor built no Play presentation on the host's thread");
        check (a.playPresentationDue.load() && b.playPresentationDue.load(), "the constructor asked for it");
        check (a.defaultParamWrites > 0 && a.defaultParamWrites * 20 < static_cast<int> (synthyboy::paramCount()), "the constructor wrote only the defaults that carry a side effect, not every parameter");
        bool mirrorOk = true;
        for (size_t i = 0; i < synthyboy::paramCount(); ++i)
            mirrorOk = mirrorOk && a.paramMirror[i].load() == synthyboy::paramTable()[i].def && a.engine->getParam (synthyboy::paramTable()[i].id) == synthyboy::paramTable()[i].def;
        check (mirrorOk, "mirror and engine hold every default");

        a.playPresentationPoll();   // the display thread's step
        check (a.playPresentationRuns.load() == 1 && ! a.playPresentationDue.load(), "the poll builds it once and clears the request");
        a.playPresentationPoll();
        check (a.playPresentationRuns.load() == 1, "a poll without a request builds nothing");
        b.preparePlayPresentation();   // the build as the constructor did it
        bool same = true;
        for (int offset = 0; offset < nativeui::kCount; ++offset)
            same = same && a.nativeUiValue (offset) == b.nativeUiValue (offset);
        check (same, "the presentation of the poll equals the direct build, handle by handle");
        check (a.preparedOscDue.load() && a.preparedEnvLfoDue.load() && a.preparedOscTabDue.load(), "the poll published the Play and Osc presentations for the reports");

        a.synchronousLoads.store (true);
        const unsigned runs = a.playPresentationRuns.load();
        a.requestPlayPresentation();
        check (a.playPresentationRuns.load() == runs + 1 && ! a.playPresentationDue.load(), "an offline (synchronous) load builds it before the call returns");
    }

    // ---- the preset index: parsed and hashed once per process, however many instances load the list
    {
        namespace id = synthyboy_mpc::index_detail;
        const unsigned parsesBefore = id::parseCount().load(), hashesBefore = id::hashCount().load();
        std::string source;
        const auto first = synthyboy_mpc::loadPrograms (argv[1], &source);
        check (source == "index" && ! first.empty(), "the committed index is used");
        const unsigned parses = id::parseCount().load() - parsesBefore, hashes = id::hashCount().load() - hashesBefore;
        check (parses <= 1 && hashes <= 1, "the first load parses and hashes at most once");
        for (int i = 0; i < 3; ++i)
        {
            const auto again = synthyboy_mpc::loadPrograms (argv[1], &source);
            check (again.size() == first.size() && source == "index", "a later instance gets the same list from the index");
        }
        check (id::parseCount().load() - parsesBefore == parses && id::hashCount().load() - hashesBefore == hashes, "three more loads parse and hash nothing");
    }

    std::printf ("%s: %d failed\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
