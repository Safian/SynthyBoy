// The host write of a native UI handle is taken by the handler of the range the handle falls in (native_ui_params.h kWriteRanges): every offset of the bank belongs to exactly one range, every
// range names a writer that has exactly one handler in synthyboy_mpc_param_write.inc (kNativeWriters), and the range predicates of native_ui_params.h agree with the writer table.
// Usage: native_param_dispatch_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <cstdio>
#include <string>

static int fails = 0;
static void check (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::printf ("FAIL %s\n", what.c_str());
        ++fails;
    }
}

int main()
{
    namespace nu = synthyboy_mpc::nativeui;
    using W = nu::Writer;
    constexpr int kWriters = static_cast<int> (W::kCount);

    // Every handler of the table is present, in the order of the enum.
    check (static_cast<int> (sizeof (kNativeWriters) / sizeof (kNativeWriters[0])) == kWriters, "one handler per writer");
    for (int w = 0; w < kWriters; ++w)
        check (static_cast<int> (kNativeWriters[w].writer) == w && kNativeWriters[w].write != nullptr, "handler " + std::to_string (w) + " is set");

    // Every offset of the bank is claimed by exactly one range, and writerOf finds that range.
    int claimedRanges[kWriters] = {};
    for (const nu::WriteRange& range : nu::kWriteRanges)
        ++claimedRanges[static_cast<int> (range.writer)];
    for (int w = 0; w < kWriters; ++w)
        check (claimedRanges[w] > 0, "writer " + std::to_string (w) + " has a range");
    for (int offset = 0; offset < nu::kCount; ++offset)
    {
        int claims = 0;
        W owner = W::Ignored;
        for (const nu::WriteRange& range : nu::kWriteRanges)
            if (offset >= range.first && offset < range.last)
            {
                ++claims;
                owner = range.writer;
            }
        const std::string at = "offset " + std::to_string (offset);
        check (claims == 1, at + " is claimed by " + std::to_string (claims) + " ranges");
        check (nu::writerOf (offset) == owner, at + ": writerOf names the range that claims it");

        // The predicates of native_ui_params.h and the plugin's own field maps agree with the table.
        auto is = [&] (W w) { return owner == w; };
        check (nu::isModTargetsOffset (offset) == is (W::ModTargets), at + ": ModTargets");
        check (nu::isMacroTargetOffset (offset) == is (W::MacroTarget), at + ": MacroTarget");
        check (nu::isMixerControlOffset (offset) == is (W::MixerControl), at + ": MixerControl");
        check (nu::isModDetailControlOffset (offset) == is (W::ModDetailControl), at + ": ModDetailControl");
        check (nu::isModBoardControlOffset (offset) == is (W::ModBoardControl), at + ": ModBoardControl");
        check (nu::isNoteMaskOffset (offset) == is (W::NoteMask), at + ": NoteMask");
        check (nu::isLfoPickOffset (offset) == is (W::LfoPick), at + ": LfoPick");
        check (nu::isFxBandsOffset (offset) == is (W::FxBands), at + ": FxBands");
        check (nu::isFilterChainMenu (offset) == is (W::FilterChainMenu), at + ": FilterChainMenu");
        check (nu::isOscDetailOffset (offset) == is (W::OscDetail), at + ": OscDetail");
        check (nu::isChoiceListOffset (offset) == is (W::ChoiceListOpener), at + ": ChoiceListOpener");
        check (nu::isOscDetailPresentationOffset (offset) == is (W::OscDetailPresentation), at + ": OscDetailPresentation");
        check ((nu::isPzToolbarOffset (offset) || offset == nu::kFilterDualAvailable) == is (W::PzToolbar), at + ": PzToolbar");
        check ((PluginInstance::nativeOscSettingField (offset) >= 0) == is (W::OscSettings), at + ": OscSettings");
        check (offset == nu::kTextEditKey ? is (W::TextKey) : ! is (W::TextKey), at + ": TextKey");
        check ((offset == nu::kPlayList) == is (W::PlayList), at + ": PlayList");
        check ((offset == nu::kListClose) == is (W::ListClose), at + ": ListClose");
        check ((offset == nu::kContentUndoRev) == is (W::ContentUndoRev), at + ": ContentUndoRev");
        check ((offset == nu::kOscWaveView) == is (W::OscWaveView), at + ": OscWaveView");
        check ((offset == nu::kMasterScaleInput) == is (W::MasterScaleInput), at + ": MasterScaleInput");
        check ((offset == nu::kLfoTargetsAction) == is (W::LfoTargetsAction), at + ": LfoTargetsAction");
        if (PluginInstance::nativePlayEnvLfoField (offset) >= 0)
            check (is (W::PlayEnvLfo), at + ": a Play envelope / LFO field is written by its handler");
        // What only the plugin writes is never given to a handler that writes.
        const bool pluginOnly = nu::isNativeTextOffset (offset) || nu::isMacroTextOffset (offset) || offset == nu::kMacroSubpage
            || (nu::isTextEditOffset (offset) && offset != nu::kTextEditKey) || nu::isTextGateOffset (offset) || nu::isMixerStereoOffset (offset)
            || nu::isMixerSoloVisualOffset (offset) || nu::isMixerMuteVisualOffset (offset) || nu::listFlagBit (offset) >= 0 || nu::isFxCpuOffset (offset)
            || nu::isOscWarpEnabledOffset (offset) || offset == nu::kMasterView || offset == nu::kPlayLfoStandard || offset == nu::kChoiceListOpen
            || offset == nu::kListTitle || offset == nu::kFxEditorPower || offset == nu::kOscWaveViewShown || offset == nu::kOscSettingsView
            || (offset >= nu::kOscAbcTitle && offset < nu::kFxHeader);
        check (! pluginOnly || is (W::Ignored), at + ": a handle only the plugin writes is Ignored");
    }
    check (nu::writerOf (-1) == W::Ignored && nu::writerOf (nu::kCount) == W::Ignored, "outside the bank nothing is written");

    if (fails == 0)
        std::printf ("native_param_dispatch_host: %d offsets in %d ranges of %d writers: ok\n", nu::kCount, nu::kWriteRangeCount, kWriters);
    return fails == 0 ? 0 : 1;
}
