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
    plugin.audioMaster = [] (AEffect*, VstInt32, VstInt32, VstIntPtr, void*, float) -> VstIntPtr { return 0; };
    int failures = 0, checked = 0;
    namespace n = synthyboy_mpc::nativeui;
    const auto check = [&] (bool ok, const char* message) {
        ++checked;
        if (! ok)
        {
            std::fprintf (stderr, "FAIL %s\n", message);
            ++failures;
        }
    };
    // These are the bounds the host keypad uses to obtain and send normalised values.
    for (const auto& [slot, min, max] : { std::tuple<int, int, int> { n::FilterPoint, 1, 64 },
             { n::FilterX, 0, 127 }, { n::FilterY, 0, 100 }, { n::FilterCurve, -20, 20 },
             { n::FilterGridX, 2, 32 }, { n::FilterGridY, 2, 32 }, { n::FilterAction, 0, 11 } })
    {
        VstParameterProperties props {};
        check (dispatch (&effect, effGetParameterProperties, PluginInstance::nativeUiBase() + n::kFilterValueBase + slot, 0, &props, 0)
                   && (props.flags & kVstParameterUsesIntegerMinMax) != 0 && props.minInteger == min && props.maxInteger == max,
               "Filter keypad and button group publish their plain range");
        if (slot != n::FilterAction)
        {
            const bool bend = slot == n::FilterCurve;
            const int stepFlag = bend ? kVstParameterUsesFloatStep : kVstParameterUsesIntStep;
            const float normStep = (bend ? 0.5f : 1.0f) / (max - min);
            check ((props.flags & stepFlag) != 0 && props.stepInteger == 1 && props.largeStepInteger == 1
                   && std::fabs (props.stepFloat - normStep) < 1.0e-6f,
                   "Filter keypad publishes step metadata on the plain and normalised scales");
        }
    }
    PluginInstance::OverlayView view (plugin);
    for (int filter : { 1, 2 })
    {
        view.setNativePzToolbar (filter, n::pz::Both);
        for (int action = n::pz::Back; action <= n::pz::Apply; ++action)
        {
            const int slot = 2 * (action - 1) + filter - 1;
            const int param = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + n::pzToolbarOffset (slot));
            plugin.nativePzActions.report (plugin.nativePzActions.at (slot));
            pluginSetParameter (&effect, param, 1.0f);
            pluginSetParameter (&effect, param, 0.0f);  // the native Button releases its momentary action
            int got = 0;
            check (view.takeNativePzAction (filter, got) && got == action, "PZ toolbar preserves the exact action and filter");
        }

        const int slot = 2 * (n::pz::Apply - 1) + filter - 1;
        const int param = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + n::pzToolbarOffset (slot));
        pluginSetParameter (&effect, param, 1.0f);
        view.setNativePzToolbar (0, n::pz::None);
        view.setNativePzToolbar (filter, n::pz::Both);
        int got = 0;
        check (! view.takeNativePzAction (filter, got), "PZ Apply expires when the editor closes");
    }
    {
        const int fields[] { n::FilterPoint, n::FilterX, n::FilterY, n::FilterCurve, n::FilterGridX, n::FilterGridY };
        n::FxCell cells[n::FilterSlots] {};
        float values[n::kFilterCurveStateValues] {};
        values[n::FilterGridX - n::FilterPoint] = (4.0f - 2.0f) / (32.0f - 2.0f);
        values[n::kFilterCurveFields + n::FilterGridX - n::FilterPoint] = 4.0f;
        for (const int field : fields)
            cells[field] = { 0, 0, n::kFxDial };
        view.setNativeFilterControls (3, cells, values, nullptr);
        const int filterBase = PluginInstance::nativeUiBase() + n::kFilterValueBase;
        const auto write = [&] (int field, float value) {
            plugin.nativeFilter.report (plugin.nativeFilter.at (field));
            pluginSetParameter (&effect, synthyboy_mpc::hostmap::internalToHost (filterBase + field), value);
        };
        for (const int field : fields)
            check (n::choicelist::slotOfHandle (filterBase + field) < 0, "a number of the curve editor has no list");
        float chosen = 0.0f;
        write (n::FilterGridX, 4.0f / 30.0f);
        check (view.takeNativeFilterSlot (n::FilterGridX, cells[n::FilterGridX], chosen)
                   && std::lround (2.0f + chosen * 30.0f) == 6,
               "GRID X takes 6 in its own range");
        write (n::FilterY, 0.85f);
        cells[n::FilterY].source = 1;
        view.setNativeFilterControls (3, cells, values, nullptr);
        check (! view.takeNativeFilterSlot (n::FilterY, cells[n::FilterY], chosen),
               "A pending scalar edit expires when the selected point changes");
    }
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
                                                     { "drive", 3.3f, "3.3%" }, { "mix", 100.0f, "100.0%" } })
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
    // Mixer labels use the same host display with units included, independent of the current page or power state.
    for (const auto& [key, plain, expected] : { std::tuple<const char*, float, const char*> { "osc1.level", 75.0f, "75.0%" },
        { "osc4.pan", -20.0f, "L 10" }, { "noise.pan", 0.0f, "C" }, { "noise.bus1_send", 12.5f, "12.5%" }, { "filter2.level", -6.0f, "-6.0 dB" },
        { "bus1.level", 3.0f, "+3.0 dB" }, { "bus2.level", -12.0f, "-12.0 dB" }, { "master.volume", -18.0f, "-18.0 dB" } })
    {
        const int param = index (key);
        plugin.paramMirror[param].store (plain);
        char text[256] {}, label[256] { 'x' };
        dispatch (&effect, effGetParamDisplay, param, 0, text, 0);
        dispatch (&effect, effGetParamLabel, param, 0, label, 0);
        if (std::strcmp (text, expected) != 0 || label[0] != '\0')
        {
            std::fprintf (stderr, "FAIL Mixer %s: display '%s' (expected '%s'), label '%s'\n", key, text, expected, label);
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
            const bool byTable = usesFormattedNativeValue (table[i]);
            different += byTable != formattedNativeValueByKey (table[i]) ? 1 : 0;
            dials += byTable ? 1 : 0;
        }
        const bool named = usesFormattedNativeValue (table[index ("filter1.cutoff")]) && usesFormattedNativeValue (table[index ("filter2.formant.spread")]) && usesFormattedNativeValue (table[index ("filter2.pan")])
            && ! usesFormattedNativeValue (table[index ("filter1.style")]) && ! usesFormattedNativeValue (table[index ("filter1.on")]) && usesFormattedNativeValue (table[index ("master.volume")]) && usesFormattedNativeValue (table[index ("osc3.level")]) && ! usesFormattedNativeValue (table[index ("osc3.on")]);
        const FilterStyleParams& fs = filterStyleParams();
        const bool styles = fs.style[0] == table + index ("filter1.style") && fs.style[1] == table + index ("filter2.style")
            && fs.model[0] == table + index ("filter1.model") && fs.model[1] == table + index ("filter2.model") && &fs == &filterStyleParams();
        namespace n = synthyboy_mpc::nativeui::lfo;
        const bool lfo = PluginInstance::nativeLfoInfo (n::kShape) == synthyboy::findParamByKey ("lfo1.shape") && PluginInstance::nativeLfoInfo (n::kShape) != nullptr
            && PluginInstance::nativeLfoInfo (n::kLayout) == nullptr && PluginInstance::nativeLfoInfo (-1) == nullptr && PluginInstance::nativeLfoInfo (n::kCount) == nullptr;
        if (different != 0 || dials < 23 || ! named || ! styles || ! lfo)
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
            const int modelIndex = index (prefix + "model");
            for (int model : { 0, 5, 14 })
            {
                const int count = synthyboy::filters::filterModelStyleCount (model);
                const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
                const n::FxCell cell { style, style, n::kFxFirstDomain + n::kFxStyleBase + model };
                plugin.uiWrite (modelIndex, synthyboy::toNormalised (synthyboy::paramTable()[modelIndex], static_cast<float> (model)));
                                plugin.uiWrite (style, 0.0f);
                cells[n::FilterStyle] = cell;
                cells[n::FilterModel] = { modelIndex, modelIndex, n::kFxFirstDomain + n::kFxModel };
                plugin.nativeFilter.publish (filter, cells.data());
                plugin.nativeFilterPoll (&effect);
                int current = -1;
                const bool open = plugin.choiceItems (menu, *items, current);
                char text[256] {};
                dispatch (&effect, effGetParamDisplay, menu, 0, text, 0);
                // the list is grouped over every model: one row per (model, style), the model is the group (a model with one style is a final row of the first level)
                const int expectedRoot = [] { int roots = 0; for (int m = 0; m < n::filterstyles::kModels; ++m) roots += synthyboy::filters::filterModelStyleCount (m) > 0 ? 1 : 0; return roots; }();
                bool ok = open && items->count == n::filterstyles::rowCount() && items->rootCount == expectedRoot
                    && current == n::filterstyles::flatIndex (model, 0) && (count < 2 || std::strcmp (text, names[0]) == 0);
                // the last style of the shown model, written as one row
                const int pick = n::filterstyles::flatIndex (model, count - 1);
                if (ok)
                {
                    plugin.applyChoiceSelection (&effect, menu, items->values[pick]);
                    const auto& mi = synthyboy::paramTable()[modelIndex];
                    const auto& si = synthyboy::paramTable()[style];
                    ok = std::lround (synthyboy::fromNormalised (mi, plugin.qReadNorm (modelIndex))) == model
                        && std::lround (synthyboy::fromNormalised (si, plugin.qReadNorm (style))) == count - 1;
                }
                if (! ok)
                    std::fprintf (stderr, "FAIL grouped STYLE: F%d model %d, rows %d roots %d/%d current %d/%d value '%s' open %d\n", filter, model, items->count, items->rootCount, expectedRoot, current, n::filterstyles::flatIndex (model, 0), text, open ? 1 : 0);
                failures += ok ? 0 : 1;
                ++checked;
            }
        }
    }
    // The top dials, caption and frame follow one model. Off selectors retain the engine text; the model text is empty when the shown style carries the same name.
    for (int filter : { 1, 2 })
    {
        const int base = PluginInstance::nativeUiBase();
        const std::string prefix = "filter" + std::to_string (filter) + ".";
        const int model = index (prefix + "model"), style = index (prefix + "style");
        plugin.overlayView.setNativePzToolbar (filter, 0);
        char title[256] {};
        dispatch (&effect, effGetParamDisplay, base + n::kPzSource, 0, title, 0);
        check (std::strcmp (title, filter == 1 ? "FILTER 1 DRAWING" : "FILTER 2 DRAWING") == 0, "One PZ caption follows its owner");
        for (int m = 0; m < n::filterstyles::kModels; ++m)
        {
            const bool formant = m == synthyboy_mpc::overlay::FilterUi::kModelFormant;
            n::FxCell cells[n::FilterSlots] {};
            int readout[n::FilterSlots] {};
            readout[n::FilterModel] = model + 1;
            readout[n::FilterStyle] = style + 1;
            plugin.paramMirror[model].store (static_cast<float> (m));
            plugin.paramMirror[style].store (0.0f);
            for (int axis : { n::FilterFormantX, n::FilterFormantY })
            {
                const int slot = n::filterDialSlot (axis);
                check (n::filterDialRow (slot, formant) == (formant ? axis : slot), "Physical slot resolves the current axis");
                if (formant)
                    readout[axis] = index (prefix + (axis == n::FilterFormantX ? "formant.x" : "formant.y")) + 1;
            }
            plugin.overlayView.setNativeFilterControls (filter, cells, nullptr, nullptr, readout);
            for (int axis : { n::FilterFormantX, n::FilterFormantY })
            {
                const int offset = n::kFilterValueBase + axis;
                const char* expected = axis == n::FilterFormantX ? (formant ? "X" : "CUTOFF") : (formant ? "Y" : "RESO");
                char text[256] {};
                dispatch (&effect, effGetParamDisplay, base + offset, 0, text, 0);
                check (std::strcmp (text, expected) == 0 && plugin.nativeUiValue (offset) == (formant ? 1.0f : 0.0f),
                       "Read-only axis captions and image frame agree");
            }
            for (int raw : { model, style })
            {
                const int menu = raw == style ? n::kFilterStyleMenu : n::kFilterModelMenu;
                char actual[256] {}, expected[256] {};
                dispatch (&effect, effGetParamDisplay, base + menu, 0, actual, 0);
                dispatch (&effect, effGetParamDisplay, raw, 0, expected, 0);
                char styleText[256] {};
                dispatch (&effect, effGetParamDisplay, style, 0, styleText, 0);
                const bool namedByStyle = raw == model && *styleText && std::strcmp (expected, styleText) == 0;
                if (namedByStyle)
                    expected[0] = '\0';
                check ((namedByStyle || *actual) && std::strcmp (actual, expected) == 0 && plugin.nativeFilterMenu (menu).cell().target < 0,
                       "Shared passive model and style readouts retain the engine label without edit targets");
            }
        }
    }
    // Shown labels keep the exact display format and follow the filter without accepting writes.
    for (int filter : { 1, 2 })
    {
        const std::string prefix = "filter" + std::to_string (filter) + ".";
        const int model = index (prefix + "model");
        n::FxCell cells[n::FilterSlots] {};
        cells[n::FilterModel] = { model, model, n::kFxFirstDomain + n::kFxModel };
        plugin.overlayView.setNativeFilterControls (filter, cells, nullptr, nullptr);
        for (int m = 0; m < n::filterstyles::kModels; ++m)
        {
            plugin.paramMirror[model].store (static_cast<float> (m));
            check (plugin.nativeUiValue (n::kFilterFamily) == (m == 5 ? 1.0f : m == 6 ? 0.5f : 0.0f), "Filter family selects the model layout");
        }
        const char* suffixes[] { "destination", "bus1_send", "bus2_send", "level", "pan" };
        for (int i = 0; i < n::kFilterOutCount; ++i)
        {
            const int real = index (prefix + suffixes[i]), offset = n::kFilterOut + i;
            const int host = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + offset);
            plugin.uiWrite (real, filter == 1 ? 0.0f : 1.0f);
            const float before = plugin.qReadNorm (real);
            char actual[256] {}, expected[256] {};
            pluginDispatcher (&effect, effGetParamDisplay, host, 0, actual, 0);
            dispatch (&effect, effGetParamDisplay, real, 0, expected, 0);
            check (host >= 0 && plugin.filterOutTarget (offset) == real && pluginGetParameter (&effect, host) == before
                   && expected[0] != 0 && std::strcmp (actual, expected) == 0, "OUT displays the shown filter's engine value");
            pluginSetParameter (&effect, host, 1.0f - before);
            check (plugin.qReadNorm (real) == before, "OUT is a read-only mirror");
        }
    }
    {
        // The Filter and the NOTE / VELO pages keep their own view and slots while the other one is open.
        const int cutoff = index ("filter2.cutoff");
        n::FxCell filterCells[n::FilterSlots] {}, curveCells[n::FilterSlots] {};
        filterCells[n::FilterCutoff] = { cutoff, cutoff, n::kFxDial };
        curveCells[n::FilterY] = { 0, 0, n::kFxDial };
        float values[n::kFilterCurveStateValues] {};
        values[n::FilterY - n::FilterPoint] = 0.25f;
        auto& view = plugin.overlayView;
        const auto keeps = [&] (int filter, int curve, const char* what) {
            check (plugin.nativeUiValue (n::kFilterBase) == static_cast<float> (filter) / n::kFilterLastViewFrame
                       && plugin.nativeUiValue (n::kCurveView) == static_cast<float> (curve) / n::kFilterLastViewFrame
                       && plugin.nativeFilter.at (n::FilterCutoff).cell().target == cutoff
                       && plugin.nativeUiValue (n::kFilterValueBase + n::FilterY) == 0.25f, what);
        };
        view.setNativeFilterControls (2, filterCells, nullptr, nullptr);
        view.setNativeFilterControls (3, curveCells, values, nullptr);
        keeps (2, 3, "The curve page leaves the filter page as it was");
        view.suspendNativeFilter();
        view.setNativeFilterControls (2, filterCells, nullptr, nullptr);
        keeps (2, 3, "The filter page leaves the curve page as it was");
        view.suspendNativeFilter();
        keeps (2, 3, "A page that was left stays readable");
        float taken = 0.0f;
        plugin.nativeFilter.report (plugin.nativeFilter.at (n::FilterCutoff));
        pluginSetParameter (&effect, synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + n::kFilterValueBase + n::FilterCutoff), 0.9f);
        check (! view.takeNativeFilterSlot (n::FilterCutoff, filterCells[n::FilterCutoff], taken), "A page that was left takes no write");
    }
    check (plugin.filterOutTarget (n::kFilterOut) >= 0, "OUT stays readable after the page was left");
    plugin.overlayView.setNativeFilterControls (0, nullptr, nullptr, nullptr);
    check (plugin.filterOutTarget (n::kFilterOut) == -1 && plugin.nativeUiValue (n::kCurveView) > 0.0f, "A page above the filter hides the filter only");
    std::printf ("Filter raw STYLE display: %s (%d cases, %d failures)\n", failures ? "FAIL" : "PASS", checked, failures);
    return failures ? 1 : 0;
}
