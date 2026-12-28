// SynthyBoy - MPC plugin-drawn layer: the FX DISPLAY component (FxDisplay), delegating each effect's
// dark-glass + glowing-cyan visualization to its dedicated header under shell-mpc/ui/fx_displays/.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core.h"
#include "fx_displays/common.h"
#include "fx_displays/compressor.h"
#include "fx_displays/delay.h"
#include "fx_displays/distortion.h"
#include "fx_displays/eq.h"
#include "fx_displays/filter.h"
#include "synthyboy/fx_types.h"

namespace synthyboy_mpc { namespace ui {

class FxDisplay : public Component
{
public:
    enum class Kind : uint8_t
    {
        None, Eq, Compressor, Delay, Filter, Distortion
    };

    using EqBand = fxdisp::EqBand;
    using EqState = fxdisp::EqState;
    using CompState = fxdisp::CompState;
    using DelayState = fxdisp::DelayState;
    using FilterState = fxdisp::FilterState;
    using DistState = fxdisp::DistState;
    using Echo = fxdisp::DelayEcho;

    static constexpr int kPoints = 192;

    Kind kind = Kind::None;
    EqState eq;
    CompState comp;
    DelayState delay;
    FilterState filter;
    DistState dist;
    Rect ground = {};   // the panel around the window the graph covers as well (empty: the window alone)
    char title[24] = {};

    FxDisplay() = default;

    Size minSize() const override { return { 200, 120 }; }

    void setKind (Kind k, const char* name = nullptr)
    {
        kind = k;
        setText (title, sizeof title, name != nullptr ? name : "");
    }

    /** The display of an effect type: only the effects whose graph is a control (it can be dragged) have one. */
    static Kind kindOfType (int fxType) noexcept
    {
        switch (fxType)
        {
            case synthyboy::kFxTypeEq: return Kind::Eq;
            case synthyboy::kFxTypeCompressor: return Kind::Compressor;
            case synthyboy::kFxTypeDelay: return Kind::Delay;
            case synthyboy::kFxTypeFilter: return Kind::Filter;
            case synthyboy::kFxTypeDistortion: return Kind::Distortion;
            default: return Kind::None;
        }
    }

    void setKindFromType (int fxType)
    {
        switch (kindOfType (fxType))
        {
            case Kind::Eq: setKind (Kind::Eq, "EQUALIZER"); break;
            case Kind::Compressor: setKind (Kind::Compressor, "COMPRESSOR"); break;
            case Kind::Delay: setKind (Kind::Delay, "ECHOES"); break;
            case Kind::Filter: setKind (Kind::Filter, "FILTER RESPONSE"); break;
            case Kind::Distortion: setKind (Kind::Distortion, "WAVESHAPER"); break;
            default: setKind (Kind::None, ""); break;
        }
    }

    static float bandDb (int bandIndex, const EqBand& b, float f, float fs = 48000.0f) noexcept
    {
        return fxdisp::eqBandDb (bandIndex, b, f, fs);
    }

    static void delayLines (const DelayState& d, float& left, float& right) noexcept
    {
        fxdisp::delayLines (d, left, right);
    }

    static int delayEchoes (const DelayState& d, float spanMs, Echo* out) noexcept
    {
        return fxdisp::delayEchoes (d, spanMs, out);
    }

    void draw (gpu::SceneBuilder& sb) const override
    {
        if (kind == Kind::None)
            return;
        Pen p (sb, enabled_ || inactive_, inactive_);
        Cell cell (sb, ground.w > 0 ? ground : rect_);
        if (ground.w > 0)
            Pen (sb, true).rect (ground, theme::rgba (inactive_ ? theme::kNativePanelOff : theme::kNativePanel));
        fxdisp::drawInsetFrame (p, rect_);
        const Rect plot = fxdisp::innerRect (rect_, 12, 12);
        if (plot.w < 40 || plot.h < 30)
            return;
        switch (kind)
        {
            case Kind::Eq: fxdisp::drawEq (p, sb, rect_, plot, eq, kPoints); break;
            case Kind::Compressor: fxdisp::drawCompressor (p, sb, rect_, plot, comp, kPoints); break;
            case Kind::Delay: fxdisp::drawDelay (p, sb, plot, delay); break;
            case Kind::Filter: fxdisp::drawFilter (p, sb, rect_, plot, filter); break;
            case Kind::Distortion: fxdisp::drawDistortion (p, sb, rect_, plot, dist, kPoints); break;
            default: break;
        }
    }

    /** Distortion's input-level marks move independently of its transfer curve. Draw after the page's cache cells. */
    void drawLive (gpu::SceneBuilder& sb) const
    {
        if (kind != Kind::Distortion || ! enabled_ || dist.inLevel <= 0.0f)
            return;
        const Rect plot = fxdisp::innerRect (rect_, 12, 12);
        Pen p (sb, true, inactive_);
        fxdisp::drawDistortionLive (p, plot, dist);
    }

protected:
    void drawBody (Pen&) const override {}
};

}} // namespace synthyboy_mpc::ui
