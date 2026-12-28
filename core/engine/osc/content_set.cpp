// SynthyBoy - engine: the decoded content of a state.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "content_set.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "../dsp/util.h"
#include "synthyboy/convolve_shape.h"
#include "synthyboy/filter_drawing.h"
#include "synthyboy/wavetable_catalogue.h"
#include "synthyboy/wavetable_file.h"
#include "wavetable_registry.h"

namespace synthyboy
{
namespace synth
{
namespace
{
/** A drawn curve sampled at `count` positions (x = i / (count - 1)); empty for fewer than two points. */
std::vector<float> sampleCurveN (const std::vector<ContentPoint>& pts, int count)
{
    std::vector<float> out;
    if (pts.size() < 2)
        return out;
    out.resize (static_cast<size_t> (count));
    size_t seg = 0;
    for (int i = 0; i < count; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (count - 1);
        while (seg + 2 < pts.size() && x > pts[seg + 1].x)
            ++seg;
        const ContentPoint& a = pts[seg];
        const ContentPoint& b = pts[seg + 1];
        float v;
        if (x <= a.x)
            v = a.y;
        else if (x >= b.x)
            v = b.y;
        else
        {
            const float t = (x - a.x) / std::max (b.x - a.x, 1.0e-9f);
            v = a.y + (b.y - a.y) * powerShape (t, a.power);
        }
        out[static_cast<size_t> (i)] = clamp01 (v);
    }
    return out;
}
} // namespace

std::vector<float> sampleCurve257 (const std::vector<ContentPoint>& pts)
{
    return sampleCurveN (pts, 257);
}

std::vector<float> sampleCurve513 (const std::vector<ContentPoint>& pts)
{
    return sampleCurveN (pts, 513);
}

/** The same file: only a checksum says that its bytes are the same too. */
static bool sameFile (const ContentFileRef& a, const ContentFileRef& b) { return ! a.sha256.empty() && a.tie() == b.tie(); }

std::unique_ptr<ContentSet> ContentSet::build (const StateContent& content, const IContentStore* store, unsigned spectralMask, const ContentSet* previous)
{
    auto set = std::make_unique<ContentSet>();
    for (const ContentRemap& r : content.remaps)
        if (r.osc >= 1 && r.osc <= 4 && r.slot >= 1 && r.slot <= kNumRemapSlots)
            set->remap[r.osc - 1][r.slot - 1] = sampleCurve257 (r.points);
    for (const ContentRemap& r : content.spectralFilters)
        if (r.osc >= 1 && r.osc <= 4)
        {
            set->specFilterX[r.osc - 1].clear();
            set->specFilterY[r.osc - 1].clear();
            set->specFilterX[r.osc - 1].reserve (r.points.size());
            set->specFilterY[r.osc - 1].reserve (r.points.size());
            for (const ContentPoint& p : r.points)
            {
                set->specFilterX[r.osc - 1].push_back (p.x);
                set->specFilterY[r.osc - 1].push_back (p.y);
            }
        }
    // the X-Shaper transfer curves of the distortion: 513 points each (empty = the identity)
    for (int q = 0; q < 2; ++q)
        set->shaper[q] = sampleCurve513 (q == 0 ? content.shaperA : content.shaperB);
    for (const ContentFilterDrawing& drawing : content.filterDrawings)
        if (const int filter = filterDrawingIndex (drawing.filter); filter >= 0)
            poleZeroGraphsOf (drawing, set->filterGraphs[filter]);
    if (store == nullptr)
        return set;
    std::vector<uint8_t> bytes;
    bool tableOwnedByThisSet[4] = { false, false, false, false };
    for (const ContentWavetable& w : content.wavetables)
    {
        // one set of rules for every wavetable file (wavetable_file.h): the frame conventions, the `clm ` chunk, a single cycle of any length, the size limits; a file that follows the
        // convention (2048 samples per frame) decodes to the same samples as it always did. A refused file is a missing table: the saw plays.
        if (w.osc < 1 || w.osc > 4)
            continue;
        bool createdNew = false;
        std::shared_ptr<const Wavetable> wt;
        const std::string refKey = WavetableRegistry::keyForContentRef (w.ref.sha256);
        if (! refKey.empty())
        {
            wt = WavetableRegistry::instance().getOrBuildWith (refKey, [store, &w, &bytes] () -> std::unique_ptr<Wavetable>
            {
                if (! store->readFileBounded (w.ref, bytes, kMaxWavetableFileBytes, nullptr))
                    return nullptr;
                WavetableParse parsed = parseWavetableWav (bytes.data(), bytes.size());
                if (! parsed.ok)
                    return nullptr;
                if (w.ref.pack == kUserWavetablePack)
                    scaleWavetableToPeak (parsed.data.samples);
                return makeWavetableFromSamples (parsed.data.samples.data(), parsed.data.frames, parsed.data.floating);
            }, &createdNew);
        }
        else
        {
            if (! store->readFileBounded (w.ref, bytes, kMaxWavetableFileBytes, nullptr))
                continue;
            WavetableParse parsed = parseWavetableWav (bytes.data(), bytes.size());
            if (! parsed.ok)
                continue;
            if (w.ref.pack == kUserWavetablePack)
                scaleWavetableToPeak (parsed.data.samples);
            wt = WavetableRegistry::instance().getOrBuildFromSamples (parsed.data.samples.data(), parsed.data.frames, &createdNew, nullptr, parsed.data.floating);
        }
        if (wt)
        {
            const int slot = w.osc - 1;
            set->userTable[slot] = std::move (wt);
            tableOwnedByThisSet[slot] = createdNew;
        }
    }
    for (int o = 0; o < 4; ++o)
    {
        if (! set->userTable[o] || ! tableOwnedByThisSet[o])
            continue;
        bool seenEarlier = false;
        for (int j = 0; j < o; ++j)
            if (set->userTable[j].get() == set->userTable[o].get())
            {
                seenEarlier = true;
                break;
            }
        if (! seenEarlier)
            set->bytes += set->userTable[o]->memoryBytes();
    }
    for (size_t slot = 0; slot < content.impulses.size() && slot < std::size (set->impulse); ++slot)
    {
        if (previous != nullptr && previous->impulse[slot] != nullptr && sameFile (previous->impulseRef[slot], content.impulses[slot]))
        {
            set->impulse[slot] = previous->impulse[slot];
            set->impulseRef[slot] = previous->impulseRef[slot];
            set->bytes += set->impulse[slot]->data.size() * sizeof (float);
            continue;
        }
        if (!store->readFile (content.impulses[slot], bytes))
            continue;
        std::vector<float> l, r;
        sampleosc::WavInfo info;
        if (sampleosc::readWav (bytes.data(), bytes.size(), l, r, info, nullptr) && !l.empty())
        {
            static std::atomic<uint64_t> serials { 0 };
            auto imp = std::make_shared<ContentSet::Impulse>();
            imp->serial = serials.fetch_add (1, std::memory_order_relaxed) + 1;
            l.resize (std::min (l.size(), static_cast<size_t> (fx::kConvolveMaxIrFrames)));   // Convolve reads no more
            imp->frames = static_cast<int> (l.size());
            imp->rate = info.sampleRate > 0 ? static_cast<double> (info.sampleRate) : 48000.0;
            imp->data.resize (l.size() * 2);
            for (size_t i = 0; i < l.size(); ++i)
            {
                imp->data[i * 2] = l[i];
                imp->data[i * 2 + 1] = i < r.size() ? r[i] : l[i];
            }
            set->bytes += imp->data.size() * sizeof (float);
            set->impulse[slot] = std::move (imp);
            set->impulseRef[slot] = content.impulses[slot];
        }
    }
    for (const ContentSample& s : content.samples)
    {
        if (s.osc < 1 || s.osc > kNoiseSampleOsc)
            continue;
        const size_t slot = static_cast<size_t> (s.osc - 1);
        const bool analyse = s.osc <= 4 && ((spectralMask >> slot) & 1u) != 0;
        if (previous != nullptr && previous->sample[slot].valid && sameFile (previous->sampleRef[slot], s.ref) && previous->sample[slot].manualSlices == s.slices
            && (! analyse || previous->sample[slot].analysis.valid()))
        {
            set->sample.owned[slot] = previous->sample.owned[slot];
            set->sampleRef[slot] = s.ref;
            set->bytes += static_cast<size_t> (set->sample[slot].data.numFrames()) * 2 * sizeof (float) * 2;
            continue;
        }
        if (!store->readFile (s.ref, bytes))
            continue;
        auto made = std::make_shared<ContentSet::Sample>();
        ContentSet::Sample& dst = *made;
        if (!dst.data.loadFromMemory (bytes.data(), bytes.size(), s.ref.name.empty() ? nullptr : s.ref.name.c_str()))
            continue;
        dst.view = dst.data.view();
        dst.valid = dst.view.isValid();
        if (!dst.valid)
            continue;
        dst.manualSlices = s.slices;
        if (s.osc <= 4)
            dst.onsets = dst.data.detectOnsets (256);
        set->bytes += static_cast<size_t> (dst.data.numFrames()) * 2 * sizeof (float) * 2;
        if (analyse)
            dst.analysis.build (dst.view);
        set->sample.owned[slot] = std::move (made);
        set->sampleRef[slot] = s.ref;
    }
    std::vector<uint8_t>().swap (bytes);
    for (const ContentInstrument& in : content.instruments)
    {
        if (in.osc < 1 || in.osc > 4)
            continue;
        const int slot = in.osc - 1;
        if (previous != nullptr && previous->instrument[slot] != nullptr && sameFile (previous->instrumentRef[slot], in.ref))
        {
            set->instrument[slot] = previous->instrument[slot];
            set->instrumentRef[slot] = previous->instrumentRef[slot];
            continue;
        }
        if (!store->readFile (in.ref, bytes))
            continue;
        const std::string text (bytes.begin(), bytes.end());
        const multisample::SfzInstrument sfz = multisample::parseSfz (text);
        // the samples are files of the same pack below the folder of the SFZ file
        std::string folder = in.ref.file;
        const size_t slash = folder.find_last_of ('/');
        folder = slash == std::string::npos ? std::string() : folder.substr (0, slash + 1);
        auto reader = [&] (const std::string& rel, std::vector<uint8_t>& out)
        {
            ContentFileRef ref;
            ref.pack = in.ref.pack;
            ref.file = folder + rel;
            return store->readFile (ref, out);
        };
        auto inst = std::make_shared<multisample::Instrument>();
        if (inst->build (sfz, reader) > 0)
        {
            set->instrument[slot] = std::move (inst);
            set->instrumentRef[slot] = in.ref;
        }
    }
    return set;
}
} // namespace synth
} // namespace synthyboy
