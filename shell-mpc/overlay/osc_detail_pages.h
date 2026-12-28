// SynthyBoy - MPC overlay: what the detail pages of an oscillator (ui/osc_detail_layout.h) show besides their native cells.
//  * OscDetailRules: the parameters the pages depend on and the state behind every `Rule` of the table (is a control on the page, does it work now).
//  * OscDetailWindows: the drawing in the window of the page on screen, fed from those parameters and the picture's facts, and its handles. The envelope of a multisample is OscUi's (EnvGraph).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "../../core/engine/osc/morph.h"
#include "../../core/engine/osc/warp.h"
#include "../ui/band_display.h"
#include "../ui/grain_display.h"
#include "../ui/osc_detail_layout.h"
#include "../ui/remap_display.h"
#include "../ui/sample_region_display.h"
#include "../ui/unison_display.h"
#include "../ui/zone_display.h"
#include "../native_osc_detail.h"
#include "instance_view.h"
#include "osc_display.h"
#include "page_view.h"
#include "signal_rules.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace overlay {

class OscDetailRules
{
public:
    using Page = ui::oscdetail::Page;
    using Rule = ui::oscdetail::Rule;
    enum Key : int
    {
        PitchMode, RatioSource, PhaseMemory, PitchTrack, KeyLow, KeyHigh, VelLow, VelHigh,
        Voices, UnisonMode, Range, Detune, DetuneCurve, Width, Stack, StackRepeat, Warp1, Warp2, Warp1Amount, Warp2Amount,
        SampleStart, SampleEnd, LoopStart, LoopEnd, LoopXfade, LoopMode, SliceMode, SlicePlay, SliceRoot, Slice, ScanToBpm, PlayManual,
        DensityMode, LengthMode, LoopGrains, WindowShape, WindowAmount, WindowSkew, RandWindow, RandSkew,
        RemapOn, RemapSlot, MorphType, OwnEnvelope, FilterUse, BandLow, BandHigh, FilterCut,
        kOscKeys, MasterWidth = kOscKeys, kKeys
    };

    /** The parameters of the oscillator with the key prefix `prefix` ("osc1." .. "osc4."). */
    void bind (const std::string& prefix)
    {
        static constexpr const char* kNames[kOscKeys] = {
            "pitch_mode", "ratio_src", "phase_memory", "pitch_track", "map.key_low", "map.key_high", "map.vel_low", "map.vel_high",
            "unison.voices", "unison.mode", "unison.range", "unison.detune", "unison.detune_curve", "unison.spread", "unison.stack", "unison.stack_repeat", "warp.type", "warp2.type", "warp.amount", "warp2.amount",
            "sample.start", "sample.end", "sample.loop_start", "sample.loop_end", "sample.loop_xfade", "sample.loop_mode", "sample.slice_mode", "sample.slice_play",
            "sample.slice_root", "sample.slice", "sample.scan_to_bpm", "sample.manual",
            "gran.density_mode", "gran.length_mode", "gran.loop_grains", "gran.window_shape", "gran.window_amount", "gran.window_skew", "gran.rand_window", "gran.rand_skew",
            "remap.on", "remap.slot", "morph.type", "multi.override", "spec.flt_use", "spec.freq_lo", "spec.freq_hi", "spec.cut",
        };
        static_assert (kNames[kOscKeys - 1] != nullptr);
        for (int k = 0; k < kKeys; ++k)
        {
            const auto* info = synthyboy::findParamByKey (k < kOscKeys ? (prefix + kNames[k]).c_str() : "master.stereo_spread");
            index_[k] = info != nullptr ? static_cast<int> (info - synthyboy::paramTable()) : -1;
        }
    }

    /** `osc`: 1 .. 4. `scale`: the scale the transpose snap mask is (nativeui::oscdetail::snap::Scale), `snapNote`: its note bit. `cuts`: the recording has slices in its mode (Auto always has the first, Manual may have none). */
    void read (const IInstanceView& v, int osc, int type, bool multiFrame, int filterFrames, int scale, bool snapNote, bool cuts)
    {
        for (int k = 0; k < kKeys; ++k)
            value_[k] = index_[k] >= 0 ? v.param (index_[k]) : 0.0f;
        type_ = type;
        multiFrame_ = multiFrame;
        filterFrames_ = filterFrames;
        scale_ = scale;
        snapNote_ = snapNote;
        cuts_ = cuts;
        for (int slot = 0; slot < 2; ++slot)
            warpActs_[slot] = synthyboy::synth::warpReads (type_, choice (slot == 0 ? Warp1 : Warp2)).amount && ! signalrules::warpSilent (v, osc - 1, choice (slot == 0 ? Warp1 : Warp2));
        voices_ = std::clamp (choice (Voices), 1, v.unisonLimit());
        drawnFilter_ = false;
        if (type_ == synthyboy::kOscTypeSpectral)
            if (const auto content = v.content())
                for (const auto& filter : content->spectralFilters)
                    drawnFilter_ = drawnFilter_ || (filter.osc == osc && filter.points.size() >= 2);
    }

