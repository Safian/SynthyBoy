// SynthyBoy - MPC overlay: what the page of an oscillator draws ON its display from the parameters (the display itself is osc_display.h): the start and the end of a sample region
// (the parts outside are dimmed, a marker at each end). Thin crisp lines in the library palette, no glow.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "../ui/ui.h"
#include "instance_view.h"
#include "play_osc.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace overlay {

struct OscMarks
{
    bool region = false;                    // a sample oscillator with a file: start / end of the region (0 .. 1 over the file)
    float start = 0.0f, end = 1.0f;

    static OscMarks of (const IInstanceView& v, int sel)
    {
        OscMarks m;
        const int osc = playosc::oscNumber (sel);
        if (osc < 1)
            return m;
        const std::string p = "osc" + std::to_string (osc) + ".";
        auto val = [&] (const char* k, float def) { const synthyboy::ParamInfo* pi = synthyboy::findParamByKey ((p + k).c_str()); return pi != nullptr ? v.param (static_cast<int> (pi - synthyboy::paramTable())) : def; };
        if (static_cast<int> (std::lround (val ("type", 0.0f))) != synthyboy::kOscTypeSample)
            return m;
        if (const std::shared_ptr<const synthyboy::StateContent> content = v.content())
            for (const synthyboy::ContentSample& sample : content->samples)
                m.region = m.region || sample.osc == osc;
        m.start = std::clamp (val ("sample.start", 0.0f) / 100.0f, 0.0f, 1.0f);
        m.end = std::clamp (val ("sample.end", 100.0f) / 100.0f, 0.0f, 1.0f);
        return m;
    }
    bool any() const noexcept { return region; }
    bool operator== (const OscMarks& o) const noexcept { return region == o.region && start == o.start && end == o.end; }

    /** Over the display rectangle `r`, on the same scale as the waveform: `plot` is the rectangle the display draws in (empty: the inner margin of the display, ui::display plotOf). */
    void draw (gpu::SceneBuilder& sb, const ui::Rect& r, const ui::Rect& plot) const
    {
        if (! region)
            return;
        ui::Cell cell (sb, r, 0);
        const ui::theme::Look& T = ui::theme::L();
        const ui::Rect in = plot.empty() ? r.inset (8) : plot;
        const float pad = plot.empty() ? 6.0f : 0.0f;
        const float x0 = static_cast<float> (in.x), x1 = static_cast<float> (in.right()), top = static_cast<float> (in.y) + pad, bottom = static_cast<float> (in.bottom()) - pad;
        auto a = [] (uint32_t rgb, int al) { return (rgb << 8) | static_cast<uint32_t> (al); };
        sb.style (1.0f, false);
        sb.paintOff();
        const float xs = x0 + start * (x1 - x0 - 1.0f), xe = x0 + end * (x1 - x0 - 1.0f);
        if (xs > x0)
            sb.rect (x0, top, xs, bottom, a (T.panel0, 170));
        if (xe < x1)
            sb.rect (xe, top, x1, bottom, a (T.panel0, 170));
        for (float x : { xs, xe })
            sb.line (x, top, x, bottom, 1.5f, a (T.text, 255));
        sb.text (xs + 6.0f, top + 22.0f, T.fLabel - 2.0f, "START", a (T.textDim, 255));
        sb.text (std::max (xs + 70.0f, xe - 52.0f), top + 22.0f, T.fLabel - 2.0f, "END", a (T.textDim, 255));
    }
};

}} // namespace synthyboy_mpc::overlay
