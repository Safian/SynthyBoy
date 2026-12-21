// SynthyBoy - shared instance and page driver for the Mixer binding test and MPC simulator.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../page_view.h"
#include "../../ui/tests/theme_test_helper.h"
#include "synthyboy/params.h"

namespace demo
{
using namespace synthyboy_mpc;
using namespace synthyboy_mpc::overlay;

class Inst : public IInstanceView
{
public:
    Inst()
    {
        const synthyboy::ParamInfo* t = synthyboy::paramTable();
        for (size_t i = 0; i < synthyboy::paramCount(); ++i)
            v_[i] = t[i].def;
    }
    float param (int i) const noexcept override { return v_[i]; }
    uint64_t stateGeneration() const noexcept override { return generation; }
    bool padPressure (bool& on, float& percent) const noexcept override { on = padOn; percent = padPercent; return true; }
    void setPadPressure (bool on, float percent) noexcept override { padOn = on; padPercent = percent; ++padWrites; }
    bool outputLimiter (bool& on) const noexcept override { on = limiterOn; return true; }
    void setOutputLimiter (bool on) noexcept override { limiterOn = on; ++limiterWrites; }
    bool limiterOn = false;   // the default of the plugin (output_stage.h kOutputLimiterDefaultOn: off)
    int limiterWrites = 0;
    bool padOn = false;
    float padPercent = 35.0f;
    int padWrites = 0;
    bool clipFlag = false;
    bool takeClipFlag() noexcept override
    {
        const bool hit = clipFlag;
        clipFlag = false;
        return hit;
    }
    bool live (synthyboy::LiveValues& out) const noexcept override
    {
        out = liveValues;
        return haveLive;
    }
    double sampleRate() const noexcept override { return 48000.0; }
    void writeParam (int i, float norm) noexcept override
    {
        const synthyboy::ParamInfo& p = synthyboy::paramTable()[i];
        v_[i] = synthyboy::constrainValue (p, synthyboy::fromNormalised (p, norm));
    }
    void setQGroup (const int* t, int n) noexcept override
    {
        for (int i = 0; i < 16; ++i)
            q[i] = i < n ? t[i] : -1;
        qN = n;
    }
    void setUiFullOpen (bool open) noexcept override { fullOpen = open; }
    double bpm() const noexcept override { return 120.0; }
    int q[16] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };   // the Q slots the page published last (Q 1 .. Q 16)
    int qN = 0;
    uint64_t generation = 0;
    bool fullOpen = false;
    // the Play selectors and the chunk-only tab view state of the fake instance (what the real plugin keeps in playSel / tabViewState)
    int playSelection (int group) const noexcept override { return group >= 0 && group < 3 ? playSel[group] : 1; }
    void setPlaySelection (int group, int instance) noexcept override { if (group >= 0 && group < 3) { playSel[group] = instance; ++selectorWrites; } }
    int tabView (int what) const noexcept override { return what >= 0 && what < kTabViewFields ? tabViewV[what] : 0; }
    void setTabView (int what, int value) noexcept override { if (what >= 0 && what < kTabViewFields) { tabViewV[what] = value; ++selectorWrites; } }
    std::shared_ptr<const synthyboy::StateContent> content() const override { return contentV; }
    std::shared_ptr<const synthyboy::StateContent> contentV;   // null: no content (the default)
    int playSel[3] = { 1, 1, 1 }, tabViewV[kTabViewFields] = { 0, 0 }, selectorWrites = 0;
    int playLastSelector() const noexcept override { return 2; }
    int lastPlayed (int which) const noexcept override { return which == 1 ? lastKey : (which == 0 ? lastVel : -1); }   // the last note-on (the live marker of the NOTE / VELO editors)
    int lastKey = -1, lastVel = -1;
    static int idx (const std::string& key) { const auto* p = synthyboy::findParamByKey (key.c_str()); return p ? static_cast<int> (p - synthyboy::paramTable()) : -1; }
    void set (const std::string& key, float v) { const int i = idx (key); if (i >= 0) v_[i] = v; }
    // the NOTE / VELO curve editor's writes (IInstanceView::setScalarCurve): the last curve per source and the number of writes
    void setScalarCurve (int which, const std::vector<synthyboy::ContentPoint>& pts, bool /*commit*/ = true) override { if (which >= 0 && which < 2) { scalarCurve[which] = pts; ++scalarWrites; } }
    std::vector<synthyboy::ContentPoint> scalarCurve[2];
    int scalarWrites = 0;
    bool haveLive = false;
    synthyboy::LiveValues liveValues;

private:
    float v_[synthyboy::kMaxParams] = {};
};

/** A page of an element (any Ui with the page interface) driven like the overlay thread does it. */
template <class Ui, class Instance = Inst>
struct Rig
{
    Ui ui;
    Instance inst;
    UiStack stack;
    page::Input in;
    double now = 1000.0;
    explicit Rig (int instance = 1)
    {
        in.instance = instance;
        stack.openFull (Ui::kElementPage);
    }
    void refresh (int times = 1)
    {
        for (int i = 0; i < times; ++i)
        {
            now += 150.0;
            in.live = inst.haveLive ? &inst.liveValues : nullptr;
            ui.update (inst, stack, now, in);
        }
    }
};
} // namespace demo