    float value (Key k) const noexcept { return value_[k]; }
    int choice (Key k) const noexcept { return static_cast<int> (std::lround (value_[k])); }
    bool on (Key k) const noexcept { return value_[k] >= 0.5f; }
    int param (Key k) const noexcept { return index_[k]; }
    int voices() const noexcept { return voices_; }
    int type() const noexcept { return type_; }

    /** The page exists for the type of the oscillator. */
    static bool fits (Page page, int type) noexcept
    {
        switch (page)
        {
            case Page::None: return false;
            case Page::SetupVoice: return true;
            case Page::SetupUnison: return type != synthyboy::kOscTypeSub;
            case Page::SetupSnap: case Page::FrameMap: return type == synthyboy::kOscTypeWavetable;
            case Page::SampleRegion: case Page::SampleSlices: return type == synthyboy::kOscTypeSample;
            case Page::GrainCloud: case Page::GrainWindow: case Page::GrainWarp: return type == synthyboy::kOscTypeGranular;
            case Page::MultiEnv: return type == synthyboy::kOscTypeMultisample;
            case Page::Spectral: return type == synthyboy::kOscTypeSpectral;
        }
        return false;
    }

    /** The rules follow what the engine reads (core/engine/osc, core/engine/voice). */
    bool holds (Rule rule) const noexcept
    {
        const bool wave = type_ == synthyboy::kOscTypeWavetable, sub = type_ == synthyboy::kOscTypeSub, sample = type_ == synthyboy::kOscTypeSample;
        const bool file = sample || type_ == synthyboy::kOscTypeGranular || type_ == synthyboy::kOscTypeSpectral;
        const bool tracks = on (PitchTrack), sliced = sample && (choice (SliceMode) == 1 || (choice (SliceMode) == 2 && cuts_)), ratio = wave && choice (PitchMode) == 1, otherOsc = ratio && choice (RatioSource) != 0;
        const bool morphs = choice (MorphType) != 0 && (choice (MorphType) != synthyboy::synth::kMorphTimeSkew || multiFrame_);   // Time Skew reads the other frames
        const int density = choice (DensityMode), length = choice (LengthMode), loop = choice (LoopMode), stack = choice (Stack);
        switch (rule)
        {
            case Rule::Always: return true;
            case Rule::Wave: return wave;
            case Rule::WaveFrames: return wave && multiFrame_;
            case Rule::NotSub: return ! sub;
            case Rule::BendPlace: return ! sub && ! holds (Rule::Fixed);
            case Rule::Bend: return wave ? tracks && ! otherOsc : ! sub && ! tracks && ! sliced;
            case Rule::Fixed: return wave && ! tracks && ! otherOsc;
            case Rule::RatioSource: return ratio;
            case Rule::Voices: return ! sub && voices_ >= 2;
            case Rule::DetuneCurve: return ! sub && (voices_ >= 4 || (voices_ >= 2 && choice (UnisonMode) == 4));   // a curve needs a voice between the outer pair; Random moves that pair too
            case Rule::StackRepeat: return (stack == 3 && voices_ >= 4) || (stack == 5 && voices_ >= 3);
            case Rule::FrameSpread: return wave && multiFrame_ && voices_ >= 2 && choice (MorphType) == 0;   // the voices of a morphed table share one frame
            case Rule::Warp1Spread: return wave && warpActs_[0] && voices_ >= 2;
            case Rule::Warp2Spread: return wave && warpActs_[1] && voices_ >= 2;
            case Rule::FileStart: return file;
            case Rule::FileSpan: return file && voices_ >= 2 && (sample || ! on (PlayManual));   // MANUAL holds every voice at one position
            case Rule::ScaleSet: return wave && scale_ != 0;
            case Rule::ScaleRoot: return wave && scale_ != 0 && scale_ != nativeui::oscdetail::snap::Custom && snapNote_;
            case Rule::LoopOn: return loop != 0 && ! (sliced && loop == 4);   // a slice ends at its marker in Tailed
            case Rule::LoopXfade: return loop != 0 && loop != 2 && ! (sliced && loop == 4);
            case Rule::LoopExit: return loop != 0 && loop != 4;   // Tailed leaves the loop at the release by itself
            case Rule::KeyTrack: return tracks && ! sliced;
            case Rule::SliceAuto: return choice (SliceMode) == 1;
            case Rule::SliceAny: return choice (SliceMode) != 0;
            case Rule::SliceOne: return choice (SliceMode) != 0 && choice (SlicePlay) == 1;
            case Rule::ToBpm: return on (ScanToBpm);
            case Rule::FreeScan: return ! on (ScanToBpm);   // the length in beats sets the speed
            case Rule::RegionStart: return ! sliced;        // a slice starts at its marker
            case Rule::RegionEnd: return ! sliced || (loop != 0 && loop != 4 && choice (SlicePlay) == 0);   // and ends at the next one, unless it plays on in a loop
            case Rule::DensityFree: return density == 0;
            case Rule::DensitySync: return density == 1;
            case Rule::DensityGrains: return density == 2;
            case Rule::LengthFree: return length == 0;
            case Rule::LengthSync: return length == 1;
            case Rule::LengthPercent: return length == 2;
            case Rule::GrainBase: return density == 2 && length == 2;   // GRAINS counts over this time (GrainRates::resolve), while PERCENT sets the length
            case Rule::GrainScan: return ! on (PlayManual);
            case Rule::GrainLoop: return loop != 0 && on (LoopGrains);
            case Rule::GrainWarp1: return synthyboy::synth::isPointwiseWarp (choice (Warp1)) && value (Warp1Amount) > 0.0f;
            case Rule::GrainWarp2: return synthyboy::synth::isPointwiseWarp (choice (Warp2)) && value (Warp2Amount) > 0.0f;
            case Rule::Warp1Var: return synthyboy::synth::warpReads (type_, choice (Warp1)).var;
            case Rule::Warp2Var: return synthyboy::synth::warpReads (type_, choice (Warp2)).var;
            case Rule::WindowSkew: return choice (WindowShape) < static_cast<int> (synthyboy::granular::WindowShape::trapezoid);
            case Rule::Warp1Value: return warpActs_[0];
            case Rule::Warp2Value: return warpActs_[1];
            case Rule::Remapped: return on (RemapOn) && multiFrame_;
            case Rule::MorphOn: return morphs;
            case Rule::MorphVoices: return morphs && voices_ >= 2;
            case Rule::OwnEnvelope: return on (OwnEnvelope);
            case Rule::SpectralScan: return ! on (PlayManual);
            case Rule::FilterTable: return on (FilterUse);
            case Rule::FilterFrames: return on (FilterUse) && filterFrames_ > 1;   // a table of one frame has no other to choose
            case Rule::FilterCurve: return on (FilterUse) || drawnFilter_;
        }
        return false;
    }

private:
    std::array<int, kKeys> index_ {};
    std::array<float, kKeys> value_ {};
    int type_ = 0, voices_ = 1, scale_ = 0;
    bool multiFrame_ = false, snapNote_ = false, drawnFilter_ = false, cuts_ = false, warpActs_[2] = {};
    int filterFrames_ = 0;
};

