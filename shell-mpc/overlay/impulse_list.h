// SynthyBoy - MPC overlay: the IMPULSE list of the Convolve effect: "None", the impulses the preset holds, and below them the places a WAV file can be loaded from (the SD card, the plugin's
// content folder, the USB drives), browsed one folder at a time (content_browser.h). The rows go into the shared list popup of the host.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "../native_choice_list.h"
#include "../ui/content_name.h"
#include "content_browser.h"
#include "instance_view.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace synthyboy_mpc { namespace overlay {

class ImpulseList
{
public:
    bool isOpen() const noexcept { return param_ >= 0; }
    /** The table index of the impulse choice the list was opened for (-1 closed). */
    int param() const noexcept { return param_; }

    /** Opens the list for the choice parameter `param`, whose value now is `choice` (0 None, n the n-th impulse of the preset). */
    void open (IInstanceView& inst, int param, int choice)
    {
        param_ = param;
        choice_ = choice;
        chosen_ = false;
        lead_.clear();
        places_.clear();
        lead_.push_back ("None");
        places_.push_back (0);
        const auto content = inst.content();
        for (size_t i = 0; content != nullptr && i < content->impulses.size(); ++i)
        {
            const auto& ref = content->impulses[i];
            if (ref.file.empty())
                continue;
            lead_.push_back (ui::contentname::display (ref.name, ref.file));
            places_.push_back (static_cast<int> (i) + 1);
        }
        std::vector<IInstanceView::ContentRoot> roots;
        inst.contentRoots (roots);
        std::vector<ContentBrowser::Root> from;
        for (const auto& r : roots)
            from.push_back ({ r.label, r.path, r.hidden });
        browser_.setRoots (std::move (from));
        browser_.setRootTitle ("IMPULSE");
        browser_.open (kWavFiles);
        cells_.restart();
        fill();
    }

    /** Publishes the rows and takes the presses: `onChoice (n)` a row of the preset (0 None), `onFile (path)` a file to load. The rows stay until close (). */
    template <class Choice, class File>
    void publish (IInstanceView& inst, Choice&& onChoice, File&& onFile)
    {
        if (! isOpen())
            return;
        nativeui::choicelist::ChoiceList::Data data;
        data.header = title_.c_str();
        data.items = items_.data();
        data.count = static_cast<int> (items_.size());
        data.current = current_;
        data.headerBack = ! browser_.atRoots();
        data.rowOpensLevel = opens_.data();
        bool leave = false, moved = false;
        cells_.publish (inst, data,
            [&] (int row)
            {
                const int lead = browser_.atRoots() ? static_cast<int> (lead_.size()) : 0;
                if (chosen_ || row < 0 || row >= data.count)
                    return;
                if (row < lead)
                {
                    onChoice (places_[static_cast<size_t> (row)]);
                    finish (inst);
                    return;
                }
                const auto action = browser_.tap (row - lead + 1);   // row 0 of the browser is its header
                moved = action == ContentBrowser::Action::Changed;
                if (action == ContentBrowser::Action::Chosen)
                {
                    onFile (browser_.chosen());
                    finish (inst);
                }
            },
            [&] { leave = true; },
            [&] { moved = browser_.tap (0) == ContentBrowser::Action::Changed; });
        if (leave)
            close (inst);
        else if (moved)
        {
            cells_.restart();
            fill();
        }
    }

    void close (IInstanceView& inst)
    {
        if (! isOpen())
            return;
        param_ = -1;
        cells_.hide (inst);
    }

private:
    static constexpr int kWavFiles = 1;   // the browser lists WAV files, as for a sample

    void finish (IInstanceView& inst)
    {
        chosen_ = true;
        inst.requestScreenListClose();
    }
    void fill()
    {
        title_ = browser_.title();
        items_.clear();
        opens_.clear();
        current_ = -1;
        if (browser_.atRoots())
            for (size_t i = 0; i < lead_.size(); ++i)
            {
                if (places_[i] == choice_)
                    current_ = static_cast<int> (i);
                items_.push_back (lead_[i].c_str());
                opens_.push_back (0);
            }
        const auto& rows = browser_.rows();
        for (size_t i = 1; i < rows.size(); ++i)
        {
            items_.push_back (rows[i].text.c_str());
            opens_.push_back (rows[i].kind == 1 ? 1 : 0);
        }
    }

    ContentBrowser browser_;
    nativeui::choicelist::ChoiceList cells_;
    std::vector<std::string> lead_;   // None and the impulses of the preset
    std::vector<int> places_;         // the value of convolve.ir behind each of them
    std::vector<const char*> items_;
    std::vector<uint8_t> opens_;
    std::string title_;
    int param_ = -1, choice_ = 0, current_ = -1;
    bool chosen_ = false;
};

}} // namespace synthyboy_mpc::overlay
