// SynthyBoy - model-specific passive Filter STYLE names through the actual VST dispatcher.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <tuple>
#include "../synthyboy_mpc.cpp"

int main()
{
    PluginInstance plugin;
    AEffect effect {};
    effect.object = &plugin;
    int failures = 0, checked = 0;
    const auto index = [] (const std::string& key) {
        return static_cast<int> (synthyboy::findParamByKey (key.c_str()) - synthyboy::paramTable());
    };
    for (int filter : { 1, 2 })
    {
        const std::string prefix = "filter" + std::to_string (filter) + ".";
        const int power = index (prefix + "on"), model = index (prefix + "model"), style = index (prefix + "style");
        // A passive display must work without publishing any native edit proxy.
        plugin.nativeFilter.publish (0, nullptr);
        for (bool on : { false, true })
            for (int type = 0; type < 27; ++type)
            {
                const int count = synthyboy::filters::filterModelStyleCount (type);
                const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (type, synthyboy::filters::filterModelStyleNames (type));
                for (int choice = 0; choice < count; ++choice)
                {
                    plugin.paramMirror[power].store (on ? 1.0f : 0.0f);
                    plugin.paramMirror[model].store (static_cast<float> (type));
                    plugin.paramMirror[style].store (static_cast<float> (choice));
                    char text[256] {};
                    dispatch (&effect, effGetParamDisplay, style, 0, text, 0);
                    const bool correct = names != nullptr && std::strcmp (text, names[choice]) == 0
                        && plugin.paramMirror[style].load() == static_cast<float> (choice)
                        && plugin.paramMirror[power].load() == (on ? 1.0f : 0.0f);
                    if (! correct)
                    {
                        std::fprintf (stderr, "FAIL F%d %s model%d style%d: '%s', expected '%s'\n", filter, on ? "ON" : "OFF", type, choice, text, names != nullptr ? names[choice] : "");
                        ++failures;
                    }
                    ++checked;
                }
            }
    }
    // The passive dials read the raw value handles: the text carries the unit (the same text as the active native dials) and the host label is empty
    for (int filter : { 1, 2 })
        for (const auto& [name, plain, expected] : { std::tuple<const char*, float, const char*> { "cutoff", 12000.0f, "12.00 kHz" }, { "cutoff", 57.9f, "57.9 Hz" },
                                                     { "drive", 3.3f, "+3.3 dB" }, { "mix", 100.0f, "100.0%" } })
        {
            const int param = index ("filter" + std::to_string (filter) + "." + name);
            plugin.paramMirror[param].store (plain);
            char text[256] {}, label[256] { 'x' };
            dispatch (&effect, effGetParamDisplay, param, 0, text, 0);
            dispatch (&effect, effGetParamLabel, param, 0, label, 0);
            if (std::strcmp (text, expected) != 0 || label[0] != '\0')
            {
                std::fprintf (stderr, "FAIL F%d %s %g: display '%s' (expected '%s'), label '%s' (expected empty)\n", filter, name, static_cast<double> (plain), text, expected, label);
                ++failures;
            }
            ++checked;
        }
    // The lookups by key are tables built once: the table by position answers as the rule by key does for every parameter, and the dials named here are in it
    {
        const synthyboy::ParamInfo* table = synthyboy::paramTable();
        const int count = static_cast<int> (synthyboy::paramCount());
        int dials = 0, different = 0;
        for (int i = 0; i < count; ++i)
        {
            const bool byTable = isPassiveFilterDial (table[i]);
            different += byTable != passiveFilterDialByKey (table[i]) ? 1 : 0;
            dials += byTable ? 1 : 0;
        }
        const bool named = isPassiveFilterDial (table[index ("filter1.cutoff")]) && isPassiveFilterDial (table[index ("filter2.formant.spread")]) && isPassiveFilterDial (table[index ("filter2.pan")])
            && ! isPassiveFilterDial (table[index ("filter1.style")]) && ! isPassiveFilterDial (table[index ("filter1.on")]) && ! isPassiveFilterDial (table[index ("master.volume")]);
        const FilterStyleParams& fs = filterStyleParams();
        const bool styles = fs.style[0] == table + index ("filter1.style") && fs.style[1] == table + index ("filter2.style")
            && fs.model[0] == table + index ("filter1.model") && fs.model[1] == table + index ("filter2.model") && &fs == &filterStyleParams();
        namespace n = synthyboy_mpc::nativeui::lfo;
        const bool lfo = PluginInstance::nativeLfoInfo (n::kShape) == synthyboy::findParamByKey ("lfo1.shape") && PluginInstance::nativeLfoInfo (n::kShape) != nullptr
            && PluginInstance::nativeLfoInfo (n::kAction) == nullptr && PluginInstance::nativeLfoInfo (-1) == nullptr && PluginInstance::nativeLfoInfo (n::kCount) == nullptr;
        if (different != 0 || dials == 0 || (dials % 2) != 0 || ! named || ! styles || ! lfo)
        {
            std::fprintf (stderr, "FAIL key tables: %d of %d parameters differ from the rule by key, %d dials, named %d, style parameters %d, lfo fields %d\n", different, count, dials, named, styles, lfo);
            ++failures;
        }
        ++checked;
    }
    {
        namespace n = synthyboy_mpc::nativeui;
        namespace cl = n::choicelist;
        std::array<n::FxCell, n::FilterSlots> cells {};
        auto items = std::make_unique<cl::Items>();
        const int menu = synthyboy_mpc::hostmap::kNativeUiBase + n::kFilterStyleMenu;
        for (int filter : { 1, 2 })
        {
            const std::string prefix = "filter" + std::to_string (filter) + ".";
            const int style = index (prefix + "style");
            for (int model : { 0, 5, 14 })
            {
                const int count = synthyboy::filters::filterModelStyleCount (model);
                const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
                const n::FxCell cell { style, style, n::kFxFirstDomain + n::kFxStyleBase + model };
                plugin.paramMirror[style].store (0.0f);
                cells[n::FilterStyle] = cell;
                plugin.nativeFilter.publish (filter, cells.data());
                plugin.nativeFilterPoll (&effect);
                int current = -1;
                const bool open = plugin.choiceItems (menu, *items, current);
                char text[256] {};
                dispatch (&effect, effGetParamDisplay, menu, 0, text, 0);
                bool ok = open == (count > 1) && plugin.nativeFilterStyleMode() == (count > 1 ? 1.0f : 0.5f)
                    && std::strcmp (text, names[0]) == 0;
                if (open)
                {
                    float written = 0.0f;
                    plugin.applyChoiceSelection (&effect, menu, items->values[count - 1]);
                    ok = ok && items->count == count && current == 0
                        && plugin.nativeFilter.take (n::FilterStyle, cell, written)
                        && written == 1.0f;
                }
                if (! ok)
                    std::fprintf (stderr, "FAIL shared STYLE: F%d model %d, rows %d, value '%s'\n", filter, model, items->count, text);
                failures += ok ? 0 : 1;
                ++checked;
            }
        }
    }
    std::printf ("Filter raw STYLE display: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", checked, failures);
    return failures ? 1 : 0;
}