class OscDetailWindows
{
public:
    using Page = ui::oscdetail::Page;
    using K = OscDetailRules::Key;

    void update (Page page, const OscDetailRules& rules, const IInstanceView& v, int osc, const OscDisplay& display)
    {
        namespace d = ui::oscdetail;
        if (page != page_)
            dropGesture();
        page_ = page;
        const auto r = [&] (K key) { return rules.value (key); };
        const auto& facts = display.result();
        const bool file = display.hasPicture();
        window_ = onScreen (d::windowOf (page, rules.type() == synthyboy::kOscTypeWavetable));
        picture_ = {};
        shown_ = nullptr;
        edits_.fill (-1);
        switch (page)
        {
            case Page::SetupVoice:
                shown_ = &zone_;
                zone_.state = { rules.choice (K::KeyLow), rules.choice (K::KeyHigh), rules.choice (K::VelLow), rules.choice (K::VelHigh), true };
                edits_ = { rules.param (K::KeyLow), rules.param (K::KeyHigh), rules.param (K::VelLow), rules.param (K::VelHigh) };
                break;
            case Page::SetupUnison:
            {
                shown_ = &unison_;
                ui::UnisonDisplay::Params p;
                p.voices = rules.voices();
                p.mode = rules.choice (K::UnisonMode);
                p.range = r (K::Range);
                p.detune = r (K::Detune);
                p.curve = r (K::DetuneCurve);
                p.width = r (K::Width);
                p.masterWidth = r (K::MasterWidth);
                p.stack = rules.choice (K::Stack);
                p.repeat = rules.choice (K::StackRepeat);
                ui::UnisonDisplay::fill (unison_.state, p);
                break;
            }
            case Page::SampleRegion:
                region_.place (window_);
                picture_ = region_.plot();
                if (! file)
                    break;
                shown_ = &region_;
                region_.state = { r (K::SampleStart), r (K::SampleEnd), r (K::LoopStart), r (K::LoopEnd), rules.holds (d::Rule::LoopXfade) ? r (K::LoopXfade) : 0.0f,
                                  rules.holds (d::Rule::LoopOn), true };
                edits_ = { rules.holds (d::Rule::RegionStart) ? rules.param (K::SampleStart) : -1, rules.holds (d::Rule::RegionEnd) ? rules.param (K::SampleEnd) : -1, rules.param (K::LoopStart), rules.param (K::LoopEnd) };
                break;
            case Page::SampleSlices:
            {
                slices_.place (window_);
                picture_ = slices_.plot();
                if (! file)
                    break;
                shown_ = &slices_;
                auto& s = slices_.state;
                s.count = std::min (static_cast<int> (display.slices().size()), static_cast<int> (ui::SliceDisplay::kMaxSlices));
                std::copy_n (display.slices().begin(), s.count, s.cut);
                s.firstKey = rules.choice (K::SliceRoot);
                // ONE SLICE: the slice the first key plays (lib_osc.cpp)
                s.selected = rules.holds (d::Rule::SliceOne) && s.count > 0 ? static_cast<int> (std::lround (r (K::Slice) * 0.01f * static_cast<float> (s.count - 1))) : -1;
                break;
            }
            case Page::GrainCloud:
            case Page::GrainWarp:
                cloud_.place (window_);
                picture_ = cloud_.plot();
                if (! file)
                    break;
                shown_ = &cloud_;
                cloud_.state = { facts.grainPosition, facts.grainSeconds, facts.grainRateHz, facts.fileSeconds, rules.choice (K::WindowShape), r (K::WindowAmount), r (K::WindowSkew), true };
                break;
            case Page::GrainWindow:
                shown_ = &grain_;
                grain_.state = { rules.choice (K::WindowShape), r (K::WindowAmount), r (K::WindowSkew), r (K::RandWindow), r (K::RandSkew), true };
                break;
            case Page::FrameMap:
                shown_ = &remap_;
                picture_ = onScreen (d::kMapWave);
                window_ = onScreen (d::kMapCurve);
                readRemap (rules, v, osc);
                remap_.state.position = std::clamp (display.framePosition() * 0.01f, 0.0f, 1.0f);
                break;
            case Page::Spectral:
            {
                band_.place (window_);
                picture_ = band_.plot();
                if (! file)
                    break;
                shown_ = &band_;
                const bool curve = readFilter (display, r (K::FilterCut) * 0.005f);   // CUT 100 % moves the curve by half of the axis (spectral::buildFilterGains)
                band_.state = { r (K::BandLow), r (K::BandHigh), filterX_.data(), filterY_.data(), curve ? kFilterPoints : 0, true };
                edits_ = { rules.param (K::BandLow), rules.param (K::BandHigh), -1, -1 };
                break;
            }
            default: break;   // SNAP has a native keyboard, the envelope its own graph
        }
        if (shown_ != nullptr)
            shown_->place (window_);
    }

    void hide() noexcept
    {
        dropGesture();
        page_ = Page::None;
        shown_ = nullptr;
        picture_ = window_ = {};
    }

    const ui::Rect& window() const noexcept { return window_; }
    /** Where the oscillator's own picture is drawn (OscDisplay::drawData); empty: the page shows none. */
    const ui::Rect& picture() const noexcept { return picture_; }
    void draw (gpu::SceneBuilder& sb) const
    {
        if (shown_ != nullptr)
            shown_->draw (sb);
    }

    /** true: a handle has the finger. */
    bool touch (const TouchEvent& ev, IInstanceView& v, double nowMs)
    {
        if (ev.kind == TouchEvent::Down)
        {
            held_ = std::any_of (edits_.begin(), edits_.end(), [] (int p) { return p >= 0; }) ? shown_ : nullptr;
            if (held_ != nullptr)
                apply (held_->touchDown (ev.x, ev.y, nowMs), v);
            if (held_ != nullptr && ! held_->capturing())
                held_ = nullptr;
            return held_ != nullptr;
        }
        if (held_ == nullptr || held_ != shown_)
        {
            dropGesture();
            return false;
        }
        if (ev.kind == TouchEvent::Move)
            apply (held_->touchMove (ev.x, ev.y), v);
        else
        {
            apply (held_->touchUp (ev.x, ev.y), v);
            held_ = nullptr;
        }
        return true;
    }
    bool fingerDown() const noexcept { return held_ != nullptr; }
    void dropGesture() noexcept
    {
        if (held_ != nullptr)
            held_->touchUp (0, 0);
        held_ = nullptr;
    }

private:
    static ui::Rect onScreen (const ui::Rect& r) noexcept { return { r.x, r.y + page::kTabY, r.w, r.h }; }

    void readRemap (const OscDetailRules& rules, const IInstanceView& v, int osc)
    {
        auto& s = remap_.state;
        s.enabled = rules.on (K::RemapOn);
        s.count = 0;
        if (const auto content = v.content())
            for (const auto& curve : content->remaps)
                if (curve.osc == osc && curve.slot == rules.choice (K::RemapSlot) + 1)
                {
                    s.count = std::min (static_cast<int> (curve.points.size()), static_cast<int> (ui::RemapDisplay::kMaxPoints));
                    for (int i = 0; i < s.count; ++i)
                    {
                        s.x[i] = curve.points[static_cast<size_t> (i)].x;
                        s.y[i] = curve.points[static_cast<size_t> (i)].y;
                    }
                }
    }

    /** The filter curve as it stands on the frequency axis, moved by `shift`: level before its first and after its last point. false: there is none. */
    bool readFilter (const OscDisplay& display, float shift) noexcept
    {
        const auto& x = display.filterX();
        const auto& y = display.filterY();
        const size_t n = std::min (x.size(), y.size());
        if (n < 2)
            return false;
        size_t next = 0;
        for (int i = 0; i < kFilterPoints; ++i)
        {
            filterX_[i] = static_cast<float> (i) / (kFilterPoints - 1);
            const float place = filterX_[i] - shift;
            while (next < n && x[next] < place)
                ++next;
            const float width = next > 0 && next < n ? x[next] - x[next - 1] : 0.0f;
            filterY_[i] = next == 0 ? y[0] : next == n ? y[n - 1] : width > 0.0f ? y[next - 1] + (y[next] - y[next - 1]) * (place - x[next - 1]) / width : y[next];
        }
        return true;
    }

    void apply (const ui::Change& c, IInstanceView& v)
    {
        if (! c || c.id < 0 || c.id >= static_cast<int> (edits_.size()) || edits_[c.id] < 0)
            return;
        const auto& info = synthyboy::paramTable()[edits_[c.id]];
        v.writeParam (edits_[c.id], static_cast<float> (synthyboy::toNormalised (info, synthyboy::constrainValue (info, static_cast<float> (c.value)))));
    }

    Page page_ = Page::None;
    ui::Rect window_, picture_;
    ui::Component* shown_ = nullptr;
    ui::Component* held_ = nullptr;
    std::array<int, 4> edits_ { -1, -1, -1, -1 };   // the parameter of each handle of the shown component
    static constexpr int kFilterPoints = 257;
    std::array<float, kFilterPoints> filterX_ {}, filterY_ {};
    ui::ZoneDisplay zone_;
    ui::UnisonDisplay unison_;
    ui::SampleRegionDisplay region_;
    ui::SliceDisplay slices_;
    ui::GrainCloudDisplay cloud_;
    ui::GrainWindowDisplay grain_;
    ui::RemapDisplay remap_;
    ui::BandDisplay band_;
};

}} // namespace synthyboy_mpc::overlay
