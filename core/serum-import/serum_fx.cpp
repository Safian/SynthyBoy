// SynthyBoy - core/serum-import: effect racks, modulation matrix, curves and the final sweep of the Serum 2 importer.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <map>

#include "serum_importer.h"
#include "sha256.h"
#include "../engine/fx/classic_reverb_cut.h"
#include "../engine/fx/fx_distortion_table.h"
#include "../engine/fx/fx_budget.h"
#include "synthyboy/filters/filter_types.h"
#include "synthyboy/params.h"
#include "synthyboy/quality.h"
#include "synthyboy/fx_rack.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/modulation.h"
#include "synthyboy/user_content.h"
#include "serum_helpers.h"

namespace synthyboy
{
namespace serumimport
{
namespace
{
double clampd (double v, double lo, double hi) { return std::max (lo, std::min (hi, v)); }
constexpr double kSerumEqFreq1 = 209.6, kSerumEqFreq2 = 2040.7, kSerumEqReso = 60.0; // the Serum 2.1.5 defaults of the equalizer bands (measured: tools/ref-compare/eqdef.py)
constexpr double kSerumDistortionFreq = 0.5343, kSerumDistortionBw = 1.95; // the Serum 2.1.5 defaults of the distortion filter (m-549)
constexpr double kSerumVintageParam = 70.0;           // the Serum 2.1.5 default of the Vintage reverb Scale, Scale B, Mode and Freq C (m-549)
constexpr double kSerumLimitRatio = 1.0e5; // a Serum compressor RATIO from here on is the LIMIT detent (the file stores 1,000,000)

// Threshold (dB) of the finite-ratio single-band compressor: the source reduces the held note by (1 - 1 / ratio) of the level of the instantaneous stereo peak above a threshold that depends
// on the Thresh knob only (the same values at ratio 8 and 16, fitted on 53 held-note captures, m-438). It lies kSingleBandThresholdBelowCeilingDb under the peak ceiling of the limiter
// (`convert` of kParamThresh); the source stops reducing near -97 dB, which the threshold floor -112.9 dB reproduces (knob 1.0).
constexpr double kSingleBandThresholdBelowCeilingDb = 0.40, kSingleBandThresholdFloorDb = -109.66;
double singleBandThresholdDb (double ceilingDb)
{
    return std::max (kSingleBandThresholdFloorDb, ceilingDb - kSingleBandThresholdBelowCeilingDb);
}

// Pre-delay (ms) of the source Reverb and Convolution with the pre-delay tempo sync on, at 120 BPM: the stored knob value (0 .. about 1.55, in seconds when the sync is off) selects one of
// 27 note values (triplet, straight and dotted steps from 1/256 to 1/1; measured as the onset of a 100 % wet Hall for 140 knob values, the same on Hall, Space and Abyss). The upper edges
// of the steps are the geometric middles of the brackets of the sweep (the bracket ratios are 1.04 .. 1.2); a value above the last edge is the 2 s step.
double syncedPreDelayMs (double knob)
{
    struct Step { double upTo, ms; };
    static const Step steps[] = {
        { 5.0e-8, 5.2083 }, { 1.22e-6, 5.8594 }, { 1.54e-5, 7.8125 }, { 7.34e-5, 10.4167 }, { 2.74e-4, 11.7188 }, { 7.29e-4, 15.625 }, { 1.728e-3, 20.8333 }, { 3.447e-3, 23.4375 },
        { 6.494e-3, 31.25 }, { 1.1548e-2, 41.6667 }, { 1.8302e-2, 46.875 }, { 2.9007e-2, 62.5 }, { 4.340e-2, 83.3333 }, { 6.494e-2, 93.75 }, { 9.173e-2, 125.0 }, { 0.12957, 166.6667 },
        { 0.17278, 187.5 }, { 0.24406, 250.0 }, { 0.30726, 333.3333 }, { 0.40972, 375.0 }, { 0.51586, 500.0 }, { 0.64937, 666.6667 }, { 0.81754, 750.0 }, { 1.0292, 1000.0 },
        { 1.2793, 1333.3333 }, { 1.549, 1500.0 } };
    for (const Step& s : steps)
        if (knob < s.upTo) return s.ms;
    return 2000.0;
}

// IR GAIN of our convolver (dB) for the stored IpTrim knob: the knob spans -34 .. +6 dB linearly at 1 dB per dB and is the peak of the played impulse (the impulse is peak normalised after its resampling, so the
// level follows from the knob alone, for every library file: m-387); earlier knots compressed above -8 dB only because the test preset clipped the +-4.0 host output rail (m-344).
double convolveIrGainDb (double ipTrim)
{
    return std::clamp (ipTrim, -34.0, 6.0);
}

// Delay term (ms) of the imported Hall fall time for the Hall Delay knob (0 .. 100 %): the source tail needs t30 = sqrt (ts^2 + td^2) to fall by 30 dB after the last note, ts the Size term
// (fx_reverb.h), td this table (noise captures, Size 15 .. 85 x Delay 0 .. 100, whose squared fall times minus the Size term agree within 10 percent across the sizes), linear in the
// logarithm of td between the knots.
double hallDecayMs (double delayKnob)
{
    static const double knots[][2] = { { 0.0, 50.0 }, { 15.0, 560.0 }, { 30.0, 1030.0 }, { 45.0, 1670.0 }, { 60.0, 2500.0 }, { 75.0, 3800.0 }, { 90.0, 5400.0 }, { 100.0, 6400.0 } };
    const double x = clampd (delayKnob, 0.0, 100.0);
    const int count = static_cast<int> (sizeof knots / sizeof knots[0]);
    for (int i = 1; i < count; ++i)
        if (x <= knots[i][0])
        {
            const double t = (x - knots[i - 1][0]) / (knots[i][0] - knots[i - 1][0]);
            return std::exp (std::log (knots[i - 1][1]) + t * (std::log (knots[i][1]) - std::log (knots[i - 1][1])));
        }
    return knots[count - 1][1];
}

// Output level (dB) of the imported Ladder Mg FX filter: ClassicLadderMg in fx_modules.cpp now applies the -1.95 dB base gain and linear drive directly.

std::string modPrefix (int slot0)
{
    char b[16];
    std::snprintf (b, sizeof b, "mod%02d", slot0 + 1);
    return b;
}
} // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------
// effects
// ---------------------------------------------------------------------------------------------------------------------------------------
// The FX budget of the tiers that have one (tier low, quality.h): the units of this preset that the budget bypasses in that tier, evaluated on the imported keys with the engine's
// own admission (FxBudget::evaluate), so the import report shows what the tier drops instead of hiding it (m-335).
void Importer::fxBudgetNote()
{
    const int budgetPct = qualityForTier (Tier::low).fxBudgetPct;
    if (budgetPct <= 0) return;
    const bool force = [&]
    {
        const ParamInfo* info = findParamByKey ("reverb.force_enable");
        const int idx = info != nullptr ? findParamIndex (info->id) : -1;
        return idx >= 0 && R.values.plain[idx] >= 0.5f;
    }();
    const synth::FxBudgetResult res = synth::FxBudget::evaluate (R.values.plain, kFxAll, budgetPct, force);
    std::string names;
    for (int m = 0; m < 16; ++m)
        if (res.overModules & (1u << m))
            names += (names.empty() ? "" : ", ") + std::string (fxItemName (R.values.plain, FxRackItem { false, m }));
    for (int s = 0; s < 16; ++s)
        if (res.overSlots & (1u << s))
            names += (names.empty() ? "" : ", ") + std::string (fxItemName (R.values.plain, FxRackItem { true, s })) + " (slot " + std::to_string (s + 1) + ")";
    if (names.empty()) return;
    char cost[64];
    std::snprintf (cost, sizeof cost, "%.1f of %d percent", res.requestedCenti * 0.01, budgetPct);
    entry (ItemKind::approximated, Reason::tierNote, "fx", "fx.budget.low", cost, "", names, "fx_budget_tier_low_bypasses", 0);
}

void Importer::fxRack (int rack, bool fileIsRack)
{
    struct BudgetNote { Importer* self; bool on; ~BudgetNote() { if (on) self->fxBudgetNote(); } } budgetNote { this, fileIsRack || rack == 2 }; // after the last rack, also when it is absent
    const std::string rname = fileIsRack ? "FXRack" : "FXRack" + std::to_string (rack);
    const int RK = get (0, rname.c_str());
    if (RK < 0) return;
    const int list = get (RK, "FX");
    const int target = fileIsRack ? std::max (0, std::min (2, opt.fileRack)) : rack;
    if (list >= 0 && N (list).type == cbor::Type::array && ! N (list).floatArray)
        for (uint32_t k = 0; k < N (list).count && ! cancelled(); ++k)
            fxEntry (target, static_cast<int> (k), static_cast<int> (d.kids[N (list).first + k]), rname + "/FX/" + std::to_string (k));
    if (list >= 0) consume (list);
    const int dn = get (RK, "displayName");
    if (dn >= 0) { entry (ItemKind::ignored, Reason::exact, "fx", rname + "/displayName", valueText (dn), "", "", "rack_display_name"); consume (dn); }
    const int pp = get (RK, "plainParams");
    if (isDefaultBlock (pp)) noteDefault (pp);
}

void Importer::convolveImpulse (int fx, const std::string& path)
{
    // the IR of the first convolution reverb: stored in the library, referenced by content.impulses[0] (kMaxContentImpulses = 1)
    if (! R.impulses.empty())
    {
        entry (ItemKind::dropped, Reason::limitExceeded, "fx", path, "", "convolve.ir", "", "only_one_impulse_response_per_patch", 0);
        return;
    }
    const int emb = get (fx, "embeddedIR"), rel = get (fx, "relativePathToIR");
    const int nch = get (fx, "numChannels"), sr = get (fx, "sampleRate");
    SerumImportedImpulse ir;
    bool ok = false;
    if (emb >= 0 && N (emb).type == cbor::Type::array && N (emb).count > 0)
    {
        const int ch = nch >= 0 ? std::max (1, std::min (2, static_cast<int> (num (nch)))) : 1;
        const size_t total = N (emb).count, frames = total / static_cast<size_t> (ch);
        std::vector<float> l (frames), r (ch == 2 ? frames : 0);
        for (size_t i = 0; i < frames; ++i)
        {
            const double vl = d.arrayNumber (static_cast<uint32_t> (emb), static_cast<uint32_t> (i * static_cast<size_t> (ch)));
            l[i] = std::isfinite (vl) ? static_cast<float> (vl) : 0.0f;
            if (ch == 2)
            {
                const double vr = d.arrayNumber (static_cast<uint32_t> (emb), static_cast<uint32_t> (i * 2 + 1));
                r[i] = std::isfinite (vr) ? static_cast<float> (vr) : 0.0f;
            }
        }
        const int rate = sr >= 0 ? static_cast<int> (num (sr)) : 44100;
        ir.wavBytes = encodeWav (l.data(), ch == 2 ? r.data() : nullptr, frames, rate > 0 ? rate : 44100, 24);
        ir.name = "Serum embedded IR";
        ir.sampleRate = rate > 0 ? rate : 44100;
        ir.channels = ch;
        ir.numFrames = static_cast<int> (frames);
        ok = ! ir.wavBytes.empty();
        if (ok) acctRest (emb, ItemKind::imported, Reason::exact, "fx", path + "/embeddedIR", "convolve.ir", "Preset IR", "embedded_impulse_response_stored_in_the_library");
    }
    else if (isText (rel))
    {
        std::vector<uint8_t> bytes;
        int rate = 0, ch = 0;
        size_t frames = 0;
        if (readContent ("Impulses", str (rel), bytes))
        {
            ir.wavBytes = serumAudioToWav (bytes.data(), bytes.size(), 24, opt.limits.maxAudioFrames, &rate, &ch, &frames);
            ir.name = str (rel).substr (str (rel).find_last_of ("/\\") == std::string::npos ? 0 : str (rel).find_last_of ("/\\") + 1);
            const size_t dot = ir.name.find_last_of ('.');
            if (dot != std::string::npos) ir.name = ir.name.substr (0, dot);
            ir.sampleRate = rate;
            ir.channels = ch;
            ir.numFrames = static_cast<int> (frames);
            ok = ! ir.wavBytes.empty();
        }
        if (ok) entry (ItemKind::imported, Reason::exact, "fx", path + "/relativePathToIR", str (rel), "convolve.ir", "Preset IR", "impulse_file_stored_in_the_library");
        else
        {
            ++R.missingFiles;
            entry (ItemKind::dropped, Reason::renderFallback, "fx", path + "/relativePathToIR", str (rel), "convolve.ir", "None", "impulse_file_not_found_convolution_without_ir");
        }
        consume (rel);
    }
    if (ok)
    {
        ir.sha256 = Sha256::hashBufferHex (ir.wavBytes.data(), ir.wavBytes.size());
        R.impulses.push_back (std::move (ir));
        store ("convolve.ir", 1);
    }
}

void Importer::fxEntry (int rack, int index, int node, const std::string& path)
{
    // the module key: the member whose name starts with "FX" and whose value is a map
    std::string fxName;
    int fxMap = -1;
    forMap (node, [&] (const std::string& nm, int v, int) { if (nm.rfind ("FX", 0) == 0 && isMap (v)) { fxName = nm; fxMap = v; } });
    if (fxMap < 0)
    {
        acctRest (node, ItemKind::dropped, Reason::unsupportedComponent, "fx", path, "", "", "effect_module_without_a_name");
        placed[rack].push_back ({});
        return;
    }
    const std::string area = "fx.rack" + std::to_string (rack), mp = path + "/" + fxName;
    PlacedFx pf;
    pf.serumName = fxName;
    // what no rule consumed of the unit: one report entry per member, named by the unit (`FXHyperD.lfo`), never one collective entry
    const auto restOfUnit = [&] (const char* detail)
    {
        // the type code, and the knob display state of the unit (`kUIParamMixOrGain` and its per-unit variants `kUIParamMixOrGainHyper`, `kUIParamMixOrGainDimE`), are no signal values
        const int ty = get (node, "type");
        if (ty >= 0 && ! used[static_cast<size_t> (ty)]) { entry (ItemKind::ignored, Reason::exact, area, path + "/type", valueText (ty), "", "", "effect_type_code"); consume (ty); }
        forMap (node, [&] (const std::string& nm, int v, int)
        {
            if (nm.rfind ("kUIParamMixOrGain", 0) == 0 && ! used[static_cast<size_t> (v)])
            {
                entry (ItemKind::ignored, Reason::exact, area, path + "/" + nm, valueText (v), "", "", "interface_state");
                consume (v);
            }
        });
        acctRestNamed (fxMap, ItemKind::dropped, Reason::noEngineEquivalent, area, mp, detail);
        if (node != 0)
            forMap (node, [&] (const std::string& nm, int v, int) { if (v != fxMap) acctRestNamed (v, ItemKind::dropped, Reason::noEngineEquivalent, area, mp + "/" + nm, detail); });
    };
    const int enable = get (get (fxMap, "plainParams"), "kParamEnable");
    const bool on = enable < 0 || num (enable) >= 0.5;

    if (! switchesModulated && isNumber (enable) && num (enable, 1.0) == 0.0 && ! path.empty() && fxName.rfind ("FXSplit", 0) != 0)
        reportPaths[path] = SerumLossImpact::inactive;

    // splitters: instance 0 modules, the bands are flattened into the rack (the pool cannot sit in a band)
    if (fxName == "FXSplit" || fxName == "FXSplit3" || fxName == "FXSplitMS")
    {
        const int module = fxName == "FXSplit" ? 13 : fxName == "FXSplit3" ? 14 : 15;
        const char* prefix = module == 13 ? "splitter_lh" : module == 14 ? "splitter_lmh" : "splitter_ms";
        store (std::string (prefix) + ".on", on ? 1 : 0);
        std::vector<FxWrite> w;
        fxMove (R.values.plain, { false, module }, rack, INT_MAX, w);
        fxApply (R.values.plain, w);
        for (const FxWrite& x : w) touched[static_cast<size_t> (x.param)] = 1;
        const int pp = get (fxMap, "plainParams");
        forMap (pp, [&] (const std::string& nm, int v, int)
        {
            const std::string p = mp + "/plainParams/" + nm;
            if (nm == "kParamEnable")
            {
                entry (ItemKind::imported, Reason::exact, area, p, valueText (v), std::string (prefix) + ".on", on ? "On" : "Off", "");
                consume (v);
            }
            else if (nm == "kParamFreq" || nm == "kParamFreq2")
            {
                const std::string key = module == 13 ? "splitter_lh.freq" : nm == "kParamFreq" ? "splitter_lmh.freq_low" : "splitter_lmh.freq_high";
                bool cl = false;
                const double st = store (key, num (v), &cl);
                entry (cl ? ItemKind::approximated : ItemKind::imported, cl ? Reason::clamped : Reason::exact, area, p, valueText (v), key, fmt (st), "");
                consume (v);
            }
            else if (nm.rfind ("kParamModuleCount", 0) == 0)
            {
                entry (ItemKind::approximated, Reason::tierNote, area, p, valueText (v), "", "", "splitter_bands_flattened_into_the_rack");
                consume (v);
            }
            else if (nm.find ("Bypass") != std::string::npos)
            {
                const std::string key = std::string (prefix) + (nm == "kParamBand1Bypass" ? ".low_bypass" : nm == "kParamBand2Bypass" ? (module == 13 ? ".high_bypass" : ".mid_bypass") : ".high_bypass");
                store (key, num (v) >= 0.5 ? 1 : 0);
                entry (ItemKind::imported, Reason::exact, area, p, valueText (v), key, num (v) >= 0.5 ? "On" : "Off", "");
                consume (v);
            }
        });
        placed[rack].push_back (pf);
        restOfUnit ("splitter_detail_not_modelled");
        return;
    }
    const int type = fxTypeOf (fxName);
    if (type == 0)
    {
        acctRest (node, ItemKind::dropped, Reason::unsupportedComponent, area, path, "", "", "unknown_effect_module");
        placed[rack].push_back (pf);
        return;
    }
    pf.type = type;
    const bool instanceZero = type == kFxTypeConvolve && R.impulses.empty() && (get (fxMap, "embeddedIR") >= 0 || get (fxMap, "relativePathToIR") >= 0);
    int slot = -1;
    const FxTypeDescriptor& desc = fxTypeDescriptor (type);
    if (instanceZero)
    {
        pf.prefix = "convolve";
        std::vector<FxWrite> w;
        store ("convolve.on", on ? 1 : 0);
        fxMove (R.values.plain, { false, 12 }, rack, INT_MAX, w);
        fxApply (R.values.plain, w);
        for (const FxWrite& x : w) touched[static_cast<size_t> (x.param)] = 1;
        convolveImpulse (fxMap, mp);
    }
    else
    {
        std::vector<FxWrite> w;
        slot = fxAddModule (R.values.plain, type, rack, w);
        if (slot < 0)
        {
            acctRest (node, ItemKind::dropped, Reason::limitExceeded, area, path, "", "", "effect_pool_is_full");
            placed[rack].push_back (pf);
            return;
        }
        fxApply (R.values.plain, w);
        for (const FxWrite& x : w) touched[static_cast<size_t> (x.param)] = 1;
        pf.slot = slot;
        const FxInstanceKeys& k = fxInstanceKeys (slot);
        store (paramTable()[k.on].key, on ? 1 : 0);
    }
    if (enable >= 0)
    {
        entry (ItemKind::imported, Reason::exact, area, mp + "/plainParams/kParamEnable", valueText (enable), instanceZero ? "convolve.on" : paramTable()[fxInstanceKeys (slot).on].key, on ? "On" : "Off", "");
        consume (enable);
    }
    else ++R.report.numDefaulted;
    placed[rack].push_back (pf);

    // parameters
    size_t count = 0;
    const Rule* rows = fxRulesOf (type, count);
    // writes a value of OUR key into the module: directly (instance 0) or through the slot's normalised parameter
    const auto put = [&] (const std::string& ourKey, double v, bool* clamped) -> double
    {
        if (instanceZero) return store (ourKey, v, clamped);
        const int src = indexOf (ourKey);
        int number = -1;
        for (int q = 0; q < desc.count; ++q)
            if (desc.source[q] == src) number = q;
        if (src < 0 || number < 0) return v;
        const ParamInfo& info = paramTable()[src];
        const float plain = constrainValue (info, static_cast<float> (v));
        if (clamped) { const double tol = info.interval > 0 ? 0.5 * info.interval + 1e-6 : 1e-4 * std::max (1.0, std::fabs (v)); *clamped = std::fabs (static_cast<double> (plain) - v) > tol; }
        const int target = fxInstanceKeys (slot).p[number];
        R.values.plain[static_cast<size_t> (target)] = fxInstanceNormalise (type, number, plain);
        touched[static_cast<size_t> (target)] = 1;
        return plain;
    };
    const auto choiceName = [&] (const std::string& key, double v)
    {
        char text[64];
        const int idx = indexOf (key);
        if (idx >= 0) valueToText (paramTable()[idx], static_cast<float> (v), text, sizeof text); else text[0] = 0;
        return std::string (text);
    };
    const int pp = get (fxMap, "plainParams");
    std::map<std::string, int> seen;
    const auto find = [&] (const char* name) { return get (pp, name); };
    const auto fileOrZero = [&] (const char* name) { const int n = find (name); return n >= 0 && isNumber (n) ? num (n) : 0.0; };
    // Record a source coordinate converted outside the general rule table.
    const auto derived = [&] (const std::string& source, const std::string& key, double plain, const char* detail)
    {
        bool clamped = false;
        const double stored = put (key, plain, &clamped);
        const int node = find (source.c_str());
        if (node < 0 || ! isNumber (node) || used[static_cast<size_t> (node)]) return;
        entry (ItemKind::approximated, clamped ? Reason::clamped : Reason::tierNote, area,
               mp + "/plainParams/" + source, valueText (node), key, fmt (stored), detail);
        consume (node);
    };
    const int filterType = find ("kParamType");
    const bool linearLow6 = type == kFxTypeFilter && isText (filterType) && str (filterType) == "L6" && fileOrZero ("kParamDrive") == 0.0;
    const int modeNode = find ("kParamMode");
    const bool tape = type == kFxTypeDistortion && isText (modeNode) && str (modeNode) == "kTapeSat";
    const auto convertFx = [linearLow6, tape] (const Rule& rule, double value)
    {
        if (tape && std::strcmp (rule.param, "kParamDrive") == 0) return 0.6 * value - 30.0;
        const double plain = convert (rule, value);
        return linearLow6 && std::strcmp (rule.param, "kParamFreq") == 0 ? plain * std::exp2 (2.0 / 12.0) : plain;
    };
    // the bands of the Serum EQ (A508): the left band (Shelf | Peak | High pass) is our low band, the right band (Shelf | Peak | Low pass) our high band; a band set to Peak
    // takes the mid band (the first peak) or the second peak band eq.mid2 (the second). The engine runs the EQ law of Serum (eq.law = Serum): RBJ biquads, the Q laws of the plug-in.
    std::string eqGroup[2];
    if (type == kFxTypeChorus)
    {
        put ("chorus.voices", 1.0, nullptr); // Two taps per channel in the isolated reference impulse.
        put ("chorus.classic_phase", 0.0, nullptr);
    }
    int eqType[2] = { 0, 0 };
    if (type == kFxTypeEq)
    {
        eqType[0] = find ("kParamType1") >= 0 ? static_cast<int> (num (find ("kParamType1"))) : 0;
        eqType[1] = find ("kParamType2") >= 0 ? static_cast<int> (num (find ("kParamType2"))) : 0;
        int peaks = 0;
        for (int b = 0; b < 2; ++b)
        {
            if (eqType[b] == 1) eqGroup[b] = peaks++ == 0 ? "mid" : "mid2";
            else eqGroup[b] = b == 0 ? "low" : "high";
        }
        placed[rack].back().eq[0] = eqGroup[0];
        placed[rack].back().eq[1] = eqGroup[1];
        put ("eq.law", 1, nullptr);
        for (int b = 0; b < 2; ++b)
        {
            // the Serum defaults of the parameters the file leaves out (measured, tools/ref-compare/eqdef.py): the left band shelf at 209.6 Hz, the right band shelf at 2040.7 Hz, Q 60 %, no gain
            const std::string g = "eq." + eqGroup[b] + ".";
            const std::string n = std::to_string (b + 1);
            if (find (("kParamFreq" + n).c_str()) < 0) put (g + "cutoff", b == 0 ? kSerumEqFreq1 : kSerumEqFreq2, nullptr);
            if (find (("kParamReso" + n).c_str()) < 0) put (g + "resonance", kSerumEqReso, nullptr);
            if (find (("kParamGain" + n).c_str()) < 0) put (g + "gain", 0.0, nullptr);
            put (g + "mode", eqGroup[b] == "mid2" ? 1.0 : eqGroup[b] == "mid" ? 0.0 : (eqType[b] == 2 ? 1.0 : 0.0), nullptr);   // low: Shelf | High pass, high: Shelf | Low pass, mid: Peak, mid2: Peak (1)
        }
    }
    if (type == kFxTypeHyperDimension && isMap (pp))
    {
        if (const int dlv = find ("kParamDimELevelOut"); dlv >= 0 && isNumber (dlv))
        {
            const double v = std::max (num (dlv), 1.0e-4);
            const double lvDb = 40.0 * std::log10 (2.0 * v);   // amplitude = (2 v)^2, measured at ten values of 0.02 .. 1.0 (m-439)
            derived ("kParamDimELevelOut", "hyperdim.level", lvDb, "hyper_dim_level_out");
        }
    }
    if (type == kFxTypeUtility && isMap (pp))
    {
        if (const int wn = find ("kParamWidth"); wn >= 0 && isNumber (wn) && num (wn) > 200.0)
        {
            const double st = put ("utility.classic_width", num (wn), nullptr);
            entry (ItemKind::imported, Reason::exact, area, mp + "/plainParams/kParamWidth", valueText (wn), "utility.classic_width", fmt (st), "");
            consume (wn);
        }
    }
    if (type == kFxTypePhaser)
    {
        // the pole count (default 4) and Depth 2 (default 0.5, the spread of the stage cutoffs) of the source phaser; the imported chain takes them on the Blend and Depth 2 keys (fx_modules.cpp, PhaserModule)
        const int pn = find ("kParamNumPoles"), dn = find ("kParamDepth2");
        const double poles = std::clamp (std::round (pn >= 0 && isNumber (pn) ? num (pn) : 4.0), 1.0, 18.0);
        const double spread = dn >= 0 && isNumber (dn) ? num (dn) : 0.5;
        const double blend = put ("phaser.blend", (poles - 1.0) * 100.0 / 17.0, nullptr);
        const double depth2 = put ("phaser.depth2", std::clamp (spread, -1.0, 1.0) * 48.0, nullptr);
        if (pn >= 0 && isNumber (pn)) { entry (ItemKind::imported, Reason::exact, area, mp + "/plainParams/kParamNumPoles", valueText (pn), "phaser.blend", fmt (blend), ""); consume (pn); }
        if (dn >= 0 && isNumber (dn)) { entry (ItemKind::imported, Reason::exact, area, mp + "/plainParams/kParamDepth2", valueText (dn), "phaser.depth2", fmt (depth2), ""); consume (dn); }
    }
    if (type == kFxTypeBode)
    {
        // the Output Mix (-100 lower sideband only .. +100 upper only) of the source shifter: the weights of the sidebands of the imported (classic) Bode (fx-extra-b/bode.cpp)
        if (const int on = find ("kParamOutputMix"); on >= 0 && isNumber (on))
        {
            const double mixv = put ("bode.classic_out_mix", std::clamp (num (on), -100.0, 100.0), nullptr);
            entry (ItemKind::imported, Reason::exact, area, mp + "/plainParams/kParamOutputMix", valueText (on), "bode.classic_out_mix", fmt (mixv), "");
            consume (on);
        }
    }
    // Measured Vintage, Hall, and Plate reverb mappings run before the generic parameter loop so kParamDelay never overwrites predelay.
    if (type == kFxTypeReverb && isMap (pp))
    {
        const int tn = find ("kParamType");
        const std::string typeName = tn >= 0 && isText (tn) ? str (tn) : std::string ("kPlate");
        const auto position = [&] (const char* param, double fallback) { const int n = find (param); return n >= 0 && isNumber (n) ? num (n) : fallback; };
        const auto consumeZeroEffect = [&] (const char* param, const char* detail) {
            if (const int n = find (param); n >= 0 && isNumber (n))
            {
                entry (ItemKind::ignored, Reason::exact, area, mp + "/plainParams/" + param, valueText (n), "", "", detail);
                consume (n);
            }
        };
        // the tempo sync of the pre-delay: the knob value picks a note value (120 BPM), not a time
        if (const int sn = find ("kParamPreDelayBeatSync"); sn >= 0 && isNumber (sn))
        {
            const bool sync = num (sn) >= 0.5;
            entry (ItemKind::imported, Reason::exact, area, mp + "/plainParams/kParamPreDelayBeatSync", valueText (sn), "reverb.predelay", sync ? "note value" : "time", "");
            consume (sn);
            if (sync)
            {
                const double knob = position ("kParamPreDelay", 0.0);
                derived ("kParamPreDelay", "reverb.predelay", syncedPreDelayMs (knob), "reverb_predelay_note_value_at_120_bpm");   // an absent knob is 0: the shortest step
            }
        }
        if (typeName == "kPlate")
        {
            consumeZeroEffect ("kParamDelay", "reverb_plate_ignores_delay");
            consumeZeroEffect ("kParamFeedback", "reverb_plate_ignores_feedback");
            consumeZeroEffect ("kParamFreqC", "reverb_plate_ignores_freq_c");
            consumeZeroEffect ("kParamMode", "reverb_plate_ignores_mode");
            if (const int fn = find ("kParamFreq"); fn >= 0 && isNumber (fn))
            {
                const double x = std::clamp (num (fn) / 100.0, 0.0, 1.0);
                derived ("kParamFreq", "reverb.pre_low_cut", synth::classicReverbLowCutHz (1.0f, static_cast<float> (x)), "reverb_cut_scale_fitted");
            }
            else put ("reverb.pre_low_cut", 20.0, nullptr);
            if (const int fbn = find ("kParamFreqB"); fbn >= 0 && isNumber (fbn))
            {
                const double x = std::clamp (num (fbn) / 100.0, 0.0, 1.0);
                derived ("kParamFreqB", "reverb.pre_high_cut", std::min (12000.0, 16000.0 / std::pow (100.0, x * x)), "reverb_cut_scale_fitted");
            }
            else put ("reverb.pre_high_cut", 12000.0, nullptr);
            put ("reverb.high_shelf_gain", 0.0, nullptr);
        }
        else if (typeName == "kHall")
        {
            const double del = std::clamp (position ("kParamDelay", 35.0), 0.0, 100.0);
            const double decayMs = hallDecayMs (del);
            if (const int dn = find ("kParamDelay"); dn >= 0 && isNumber (dn))
                derived ("kParamDelay", "reverb.decay", decayMs, "hall_decay_from_delay");
            else
                put ("reverb.decay", decayMs, nullptr);
            consumeZeroEffect ("kParamFeedback", "reverb_hall_ignores_feedback");
            consumeZeroEffect ("kParamMode", "reverb_hall_ignores_mode");
            consumeZeroEffect ("kParamFreqC", "reverb_hall_ignores_freq_c");
            consumeZeroEffect ("kParamVintageScale", "reverb_hall_ignores_vintage_scale");
            consumeZeroEffect ("kParamVintageScaleB", "reverb_hall_ignores_vintage_scale_b");
            if (const int fn = find ("kParamFreq"); fn >= 0 && isNumber (fn))
            {
                const double x = std::clamp (num (fn) / 100.0, 0.0, 1.0);
                derived ("kParamFreq", "reverb.pre_low_cut", 20.0 * std::pow (600.0, x * x), "reverb_cut_scale_fitted");
            }
            else put ("reverb.pre_low_cut", 20.0, nullptr);
            // A parameter that is not in the file has the source default: FreqB 35 (the source render with FreqB absent is bit-identical to FreqB = 35)
            {
                const double x = std::clamp (position ("kParamFreqB", 35.0) / 100.0, 0.0, 1.0);
                derived ("kParamFreqB", "reverb.high_shelf_gain", -6.0 * x * x, "hall_damping_from_freq_b");
                put ("reverb.high_shelf_cutoff", 3000.0, nullptr);
                put ("reverb.pre_high_cut", 12000.0, nullptr);
            }
        }
        else if (typeName == "kSpace")
        {
            if (const int fn = find ("kParamFreq"); fn >= 0 && isNumber (fn))
            {
                const double x = std::clamp (num (fn) / 100.0, 0.0, 1.0);
                derived ("kParamFreq", "reverb.pre_low_cut", synth::classicReverbLowCutHz (4.0f, static_cast<float> (x)), "reverb_cut_scale_fitted");
            }
            if (const int fbn = find ("kParamFreqB"); fbn >= 0 && isNumber (fbn))
            {
                const double x = std::clamp (num (fbn) / 100.0, 0.0, 1.0);
                derived ("kParamFreqB", "reverb.pre_high_cut", std::min (12000.0, 16000.0 / std::pow (100.0, x * x)), "reverb_cut_scale_fitted");
            }
        }
        else if (typeName == "kVintage")
        {
            if (const int delNode = find ("kParamDelay"); delNode >= 0 && isNumber (delNode))
            {
                const double del = num (delNode);
                const double hsDb = std::clamp (-1.0 * (1.0 - std::min (del, 150.0) / 150.0), -6.0, 0.0);
                derived ("kParamDelay", "reverb.high_shelf_gain", hsDb, "vintage_delay_damping");
            }
            const double del = position ("kParamDelay", 30.0);
            const double vs = position ("kParamVintageScale", kSerumVintageParam);
            const double size = position ("kParamSize", 35.0);
            const double vsb = position ("kParamVintageScaleB", kSerumVintageParam);
            const double mode = position ("kParamMode", kSerumVintageParam);
            const double fb = position ("kParamFeedback", 25.0);
            double t60 = 0.0;
            if (find ("kParamSize") < 0 && find ("kParamDelay") < 0)
            {
                static const double kScale[] = { 0, 50, 100 };
                static const double kT60[] = { 0.93, 2.04, 3.9 };
                const auto lerp = [] (const double* xs, const double* ys, int n, double v) {
                    int i = 0; while (i + 2 < n && v > xs[i + 1]) ++i;
                    const double t = std::clamp ((v - xs[i]) / (xs[i + 1] - xs[i]), 0.0, 1.0);
                    return ys[i] + (ys[i + 1] - ys[i]) * t;
                };
                t60 = lerp (kScale, kT60, 3, vs);
            }
            else
            {
                t60 = del <= 0.0 ? 0.02 : std::max (8.0 * (vs / 100.0) * (size / 100.0) * (0.94 + 0.08 * (vsb / 100.0)) * (1.0 - 0.05 * (mode / 100.0)) * (1.0 - 0.02 * (fb / 100.0)), 0.05);
            }
            derived ("kParamVintageScale", "reverb.decay", t60 * 1000.0, "vintage_decay_from_scale");
            if (const int fbn = find ("kParamFeedback"); fbn >= 0 && isNumber (fbn))
            {
                entry (ItemKind::approximated, Reason::tierNote, area, mp + "/plainParams/kParamFeedback", valueText (fbn), "reverb.decay", fmt (t60 * 1000.0), "vintage_decay_from_scale");
                consume (fbn);
            }
            derived ("kParamVintageScaleB", "reverb.diff_a", 30.0 + 0.5 * vsb, "vintage_diffusion_from_scale_b");
            derived ("kParamMode", "reverb.diff_b", std::clamp (75.0 - 0.35 * mode, 0.0, 100.0), "vintage_mode_diffusion_balance");
            derived ("kParamFreqC", "reverb.chorus_rate", std::clamp (0.15 + 0.04 * position ("kParamFreqC", kSerumVintageParam), 0.01, 8.0), "vintage_mod_rate_from_freq_c");
            if (const int fn = find ("kParamFreq"); fn >= 0 && isNumber (fn))
            {
                const double x = std::clamp (num (fn) / 100.0, 0.0, 1.0);
                derived ("kParamFreq", "reverb.pre_low_cut", synth::classicReverbLowCutHz (3.0f, static_cast<float> (x)), "reverb_cut_scale_fitted");
            }
            else put ("reverb.pre_low_cut", 20.0, nullptr);
            if (const int fbn = find ("kParamFreqB"); fbn >= 0 && isNumber (fbn))
            {
                const double x = std::clamp (num (fbn) / 100.0, 0.0, 1.0);
                derived ("kParamFreqB", "reverb.pre_high_cut", std::min (12000.0, 16000.0 / std::pow (100.0, x * x)), "reverb_cut_scale_fitted");
            }
            else put ("reverb.pre_high_cut", 12000.0, nullptr);
        }
    }
    if (isMap (pp))
        forMap (pp, [&] (const std::string& nm, int v, int)
        {
            if (used[static_cast<size_t> (v)]) return;
            const std::string p = mp + "/plainParams/" + nm;
            bool handled = false;
            for (size_t r = 0; r < count; ++r)
            {
                const Rule& rule = rows[r];
                if (nm != rule.param) continue;
                const bool limitedModule = type == kFxTypeCompressor && find ("kParamRatio") >= 0 && isNumber (find ("kParamRatio")) && num (find ("kParamRatio")) >= kSerumLimitRatio;
                // Source limiter makeup scales output linearly by 1 + 2.1 * (m - 1) across m = 1..31 (0 dB at m = 1, +17.27 dB at m = 4, +36.12 dB = 64.0x at m = 31; m-396).
                // The limiter releases to unity gain with the time constant 0.27 R of the Release knob R in ms (m-388), so the knob of the module is the value that gives that time constant.
                const auto makeupLaw = [&] (const Rule& r, double value)
                {
                    if (limitedModule && nm == "kParamMakeup")
                    {
                        const double m = std::max (1.0, value);
                        return 20.0 * std::log10 (1.0 + 2.1 * (m - 1.0));
                    }
                    if (limitedModule && nm == "kParamRelease")
                        return std::clamp (100.0 * (std::log (0.27 * std::max (value, 0.1) / 28.0) + 4.0) / 8.0, 0.0, 100.0);
                    return convertFx (r, value);
                };
                if (handled) { if (rule.conv != Conv::enumName && isNumber (v)) put (rule.key, makeupLaw (rule, num (v)), nullptr); continue; }
                // A347: a Serum compressor RATIO at its maximum (1,000,000) is the LIMIT detent, a true peak limiter (manual p.163): limit mode, the
                // makeup gain drives into the limiter
                const bool limitDetent = type == kFxTypeCompressor && nm == "kParamRatio" && isNumber (v) && num (v) >= kSerumLimitRatio;
                if (rule.conv == Conv::enumName)
                {
                    if (! isText (v)) continue;
                    const std::string en = str (v);
                    if (tape && nm == "kParamMode")
                    {
                        put ("distortion.type", 0.0, nullptr);
                        put ("distortion.tape_mode", 1.0, nullptr);
                        entry (ItemKind::imported, Reason::exact, area, p, en, "distortion.tape_mode", "On", "");
                        consume (v);
                        handled = true;
                        continue;
                    }
                    const EnumEntry* hit = nullptr;
                    for (int q = 0; q < rule.en->count; ++q) if (en == rule.en->entries[q].name) hit = &rule.en->entries[q];
                    if (! hit) { entry (ItemKind::dropped, Reason::enumRemapped, area, p, en, rule.key, "", "enum_value_unknown"); consume (v); handled = true; continue; }
                    put (rule.key, hit->value, nullptr);
                    entry (hit->fid == Fid::approx ? ItemKind::approximated : ItemKind::imported, hit->fid == Fid::approx ? Reason::enumRemapped : Reason::exact, area, p, en, rule.key,
                           choiceName (rule.key, hit->value), hit->fid == Fid::approx ? std::string ("nearest_") + rule.en->area : "");
                    consume (v);
                    handled = true;
                    continue;
                }
                if (! isNumber (v)) { entry (ItemKind::dropped, Reason::typeMismatch, area, p, valueText (v), rule.key, "", "number_expected"); consume (v); handled = true; continue; }
                bool cl = false;
                // GROUPA1 (WP-10, A352): the FEEDBACK of the two reverbs that have one (Space = Nitrous, Abyss = Basin) is reverb.feedback (a percent); the other
                // types carry their decay in the same parameter (reverb.decay, a log scale)
                const int reverbTypeNode = find ("kParamType");
                const bool networkFeedback = type == kFxTypeReverb && rule.conv == Conv::logPercent && std::strcmp (rule.key, "reverb.decay") == 0 && isText (reverbTypeNode)
                                             && (str (reverbTypeNode) == "kSpace" || str (reverbTypeNode) == "kAbyss");
                const char* targetKey = networkFeedback ? "reverb.feedback" : rule.key;
                // the source Abyss ignores its Feedback knob: its tail follows the Size knob (burst decay of noise at Size 0 .. 100: mean T60 400 .. 1600 Hz 1.0 .. 3.5 s, ours at Feedback 38 + 0.35 Size)
                const bool abyssFeedback = networkFeedback && str (reverbTypeNode) == "kAbyss";
                const int sizeNode = find ("kParamSize");
                const double abyssSize = sizeNode >= 0 && isNumber (sizeNode) ? num (sizeNode) : 35.0;
                const double ours = put (targetKey, abyssFeedback ? 38.0 + 0.35 * std::clamp (abyssSize, 0.0, 100.0) : networkFeedback ? num (v) : makeupLaw (rule, num (v)), &cl);
                ItemKind kind = rule.fid == Fid::approx || networkFeedback ? ItemKind::approximated : ItemKind::imported;
                Reason reason = Reason::exact;
                std::string detail = networkFeedback ? std::string ("reverb_feedback_of_nitrous_and_basin") : rule.note;
                if (tape && nm == "kParamDrive") { kind = ItemKind::imported; detail.clear(); }
                if (cl) { kind = ItemKind::approximated; reason = Reason::clamped; if (detail.empty()) detail = "clamped_to_range"; }
                if (limitDetent) { put ("compressor.limit", 1, nullptr); kind = ItemKind::approximated; detail = "compressor_ratio_max_is_limit_mode"; }
                entry (kind, reason, area, p, valueText (v), targetKey, fmt (ours), detail);
                consume (v);
                handled = true;
            }
            if (handled) return;
            // the specials
            if (nm == "kParamBeatSync" || nm == "kParamSwapAB" || nm == "kParamLink" || nm == "kParamFiltMode" || nm == "kParamCompensatedWetDry")
            {
                entry (ItemKind::approximated, Reason::tierNote, area, p, valueText (v), "", "", nm == "kParamBeatSync" ? "tempo_sync_flattened_to_time" : "effect_option_not_modelled");
                consume (v);
            }
            else if (type == kFxTypeFilter && nm == "kParamType" && isText (v))
            {
                int m = 0, s2 = 0;
                Fid fid = Fid::exact;
                if (filterTypeFromName (str (v), m, s2, fid))
                {
                    put ("fxfilter.model", m, nullptr);
                    put ("fxfilter.style", s2, nullptr);
                    entry (fid == Fid::exact ? ItemKind::imported : ItemKind::approximated, fid == Fid::exact ? Reason::exact : Reason::enumRemapped, area, p, str (v), "fxfilter.model",
                           choiceName ("fxfilter.model", m), fid == Fid::exact ? "" : "filter_type_nearest");
                }
                else entry (ItemKind::dropped, Reason::enumRemapped, area, p, str (v), "fxfilter.model", "", "filter_type_unknown");
                consume (v);
            }
            else if (type == kFxTypeBode && nm == "kParamShift" && isNumber (v))
            {
                bool cl = false;
                put ("bode.shift", std::fabs (num (v)), &cl);
                put ("bode.dir", num (v) < 0 ? -100.0 : 100.0, nullptr);
                entry (ItemKind::approximated, Reason::tierNote, area, p, valueText (v), "bode.shift", fmt (std::fabs (num (v))), "shift_sign_to_direction");
                consume (v);
            }
            else if (type == kFxTypeEq && isNumber (v) && (nm.rfind ("kParamFreq", 0) == 0 || nm.rfind ("kParamGain", 0) == 0 || nm.rfind ("kParamReso", 0) == 0 || nm.rfind ("kParamType", 0) == 0))
            {
                const int band = nm.back() == '2' ? 2 : 1;
                const std::string& group = eqGroup[band - 1];
                std::string key;
                if (nm.rfind ("kParamFreq", 0) == 0) key = "eq." + group + ".cutoff";
                else if (nm.rfind ("kParamGain", 0) == 0) key = "eq." + group + ".gain";
                else if (nm.rfind ("kParamReso", 0) == 0) key = "eq." + group + ".resonance";
                if (key.empty())
                {
                    // the band type is the mode of its group, written above
                    entry (ItemKind::imported, Reason::exact, area, p, valueText (v), "eq." + group + ".mode", fmt (group == "mid2" ? 1.0 : group == "mid" ? 0.0 : (eqType[band - 1] == 2 ? 1.0 : 0.0)), "");
                }
                else
                {
                    bool cl = false;
                    const double st = put (key, num (v), &cl);
                    entry (cl ? ItemKind::approximated : ItemKind::imported, cl ? Reason::clamped : Reason::exact, area, p, valueText (v), key, fmt (st), cl ? "clamped_to_range" : "");
                }
                consume (v);
            }
        });
    // A508: a Serum file stores only the parameters that differ from the defaults of the module, so a parameter that is not in the file has the Serum default, not ours
    // (measured on the real plug-in 2.1.5: tools/ref-compare/findef.py renders the module with the parameter absent and with candidate values and takes the value that gives the same render)
    for (size_t r = 0; r < count; ++r)
    {
        const Rule& rule = rows[r];
        if (! std::isfinite (rule.serumDefault) || rule.conv == Conv::enumName || find (rule.param) >= 0)
            continue;
        const bool keyGivenByTheFile = false;
        (void) keyGivenByTheFile;
        bool alreadyGiven = false;   // another parameter of the file writes the same key (reverb: PreDelay and Delay; hyper: DimELevelOut and LevelOut)
        for (size_t q = 0; q < count; ++q)
            if (q != r && std::strcmp (rows[q].key, rule.key) == 0 && find (rows[q].param) >= 0) alreadyGiven = true;
        if (type == kFxTypeHyperDimension && std::strcmp (rule.key, "hyperdim.level") == 0 && find ("kParamDimELevelOut") >= 0)
            alreadyGiven = true;
        if (alreadyGiven)
            continue;
        const std::string reverbType = type == kFxTypeReverb && find ("kParamType") >= 0 && isText (find ("kParamType")) ? str (find ("kParamType")) : std::string();
        if (type == kFxTypeReverb && reverbType == "kHall" && (std::strcmp (rule.key, "reverb.pre_high_cut") == 0 || std::strcmp (rule.key, "reverb.pre_low_cut") == 0))
            continue; // the Hall mapping above writes both cuts, with the source default for an absent Freq / FreqB
        if (type == kFxTypeReverb && std::strcmp (rule.key, "reverb.decay") == 0
            && (reverbType.empty() || reverbType == "kPlate" || reverbType == "kHall" || reverbType == "kVintage"))
            continue;
        const bool networkFeedback = type == kFxTypeReverb && rule.conv == Conv::logPercent && std::strcmp (rule.key, "reverb.decay") == 0
                                     && (reverbType == "kSpace" || reverbType == "kAbyss");
        put (networkFeedback ? "reverb.feedback" : rule.key, networkFeedback ? rule.serumDefault : convertFx (rule, rule.serumDefault), nullptr);
    }
    // A510: the delay time of Serum with BeatSync on (the default of the module): the file value 0 .. 0.34 is a position on a scale of note values, not a time (measured on the
    // plug-in: the onset of the echo of a delay at 100 % wet, 120 BPM); the steps are 15.5 ms, 57.6 ms, 1/16, 1/8, 1/4, 1/2, 1 bar and 2 bars. The divisions of ours follow the tempo of the host like
    // Serum does; the two short steps and the zero have no division in ours and take the time in milliseconds
    if (type == kFxTypeDelay)
    {
        const auto position = [&] (const char* param, double fallback)
        {
            const int n = find (param);
            return n >= 0 && isNumber (n) ? num (n) : fallback;
        };
        const bool beatSync = position ("kParamBeatSync", 1.0) >= 0.5;
        if (! beatSync)
        {
            put ("delay.sync", 0, nullptr);
            if (find ("kParamTimeR") < 0)
                put ("delay.time2", 77.31, nullptr);
        }
        else
        {
            struct Step { double upTo, ms; int division; };   // division: index in the list of delay.division, -1 = none
            static const Step kSteps[] = { { 0.0023, 0.2, -1 }, { 0.0062, 15.5, -1 }, { 0.015, 57.6, -1 }, { 0.0322, 125.0, 6 }, { 0.062, 250.0, 5 }, { 0.110, 500.0, 4 }, { 0.179, 1000.0, 3 },
                                           { 0.2775, 2000.0, 2 }, { 1.0e9, 4000.0, 1 } };
            const auto stepOf = [&] (double x) -> const Step& { for (const Step& s : kSteps) if (x < s.upTo) return s; return kSteps[8]; };
            const Step& l = stepOf (position ("kParamTimeL", 0.06236));
            const Step& r = stepOf (position ("kParamTimeR", 0.07642));
            if (l.division >= 0 && r.division >= 0)
            {
                put ("delay.sync", 1, nullptr);
                put ("delay.division", l.division, nullptr);
                put ("delay.division2", r.division, nullptr);
            }
            else
            {
                put ("delay.sync", 0, nullptr);
                put ("delay.time", l.ms, nullptr);
                put ("delay.time2", r.ms, nullptr);
            }
        }
    }
    // A513: the decay of the Serum reverbs (measured: the energy decay of the wet signal of an impulse, T60 by the slope between -4 and -25 dB): Plate follows the SIZE knob (0.36 s up to
    // size 8, 1.0 s at 20, 2.2 s at 30, 4.6 s at 40, 8.4 s at 50, 11 s at 70, 12 s from 80; FEEDBACK has no effect), Hall is 3.2 s whatever the size, Vintage follows VintageScale (0.93 s at 0, 2.0 s at 50,
    // 3.9 s at 100); Space and Abyss keep their feedback. The earlier mapping took the FEEDBACK knob of the Plate for the decay (0.12 s at its default)
    if (type == kFxTypeReverb)
    {
        const int tn = find ("kParamType");
        const std::string typeName = tn >= 0 && isText (tn) ? str (tn) : std::string ("kPlate");
        const auto position = [&] (const char* param, double fallback) { const int n = find (param); return n >= 0 && isNumber (n) ? num (n) : fallback; };
        const auto lerp = [] (const double* xs, const double* ys, int n, double v) { int i = 0; while (i + 2 < n && v > xs[i + 1]) ++i; const double t = std::max (0.0, std::min (1.0, (v - xs[i]) / (xs[i + 1] - xs[i]))); return ys[i] + (ys[i + 1] - ys[i]) * t; };
        double seconds = -1.0;
        if (typeName == "kPlate")
        {
            static const double kSize[] = { 0, 8, 10, 15, 18, 20, 25, 28, 30, 35, 40, 50, 60, 70, 80 };
            static const double kT60[] = { 0.36, 0.30, 0.48, 0.46, 0.77, 1.0, 1.6, 2.1, 2.2, 3.5, 4.6, 8.4, 10.6, 11.1, 12.0 };
            seconds = lerp (kSize, kT60, 15, position ("kParamSize", 35.0));
        }
        if (seconds > 0.0)
            put ("reverb.decay", seconds * 1000.0, nullptr);
        if (typeName == "kAbyss" && find ("kParamFeedback") < 0)
            put ("reverb.feedback", 38.0 + 0.35 * std::clamp (position ("kParamSize", 35.0), 0.0, 100.0), nullptr);
    }
    // A509: the wet signal of a Serum module has another level than ours (measured, tools/ref-compare: a C3 saw at 100 % wet, Serum minus ours); the dry signal
    // stays at unity: the mix and the level of our module are remapped so that dry * (1 - w) + wet * w * r comes out of it (L = (1 - w) + w r, mix = w r / L, level + 20 log10 L). The distortion
    // also takes its drive from the measured law of the mode (the harmonic shapes of the modes follow ours, the drive scale does not)
    {
        const auto fileOrDefault = [&] (const char* param, double fallback)
        {
            const int n = find (param);
            return n >= 0 && isNumber (n) ? num (n) : fallback;
        };
        const Rule* wetRule = nullptr;
        const Rule* levelRule = nullptr;
        for (size_t r = 0; r < count; ++r)
        {
            if (std::strcmp (rows[r].param, "kParamWet") == 0) wetRule = &rows[r];
            if (std::strcmp (rows[r].param, "kParamLevelOut") == 0) levelRule = &rows[r];
        }
        double wetGain = 0.0;
        if (type == kFxTypeDistortion)
        {
            if (! tape) put ("distortion.classic_mix", 1.0, nullptr);
            const int mn = find ("kParamMode");
            const std::string mode = mn >= 0 && isText (mn) ? str (mn) : std::string ("kTube");
            double ourDrive = 0.0, gain = 0.0;
            // Overdrive, Soft Saturation, Stomp Box and Hard Clip: the measured limiter and saturator (fx_classic_curve.h), the drive fraction on the 60 dB range of distortion.drive (u = (dB + 30) / 60) and the absolute level of the source's
            // Wet 100 signal (no wet trim of the old nearest-mode table)
            if (const int curve = mode == "kOverdrive" ? 1 : mode == "kSoftSat" ? 2 : mode == "kStompBox" ? 3 : mode == "kHardClip" ? 4 : 0; curve > 0)
            {
                put ("distortion.classic_curve", curve, nullptr);
                put ("distortion.drive", 0.6 * std::clamp (fileOrDefault ("kParamDrive", 25.0), 0.0, 100.0) - 30.0, nullptr);
                put ("distortion.classic_wet_trim", 0.0, nullptr);
            }
            else if (const int row = distortionTableRowOf (mode.c_str()); row >= 0 && ! tape)
            {
                // the table modes: the drive holds the source knob on the 60 dB range (u = (dB + 30) / 60, as the curve modes), the module reads the measured table (fx_distortion_table.h) at the knob
                // after the route, so a route moves the source knob and not our dB drive (m-580)
                put ("distortion.drive", 0.6 * std::clamp (fileOrDefault ("kParamDrive", 25.0), 0.0, 100.0) - 30.0, nullptr);
                put ("distortion.classic_curve", kDistortionTableCurveBase + row, nullptr);
                put ("distortion.classic_wet_trim", 0.0, nullptr);
            }
            else if (fxDistortionLaw (mode, fileOrDefault ("kParamDrive", 25.0), ourDrive, gain))
            {
                put ("distortion.drive", ourDrive, nullptr);
                if (tape) wetGain = gain;
                else if (gain != 0.0) put ("distortion.classic_wet_trim", gain, nullptr);
            }
        }
        else if (type == kFxTypeHyperDimension)
        {
            put ("hyperdim.classic_mode", 1.0, nullptr);
            // the source Rate knob (0 .. 100 %) moves the voice delay triangle at x^2 Hz, x = knob / 100 (m-296)
            const double rateKnob = std::clamp (fileOrDefault ("kParamRate", 40.0) / 100.0, 0.0, 1.0);
            const double rateHz = rateKnob * rateKnob;
            put ("hyperdim.rate", rateHz, nullptr);
            if (rateHz < 0.05)
                put ("hyperdim.classic_rate", rateHz, nullptr);
            const double unison = fileOrDefault ("kParamUnison", 4.0);
            if (unison < 0.5) put ("hyperdim.mix", 0.0, nullptr);   // no voices: the module passes the dry signal
        }
        else if (type == kFxTypeReverb || type == kFxTypeDelay)
        {
            // Keep the source knob editable: the module computes both gains after wet modulation.
            put (type == kFxTypeReverb ? "reverb.classic_mix" : "delay.classic_mix", 1.0, nullptr);
        }
        else if (linearLow6)
        {
            // The source's undriven one-pole remains linear on a loud input.
            put ("fxfilter.clean_mode", 1.0, nullptr);
        }
        else if (type == kFxTypePhaser)
        {
            // The classic phaser evaluates the source Mix curve after modulation.
            put ("phaser.classic_response", 1.0, nullptr);
        }
        else if (type == kFxTypeFlanger)
        {
            put ("flanger.classic_mode", 1.0, nullptr);
        }
        else if (type == kFxTypeUtility)
        {
            put ("utility.classic_mode", 1.0, nullptr);
            // the source high pass reaches down to 1 Hz and sits there when the file does not store it (measured, 4th order Butterworth at the knob value); the table knob stops at 20 Hz
            const double hpfHz = std::max (1.0, fileOrDefault ("kParamHPF", 1.0));
            if (hpfHz < 20.0)
                put ("utility.classic_hpf", hpfHz, nullptr);
        }
        else if (type == kFxTypeConvolve)
        {
            // The Wet knob stays the source knob: the module evaluates dry 1 - sin^4 and wet sin^2 after modulation (a route into Wet moves the knob before the law, m-380).
            put ("convolve.classic_mix", 1.0, nullptr);
        }
        else
        {
            wetGain = fxWetGainDb (type);
            if (type == kFxTypeBode)
            {
                // the allpass pair of the source (fx-extra-b/bode_classic.h); the source Range knob has no stored default in our table: Shift 50 % moves 11.18 Hz, so the range is 22.36 Hz
                put ("bode.classic", 1.0, nullptr);
                if (find ("kParamRange") < 0)
                    put ("bode.range", 22.36, nullptr);
            }
        }
        if (type == kFxTypeFilter)
        {
            put ("fxfilter.classic_mix", 1.0, nullptr);
        }
        double probeWet = 0.0, probeLevel = 0.0;
        const bool haveLaw = fxMixRemap (type, 0.5, 0.0, probeWet, probeLevel);
        const bool runtimeMix = type == kFxTypeChorus || type == kFxTypeDistortion || type == kFxTypeFilter || type == kFxTypeReverb || type == kFxTypeDelay || type == kFxTypeHyperDimension || type == kFxTypeFlanger || type == kFxTypeConvolve;
        if (!runtimeMix && (std::fabs (wetGain) > 0.05 || haveLaw) && wetRule != nullptr && levelRule != nullptr && ! (type == kFxTypeHyperDimension && fileOrDefault ("kParamUnison", 4.0) < 0.5))
        {
            const double w = std::max (0.0, std::min (1.0, fileOrDefault ("kParamWet", wetRule->serumDefault) * 0.01));
            const double levelDb = convert (*levelRule, fileOrDefault ("kParamLevelOut", levelRule->serumDefault));
            double oursWet = 0.0, extraDb = 0.0;
            if (! fxMixRemap (type, w, wetGain, oursWet, extraDb))
            {
                const double r = std::pow (10.0, wetGain / 20.0);
                const double L = (1.0 - w) + w * r;
                oursWet = w * r / L;
                extraDb = 20.0 * std::log10 (L);
            }
            put (wetRule->key, 100.0 * oursWet, nullptr);
            put (levelRule->key, levelDb + extraDb, nullptr);
        }
    }
    // A518: the convolution of Serum 2.1.5 (measured on the real plug-in with the impulse files of the library): the impulse is normalised to the peak 1 and then multiplied by
    // IR GAIN (the knob is -34 .. +6 dB, default -18 dB), the DECAY is the T60 of an exponential envelope, the SIZE stretches the impulse by SIZE / 100: the engine runs the law convolve.law = Serum
    if (type == kFxTypeConvolve)
    {
        put ("convolve.law", 1, nullptr);
        const int trimNumber = find ("kParamIpTrim");
        put ("convolve.ir_gain", convolveIrGainDb (trimNumber >= 0 && isNumber (trimNumber) ? num (trimNumber) : -18.0), nullptr);
    }
    // The three-band detector smooths stereo power. The threshold span and attenuation
    // are measured with the other bands disabled. The band ratio scales the global strength linearly.
    if (type == kFxTypeCompressor && fileOrZero ("kParamMultiband") >= 0.5)
    {
        placed[rack].back().multibandCompressor = true;
        // The power averaging time stays near 5 ms across the tested source attack settings.
        put ("compressor.attack", 25.0 * std::log10 (5.0 / 0.1), nullptr);
        if (find ("kParamRelease") < 0)
            put ("compressor.release", 25.0 * std::log10 (90.0 / 0.1), nullptr);
        static const double kBandKneeDb[] = { -26.4, -22.78, -28.08 };
        static const double kLowerKneeDb[] = { -33.28, -34.30, -33.22 };  // measured from isolated bands (m-265)
        static const double kDefaultDeadbandDb[] = { 7.0, 11.6, 5.3 };    // Serum default Deadband0..2 (3 dB floor, m-339)
        static const double kShiftScale[] = { 1.12, 1.0, 1.175 };
        static const double kThreshAt[] = { 0.0, 0.3, 0.42, 0.5, 0.6, 0.7, 0.8, 1.0 };
        static const double kShiftDb[] = { 30.0, 22.0, 8.89, 0.0, -13.29, -28.99, -41.0, -70.0 };
        static const char* const kBand[3] = { "low", "mid", "high" };
        const auto fileOr = [&] (const char* param, double fallback) { const int n = find (param); return n >= 0 && isNumber (n) ? num (n) : fallback; };
        // The measured split sends only the upper branch through the second crossover.
        put ("compressor.crossover_low", fileOr ("kParamXoverLow", 128.3), nullptr);
        put ("compressor.crossover_high", fileOr ("kParamXoverHi", 2500.0), nullptr);
        const double makeup = std::max (1.0, fileOr ("kParamMakeup", 1.0));
        const double makeupDb = 20.0 * std::log10 (1.0 + (makeup - 1.0) * (31.0 / 30.0));
        const double thresh = std::max (0.0, std::min (1.0, fileOr ("kParamThresh", 0.5)));
        int ti = 0;
        while (ti + 2 < 8 && thresh > kThreshAt[ti + 1]) ++ti;
        const double shift = kShiftDb[ti] + (kShiftDb[ti + 1] - kShiftDb[ti]) * (thresh - kThreshAt[ti]) / (kThreshAt[ti + 1] - kThreshAt[ti]);
        const double globalRatio = std::max (1.0, fileOr ("kParamRatio", 4.0));
        const double below = std::clamp (fileOr ("kParamRatioBelow", 0.0), 0.0, 1.0);
        const double strength = globalRatio >= 1.0e5 ? 0.78 : std::min (0.8, (1.0 - 1.0 / globalRatio) * 1.0);
        for (int b = 0; b < 3; ++b)
        {
            const std::string n = std::to_string (b);
            const double ud = std::clamp (fileOr (("kParamThreshUD" + n).c_str(), 100.0), 0.0, 200.0);
            const double offset = 0.24 * (ud - 100.0) + shift * kShiftScale[b];
            const double deadband = std::max (3.0, fileOr (("kParamDeadband" + n).c_str(), kDefaultDeadbandDb[b]));
            const double lowerDb = kLowerKneeDb[b] + offset - (deadband - kDefaultDeadbandDb[b]);
            const double ratio = std::clamp (fileOr (("kParamRatio" + n).c_str(), 1.0), 0.0, 1.0);
            const std::string g = std::string ("compressor.") + kBand[b] + ".";
            derived ("kParamThreshUD" + n, g + "upper_threshold", kBandKneeDb[b] + offset, "multiband_upper_and_lower_knees");
            derived ("kParamDeadband" + n, g + "lower_threshold", lowerDb, "multiband_deadband_sets_lower_threshold");
            // the lower ratio of a band is the global RatioBelow times (2 x the band RatioBelow - 1): 0.5 is neutral, below it the band expands, 1 is the full upward ratio (isolated sustained notes through each band, global 0.25 / 0.5 / 1 x band 0.25 / 0.5 / 1: deep slopes -0.50 / 0 / +1.00 at the global 1, m-506)
            const double bandBelow = std::clamp (fileOr (("kParamRatioBelow" + n).c_str(), 1.0), 0.0, 1.0);
            const double lowerRatio = 100.0 * below * (2.0 * bandBelow - 1.0);
            derived ("kParamRatioBelow", g + "lower_ratio", lowerRatio, "multiband_upward_ratio_all_bands");
            derived ("kParamRatioBelow" + n, g + "lower_ratio", lowerRatio, "multiband_per_band_upward_ratio");
            derived ("kParamRatio" + n, g + "upper_ratio", 100.0 * strength * ratio, "multiband_downward_ratio");
            derived ("kParamGain" + n, g + "gain", makeupDb + fileOr (("kParamGain" + n).c_str(), 0.0), "multiband_gain_including_makeup");
        }
    }
    // Serum defaults of enumerations the file leaves out
    if (type == kFxTypeDistortion)
    {
        // The source's distortion filter is a second order low pass (12 dB per octave: Freq 0.58 and BW 0.075 give 600 Hz and Q 0.7 on a noise probe at Drive 0, Wet 100) whose corner follows the
        // 135 note scale 3.6 semitones below the Freq knob's and whose Q rises with BW: the best resonance of ours is 24 / 32 / 36 / 40 percent at BW 0.075 / 0.5 / 1 / 2 (fitted, no mechanism, m-509).
        // A file that leaves Freq or BW out has the source defaults Freq 0.5343 and BW 1.95 (m-549), the same law applies to them.
        const int fn = find ("kParamFreq"), bn = find ("kParamBW");
        {
            // the offset below the knob scale is 3.6 semitones from Freq 0.5 up and 2.6 below 0.3 (best offset of eight probes, 0.5 semitone steps: +1 / +1 / +0.5 / 0 / 0 / -0.5 / 0 / +0.5 semitone against the 3.6 at Freq 0.2 .. 0.9; linear between 0.3 and 0.5, fitted, no mechanism, m-534)
            const double knob = std::clamp (fn >= 0 && isNumber (fn) ? num (fn) : kSerumDistortionFreq, 0.0, 1.0), offset = 3.6 - std::clamp ((0.5 - knob) / 0.2, 0.0, 1.0);
            put ("distortion.filter_cutoff", 440.0 * std::pow (2.0, (135.0 * knob - 69.0 - offset) / 12.0), nullptr);
        }
        {
            static const double kBw[] = { 0.075, 0.5, 1.0, 2.0 }, kResonance[] = { 24.0, 32.0, 36.0, 40.0 };
            const double bw = std::clamp (bn >= 0 && isNumber (bn) ? num (bn) : kSerumDistortionBw, kBw[0], kBw[3]);
            int s = 0;
            while (s < 2 && bw > kBw[s + 1]) ++s;
            derived ("kParamBW", "distortion.filter_resonance", kResonance[s] + (kResonance[s + 1] - kResonance[s]) * (bw - kBw[s]) / (kBw[s + 1] - kBw[s]), "distortion_filter_q_from_bw_fitted");
        }
    }
    if (type == kFxTypeDistortion && find ("kParamMode") < 0) put ("distortion.type", 6, nullptr);
    if (type == kFxTypeReverb && find ("kParamType") < 0) put ("reverb.type", 1, nullptr);
    if (type == kFxTypeFilter && find ("kParamType") < 0)
    {
        int m = 0, s2 = 0;
        Fid fid = Fid::exact;
        if (filterTypeFromName ("MgL6", m, s2, fid)) { put ("fxfilter.model", m, nullptr); put ("fxfilter.style", s2, nullptr); }
    }
    if (type == kFxTypeCompressor)
    {
        // the compressor of Serum 2.1.5 is the peak compressor of the engine (compressor.limit = Serum); a ratio at the LIMIT detent is the look-ahead limiter
        const int rn = find ("kParamRatio");
        const bool classicLimiter = rn >= 0 && isNumber (rn) && num (rn) >= kSerumLimitRatio && fileOrZero ("kParamMultiband") < 0.5;
        put ("compressor.limit", classicLimiter ? 1 : 2, nullptr);   // in the multiband mode the ratio at the limit detent is the ceiling of the band ratios
        if (classicLimiter)
            store ("compressor.classic_limit", 1, nullptr);
        else if (fileOrZero ("kParamMultiband") < 0.5)
        {
            // a finite-ratio single band: the threshold knob puts the peak compressor of the engine where the source reduces the same (singleBandThresholdDb, m-438)
            const Rule* thresholdRule = nullptr;
            for (size_t i = 0; i < count; ++i)
                if (std::strcmp (rows[i].param, "kParamThresh") == 0)
                    thresholdRule = rows + i;
            const int tn = find ("kParamThresh");
            const double knob = std::clamp (tn >= 0 && isNumber (tn) ? num (tn) : 0.5, 0.0, 1.0);   // an absent knob is the source default 0.5
            if (thresholdRule != nullptr)
            {
                const double db = std::min (12.0, singleBandThresholdDb (convert (*thresholdRule, knob)));
                for (const char* band : { "low", "mid", "high" })
                    put (std::string ("compressor.") + band + ".upper_threshold", db, nullptr);
            }
        }
    }
    if (type == kFxTypeEq)
    {
        // an EQ band at Shelf with no gain is neutral; the Serum EQ default has no gain either
    }
    // everything else of the module
    forMap (fxMap, [&] (const std::string& nm, int v, int)
    {
        if (used[static_cast<size_t> (v)]) return;
        const std::string p = mp + "/" + nm;
        if (nm == "plainParams")
        {
            if (isDefaultBlock (v)) { noteDefault (v); return; }
            forMap (v, [&] (const std::string& q, int w, int)
            {
                if (used[static_cast<size_t> (w)]) return;
                const bool convParam = type == kFxTypeConvolve && (q == "kParamLevelOut");
                (void) convParam;
                entry (ItemKind::dropped, Reason::noEngineEquivalent, area, p + "/" + q, valueText (w), "", "", "effect_parameter_not_modelled");
                consume (w);
            });
            consume (v);
        }
        else if ((type == kFxTypePhaser || type == kFxTypeChorus || type == kFxTypeFlanger) && nm == "lfophasor" && isNumber (v))
        {
            const double phase = num (v);
            const char* key = type == kFxTypeChorus ? "chorus.classic_phase" : (type == kFxTypeFlanger ? "flanger.classic_phase" : "phaser.start_phase");
            const double degrees = put (key, 360.0 * (phase - std::floor (phase)), nullptr);
            const char* detail = type == kFxTypeChorus ? "chorus_sweep_phase" : (type == kFxTypeFlanger ? "flanger_sweep_phase" : "phaser_sweep_phase");
            entry (ItemKind::approximated, Reason::exact, area, p, valueText (v), key, fmt (degrees), detail);
            consume (v);
        }
        else if (type == kFxTypeHyperDimension && nm == "lfo" && N (v).type == cbor::Type::array && ! N (v).floatArray && N (v).count >= 2)
        {
            // the stored start phases of the voice delay triangles (row 0 left, row 1 right, one entry per voice, m-443)
            for (uint32_t row = 0; row < 2; ++row)
            {
                const int r = static_cast<int> (d.kids[N (v).first + row]);
                if (N (r).type != cbor::Type::array || ! N (r).floatArray) continue;
                for (uint32_t k = 0; k < 7 && k < N (r).count; ++k)
                    put (std::string ("hyperdim.lfo_") + (row == 0 ? "l" : "r") + std::to_string (k), d.arrayNumber (static_cast<uint32_t> (r), k), nullptr);
            }
            acctRest (v, ItemKind::approximated, Reason::exact, area, p, "hyperdim.lfo_l0 .. lfo_r6", "", "hyper_voice_start_phases");
        }
        else if (nm == "lfophasor" || nm == "lfo") acctRest (v, ItemKind::ignored, Reason::exact, area, p, "", "", "effect_lfo_runtime_state");
        else if (nm == "PZs")
        {
            // REMAINDER item 4 (S4): the response curve of the FX filter (the main FX filter only: the curve of the content belongs to fxfilter)
            const int typeNode = find ("kParamType");
            const bool pzFilterType = instanceZero && type == kFxTypeFilter && isText (typeNode) && str (typeNode) == "PZ_SVF";
            pzFilter (v, pp, instanceZero && type == kFxTypeFilter ? "fxfilter" : "", pzFilterType, area, p);
        }
        else if (nm == "numChannels" || nm == "numFrames" || nm == "sampleRate" || nm == "sourceRate") acctRest (v, ItemKind::ignored, Reason::exact, area, p, "", "", "derived_from_the_impulse_data");
        else if (nm == "embeddedIR" || nm == "relativePathToIR") acctRest (v, ItemKind::dropped, Reason::limitExceeded, area, p, "", "", "only_one_impulse_response_per_patch");
    });
    // the drawn X-Shaper curves of the distortion
    const int flex = get (node, "flex");
    if (flex >= 0 && N (flex).type == cbor::Type::array && ! N (flex).floatArray)
    {
        const bool shaper = type == kFxTypeDistortion;
        for (uint32_t q = 0; q < N (flex).count && q < 2; ++q)
        {
            const int c = static_cast<int> (d.kids[N (flex).first + q]);
            if (! isMap (c) || N (c).count == 0) continue;
            std::vector<ContentPoint> pts;
            if (shaper && pointsFromCurve (c, pts, true))
            {
                (q == 0 ? R.shaperA : R.shaperB) = reduce (pts, kMaxCurvePoints);
                acctRest (c, ItemKind::approximated, Reason::tierNote, area, path + "/flex/" + std::to_string (q), "", "", "x_shaper_curve_as_shaper_curve");
            }
        }
        acctRest (flex, ItemKind::ignored, Reason::exact, area, path + "/flex", "", "", "effect_curve_slots_empty");
    }
    restOfUnit ("effect_detail_not_modelled");
    (void) index;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// modulation destinations
// ---------------------------------------------------------------------------------------------------------------------------------------
Importer::Dest Importer::destOf (const std::string& type, int id, const std::string& param)
{
    Dest out;
    const auto fromRules = [&] (std::initializer_list<const char*> scopes, int n) -> bool
    {
        for (const char* scope : scopes)
        {
            size_t count = 0;
            const Rule* rows = rulesOf (scope, count);
            for (size_t i = 0; i < count; ++i)
                if (std::strcmp (rows[i].scope, scope) == 0 && param == rows[i].param && rows[i].key[0])
                {
                    out.key = keyOf (rows[i].key, n);
                    out.fid = rows[i].fid;
                    out.note = rows[i].note;
                    out.ok = true;
                    out.dbLaw = rows[i].conv == Conv::dbFromLin || rows[i].conv == Conv::compThresh;   // the measured threshold is a dB value too
                    out.srcKey = out.key;
                    return true;
                }
        }
        return false;
    };
    const int n = id + 1;
    if (type == "Oscillator")
    {
        if (id >= 0 && id <= 2)
        {
            if (param == "kParamOctave") { out.key = keyOf ("osc#.octave_mod", n); out.ok = true; out.note = "octave_knob_moves_whole_octaves_ten_per_full_depth"; return out; }
            if (param == "kParamPitch") { out.key = keyOf ("osc#.transpose", n); out.ok = true; out.fid = Fid::close; out.note = "semitones_share_the_transpose_range"; return out; }
            if (param == "kParamScanRate") { out.key = keyOf ("osc#.sample.scan", n); out.ok = true; return out; }
            // GROUPB WP-05 (A399): the single slice destination: the depth is a share of the slice list (+-100 % = every slice)
            if (param == "kParamSlicingSingleSlice") { out.key = keyOf ("osc#.sample.slice", n); out.ok = true; out.fid = Fid::approx; out.note = "single_slice_depth_is_a_share_of_the_slice_list"; return out; }
            if (param == "kParamPitchRatio") { out.key = keyOf ("osc#.pitch_coarse", n); out.ok = true; out.fid = Fid::approx; return out; }
            if (param == "kParamHzOffset") { out.key = keyOf ("osc#.hz_offset", n); out.ok = true; out.note = "ratio_mode_hz_offset_modulated_over_2000_hz"; return out; }
            if (fromRules ({ "Osc", "OscZone" }, n)) return out;
        }
        else if (id == 3) { if (param == "kParamPitch") { out.key = "noise.pitch"; out.ok = true; return out; } if (fromRules ({ "Noise" }, 1)) return out; }
        else if (id == 4)
        {
            if (param == "kParamOctave") { out.key = "osc4.transpose"; out.ok = true; out.fid = Fid::close; out.note = "octave_times_12_in_transpose"; return out; }
            if (param == "kParamPitch") { out.key = "osc4.pitch_coarse"; out.ok = true; out.fid = Fid::close; out.note = "semitones_in_pitch_coarse"; return out; }
            if (param == "kParamCoarsePit") { out.key = "osc4.pitch_coarse"; out.ok = true; return out; }   // the 128 st span of the other oscillators' Coarse (m-551)
            if (fromRules ({ "Sub", "OscZone" }, 4)) return out;
        }
    }
    else if (type == "WTOsc" || type == "SampleOsc" || type == "MultiSampleOsc" || type == "GranularOsc" || type == "SpectralOsc")
    {
        if (param == "kParamTablePos" && type == "WTOsc") { out.key = keyOf ("osc#.frame", n); out.ok = true; return out; }
        if (type == "WTOsc" ? fromRules ({ "WT", "Warp" }, n) : type == "MultiSampleOsc" ? fromRules ({ "Multi", "Warp" }, n) : fromRules ({ "Warp" }, n)) return out;
    }
    else if (type == "NoiseOsc") { if (fromRules ({ "NoiseOsc" }, 1)) return out; }
    else if (type == "SubOsc") { if (fromRules ({ "SubOsc" }, 1)) return out; }
    else if (type == "VoiceFilter") { if (fromRules ({ "Filter" }, n)) return out; }
    else if (type == "Env") { if (fromRules ({ "Env" }, n)) return out; }
    else if (type == "Macro") { if (fromRules ({ "Macro" }, n)) return out; }
    else if (type == "Global")
    {
        if (param == "kParamVoiceAmp") { out.key = "master.volume"; out.ok = true; out.fid = Fid::exact; out.note = "voice_amp_linear_gain"; out.dbLaw = true; out.srcKey = "master.volume"; return out; }
        if (fromRules ({ "Global" }, 1)) return out;
    }
    else if (type == "ModSlot")
    {
        // REMAINDER item 1 (A449): the RISE / FALL / DELAY of another slot are modulatable keys now (backlog S8); the depth is a share of the key's range (RISE / FALL: the Serum knob is
        // quadratic in time, so the depth is approximate; DELAY: the destinations seen are tempo synced, so the beats key)
        if (id >= 0 && id < kNumModSlots)
        {
            const std::string pfx = modPrefix (id);
            if (param == "kParamSmoothRise") { out.key = pfx + ".rise"; out.ok = true; out.fid = Fid::approx; out.note = "slot_rise_destination_depth_is_a_share_of_the_range"; return out; }
            if (param == "kParamSmoothFall") { out.key = pfx + ".fall"; out.ok = true; out.fid = Fid::approx; out.note = "slot_fall_destination_depth_is_a_share_of_the_range"; return out; }
            if (param == "kParamDelayOffset") { out.key = pfx + ".delay_beats"; out.ok = true; out.fid = Fid::approx; out.note = "slot_delay_destination_depth_is_a_share_of_the_range"; return out; }
        }
    }
    else if (type == "LFO")
    {
        if (id >= 0 && id < 10)
        {
            const int rj = randomLfoOf[id];
            if (rj < 0) { out.whyText = "path_or_surplus_random_lfo"; return out; }
            const std::string pfx = rj > 0 ? "rlfo" + std::to_string (rj) : "lfo" + std::to_string (n);
            if (param == "kParamRate") { out.key = pfx + ".rate"; out.ok = true; out.fid = Fid::close; out.note = "tempo_rate_modulated_as_hz"; return out; }
            if (rj == 0 && param == "kParamPhase") { out.key = pfx + ".phase"; out.ok = true; return out; }
            if (rj == 0 && param == "kParamRise") { out.key = pfx + ".fade_in"; out.ok = true; return out; }
            if (rj == 0 && param == "kParamDelay") { out.key = pfx + ".delay"; out.ok = true; return out; }
            if (rj == 0 && param == "kParamSmooth") { out.key = pfx + ".smooth_time"; out.ok = true; out.fid = Fid::approx; return out; }
        }
    }
    else if (type == "RoutingSlot")
    {
        static const char* const prefix[5] = { "osc1", "osc2", "osc3", "noise", "osc4" };
        if (id >= 0 && id <= 4)
        {
            if (param == "kParamFXBus1Level") { out.key = std::string (prefix[id]) + ".bus1_send"; out.ok = true; return out; }
            if (param == "kParamFXBus2Level") { out.key = std::string (prefix[id]) + ".bus2_send"; out.ok = true; return out; }
            if (param == "kParamFilterBalance") { out.key = std::string (prefix[id]) + ".filter_blend"; out.ok = true; return out; }
        }
        else if (id == 5 || id == 6)
        {
            if (param == "kParamFXBus1Level") { out.key = "filter" + std::to_string (id - 4) + ".bus1_send"; out.ok = true; return out; }
            if (param == "kParamFXBus2Level") { out.key = "filter" + std::to_string (id - 4) + ".bus2_send"; out.ok = true; return out; }
        }
    }
    else if (type.rfind ("FX", 0) == 0 && type != "FXRack")
    {
        const int rack = id / 100, pos = id % 100;
        if (rack >= 0 && rack < 3 && pos >= 0 && pos < static_cast<int> (placed[rack].size()))
        {
            const PlacedFx& pf = placed[rack][static_cast<size_t> (pos)];
            if (pf.type != 0 && pf.serumName == type)
            {
                size_t count = 0;
                const Rule* rows = fxRulesOf (pf.type, count);
                std::string bandKey;
                if (pf.type == kFxTypeEq && param.size() > 6 && param.rfind ("kParam", 0) == 0 && (param.back() == '1' || param.back() == '2'))
                {
                    const std::string& group = pf.eq[param.back() - '1'];
                    const std::string base = param.substr (6, param.size() - 7);
                    if (! group.empty() && (base == "Freq" || base == "Gain" || base == "Reso"))
                        bandKey = "eq." + group + (base == "Freq" ? ".cutoff" : base == "Gain" ? ".gain" : ".resonance");
                }
                if (pf.multibandCompressor && param.size() == 11 && param.compare (0, 10, "kParamGain") == 0
                    && param.back() >= '0' && param.back() <= '2')
                {
                    static constexpr const char* bandGains[] = { "compressor.low.gain", "compressor.mid.gain", "compressor.high.gain" };
                    bandKey = bandGains[param.back() - '0'];
                }
                if (! bandKey.empty())
                {
                    const FxTypeDescriptor& desc = fxTypeDescriptor (pf.type);
                    const int src = indexOf (bandKey);
                    for (int q = 0; q < desc.count; ++q)
                        if (desc.source[q] == src)
                        {
                            out.key = pf.slot < 0 ? bandKey : paramTable()[fxInstanceKeys (pf.slot).p[q]].key;
                            out.ok = true;
                            out.fid = Fid::close;
                            if (pf.multibandCompressor)
                            {
                                // The original band gain moves 48 dB at full modulation depth (m-651).
                                const auto& gain = paramTable()[src];
                                out.amountScale = 48.0 / (gain.max - gain.min);
                                out.note = "multiband_gain_modulated_in_decibels";
                            }
                            else
                                out.note = "eq_band_modulated_on_its_group";
                            return out;
                        }
                }
                for (size_t i = 0; i < count; ++i)
                    if (param == rows[i].param)
                    {
                        out.dbLaw = rows[i].conv == Conv::dbFromLin || rows[i].conv == Conv::compThresh;   // the measured threshold is a dB value too
                        out.srcKey = rows[i].key;
                        if (pf.slot < 0) { out.key = rows[i].key; out.ok = true; out.fid = rows[i].fid; return out; }
                        const FxTypeDescriptor& desc = fxTypeDescriptor (pf.type);
                        const int src = indexOf (rows[i].key);
                        for (int q = 0; q < desc.count; ++q)
                            if (desc.source[q] == src)
                            {
                                out.key = paramTable()[fxInstanceKeys (pf.slot).p[q]].key;
                                out.ok = true;
                                out.fid = rows[i].fid;
                                out.note = rows[i].note;
                                return out;
                            }
                    }
                out.whyText = "effect_parameter_not_modelled";
                return out;
            }
            out.whyText = "effect_not_imported";
            return out;
        }
        out.whyText = "effect_not_found";
        return out;
    }
    if (out.whyText.empty()) out.whyText = "destination_not_modelled";
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// the matrix
// ---------------------------------------------------------------------------------------------------------------------------------------
void Importer::modSlots()
{
    struct Bus { bool used = false; std::string source; double amount = 0.0; };
    Bus buses[16];
    int slotsUsed = 0;
    for (int k = 0; k < 64 && ! cancelled(); ++k)
    {
        const std::string name = "ModSlot" + std::to_string (k);
        const int S = get (0, name.c_str());
        if (S < 0) continue;
        const std::string pfx = modPrefix (k), area = "mod" + std::to_string (k + 1);
        const int src = get (S, "source");
        const int pp = get (S, "plainParams");
        if (src < 0 || N (src).type != cbor::Type::array || N (src).count < 1 || d.arrayNumber (static_cast<uint32_t> (src), 0) == 0.0)
        {
            acctRest (S, ItemKind::ignored, Reason::defaulted, area, name, "", "", "empty_modulation_slot");
            continue;
        }
        const int a = static_cast<int> (d.arrayNumber (static_cast<uint32_t> (src), 0));
        const int b = N (src).count > 1 ? static_cast<int> (d.arrayNumber (static_cast<uint32_t> (src), 1)) : 0;
        const int typeNode = get (S, "destModuleTypeString"), idNode = get (S, "destModuleID"), paramNode = get (S, "destModuleParamName");
        const std::string destType = isText (typeNode) ? str (typeNode) : "", destParam = isText (paramNode) ? str (paramNode) : "";
        const int destId = idNode >= 0 ? static_cast<int> (num (idNode)) : 0;
        const int bypass = get (pp, "kParamBypass");
        if (! switchesModulated && isNumber (bypass) && num (bypass) == 1.0)
            reportPaths[name] = SerumLossImpact::inactive;
        else if (destType == "Arp" || destType == "ClipPlayer")
            reportPaths[name] = SerumLossImpact::performance;
        else if (isNumber (idNode) && (destType == "Oscillator" || destType == "VoiceFilter"))
        {
            auto target = reportPaths.find (destType + std::to_string (destId));
            if (target != reportPaths.end()) reportPaths[name] = target->second;
        }
        else if (isNumber (idNode) && destType.rfind ("FX", 0) == 0 && destType.rfind ("FXSplit", 0) != 0 && destType != "FXRack")
        {
            // a route into an FX unit that is stored disabled and that nothing switches on is inactive: the unit id is 100 * rack + position in the rack. The key
            // `<unit type><id>` of an earlier pass is used when present, else the unit is read from the rack list here, so the answer does not depend on the order of the passes
            const std::string key = destType + std::to_string (destId);
            const auto target = reportPaths.find (key);
            if (target != reportPaths.end())
                reportPaths[name] = target->second;
            else if (! switchesModulated && destId >= 0 && destId / 100 < 3)
            {
                const int list = get (get (0, ("FXRack" + std::to_string (destId / 100)).c_str()), "FX");
                const uint32_t pos = static_cast<uint32_t> (destId % 100);
                if (list >= 0 && N (list).type == cbor::Type::array && ! N (list).floatArray && pos < N (list).count)
                {
                    int body = -1;
                    forMap (static_cast<int> (d.kids[N (list).first + pos]), [&] (const std::string& nm, int v, int) { if (nm == destType && isMap (v)) body = v; });
                    const int enable = get (get (body, "plainParams"), "kParamEnable");
                    if (body >= 0 && isNumber (enable) && num (enable, 1.0) == 0.0)
                        reportPaths[name] = SerumLossImpact::inactive;
                }
            }
        }
        // the main source
        const char* sname = "";
        Fid sfid = Fid::exact;
        int mainChoice = sourceChoiceOf (a, sname, sfid);
        if (a >= 6 && a <= 15)
        {
            const int rj = randomLfoOf[a - 6];
            if (rj < 0) mainChoice = -1;
            else if (rj > 0) { sname = ""; mainChoice = -1; const ModSourceInfo* t = modSourceTable(); for (size_t q = 0; q < modSourceCount(); ++q) if (std::string (t[q].key) == "rlfo" + std::to_string (rj)) mainChoice = static_cast<int> (q) + 1; }
        }
        else if (a >= 39 && a <= 48) // the Y output of LFO 1 .. 10: only the random (attractor) LFOs have one (m-522)
        {
            const int rj = randomLfoOf[a - 39];
            mainChoice = -1;
            if (rj > 0) { const ModSourceInfo* t = modSourceTable(); for (size_t q = 0; q < modSourceCount(); ++q) if (std::string (t[q].key) == "rlfo" + std::to_string (rj) + "_y") { mainChoice = static_cast<int> (q) + 1; sname = t[q].key; } }
        }
        // a modulation of the point of an LFO shape: kept as the source of the point
        if (destType == "LFOPointModBus")
        {
            if (destId >= 0 && destId < 16 && mainChoice > 0)
            {
                buses[destId].used = true;
                buses[destId].source = modSourceTable()[mainChoice - 1].key;
                buses[destId].amount = clampd (num (get (pp, "kParamAmount"), 0.0) / 100.0, -kMaxPointModAmount, kMaxPointModAmount);
                acctRest (S, ItemKind::approximated, Reason::tierNote, area, name, "", "", "point_modulation_bus_kept_as_point_source");
            }
            else acctRest (S, ItemKind::dropped, Reason::modSourceUnsupported, area, name, "", "", "point_modulation_source_unsupported");
            continue;
        }
        if (mainChoice < 0)
        {
            const size_t before = R.report.entries.size();
            acctRest (S, ItemKind::dropped, Reason::modSourceUnsupported, area, name, "", "", "modulation_source_not_modelled");
            if (R.report.entries.size() > before) R.report.entries.back().serumValue = destType + "#" + std::to_string (destId) + " " + destParam + " src=" + std::to_string (a) + "," + std::to_string (b);
            continue;
        }
        const Dest dest = destOf (destType, destId, destParam);
        const std::string desc = destType + "#" + std::to_string (destId) + " " + destParam + " src=" + std::to_string (a) + "," + std::to_string (b);
        int choice = 0;
        if (dest.ok)
        {
            const int idx = indexOf (dest.key);
            choice = idx >= 0 ? static_cast<int> (modDestinationChoiceOf (static_cast<size_t> (idx))) : 0;
        }
        if (choice <= 0)
        {
            // the entry carries the destination as its value and path, so that the census (--report-unmapped) lists the destination, not "map[6]"
            const int left = unusedLeaves (S);
            if (left > 0) entry (ItemKind::dropped, Reason::modDestinationUnsupported, area, name + "/destModule*", destType + "#" + std::to_string (destId) + " " + destParam, "", "", dest.ok ? "destination_is_not_modulatable" : dest.whyText, left);
            consume (S);
            continue;
        }
        ++slotsUsed;
        store (pfx + ".source", mainChoice);
        store (pfx + ".destination", choice);
        entry (sfid == Fid::approx ? ItemKind::approximated : ItemKind::imported, sfid == Fid::approx ? Reason::enumRemapped : Reason::exact, area, name + "/source", std::to_string (a) + "," + std::to_string (b),
               pfx + ".source", sname, sfid == Fid::approx ? "source_nearest" : "serum_source_id", 1);
        // the aux source: the second element of the array
        int auxLeaves = 1;
        if (b != 0)
        {
            const char* an = "";
            Fid afid = Fid::exact;
            int auxChoice = sourceChoiceOf (b, an, afid);
            if (b >= 6 && b <= 15)
            {
                const int rj = randomLfoOf[b - 6];
                if (rj < 0) auxChoice = -1;
                else if (rj > 0) { auxChoice = -1; const ModSourceInfo* t = modSourceTable(); for (size_t q = 0; q < modSourceCount(); ++q) if (std::string (t[q].key) == "rlfo" + std::to_string (rj)) auxChoice = static_cast<int> (q) + 1; }
            }
            else if (b >= 39 && b <= 48)
            {
                const int rj = randomLfoOf[b - 39];
                auxChoice = -1;
                if (rj > 0) { const ModSourceInfo* t = modSourceTable(); for (size_t q = 0; q < modSourceCount(); ++q) if (std::string (t[q].key) == "rlfo" + std::to_string (rj) + "_y") auxChoice = static_cast<int> (q) + 1; }
            }
            if (auxChoice > 0)
            {
                store (pfx + ".aux_source", auxChoice);
                entry (afid == Fid::approx ? ItemKind::approximated : ItemKind::imported, afid == Fid::approx ? Reason::enumRemapped : Reason::exact, area, name + "/source[1]", std::to_string (b), pfx + ".aux_source", an, "");
            }
            else entry (ItemKind::dropped, Reason::modSourceUnsupported, area, name + "/source[1]", std::to_string (b), "", "", "aux_source_not_modelled");
        }
        else entry (ItemKind::ignored, Reason::exact, area, name + "/source[1]", "0", "", "", "no_aux_source");
        (void) auxLeaves;
        consume (src);
        // destination fields
        {
            entry (dest.fid == Fid::approx ? ItemKind::approximated : ItemKind::imported, dest.fid == Fid::approx ? Reason::enumRemapped : Reason::exact, area, name + "/destModule*", destType + "#" + std::to_string (destId) + " " + destParam,
                   pfx + ".destination", dest.key, dest.note.empty() ? "modulation_destination" : dest.note, 4);
            for (const char* q : { "destModuleTypeString", "destModuleID", "destModuleParamName", "destModuleParamID" })
            {
                const int nd = get (S, q);
                if (nd >= 0) used[static_cast<size_t> (nd)] = 1;
            }
        }
        forMap (S, [&] (const std::string& q, int, int kn) { if (q.rfind ("destModule", 0) == 0) used[static_cast<size_t> (kn)] = 1; });
        // drawn curves
        const int flex = get (S, "flex");
        const int mainFlag = get (pp, "kParamMainCurveData"), auxFlag = get (pp, "kParamAuxCurveData");
        ContentModCurve curves;
        curves.slot = k + 1;
        if (flex >= 0 && N (flex).type == cbor::Type::array && ! N (flex).floatArray)
        {
            for (uint32_t q = 0; q < N (flex).count; ++q)
            {
                const int c = static_cast<int> (d.kids[N (flex).first + q]);
                if (isMap (c) && N (c).count == 0) { consume (c); continue; }
                const std::string path = name + "/flex/" + std::to_string (q);
                const int flag = q == 0 ? mainFlag : auxFlag;
                std::vector<ContentPoint> pts;
                if (q < 2 && (flag < 0 || num (flag) < 0.5))
                    acctRest (c, ItemKind::ignored, Reason::exact, area, path, "", "", "inactive_modulation_curve");
                else if (q < 2 && pointsFromCurve (c, pts, true))
                {
                    const bool simplified = pts.size() > kMaxModCurvePoints;
                    auto& target = q == 0 ? curves.points : curves.auxPoints;
                    target = reduce (pts, kMaxModCurvePoints);
                    acctRest (c, simplified ? ItemKind::approximated : ItemKind::imported, simplified ? Reason::tierNote : Reason::exact, area, path,
                              pfx + (q == 0 ? ".source" : ".aux_source"), "curve", simplified ? "modulation_curve_reduced" : "modulation_curve_stored");
                }
                else acctRest (c, ItemKind::dropped, Reason::noEngineEquivalent, area, path, "", "", "modulation_curve_unreadable");
            }
            consume (flex);
        }
        // the parameters of the slot
        if (isMap (pp))
        {
            const auto number = [&] (const char* nm, const char* tail, double scale, double lo, double hi, const char* detail, ItemKind okKind = ItemKind::imported)
            {
                const int v = get (pp, nm);
                if (v < 0) return;
                bool cl = false;
                const std::string key = pfx + "." + tail;
                const double st = store (key, clampd (num (v) * scale, lo, hi), &cl);
                const int ki = indexOf (key);
                if (ki >= 0) setByFile[static_cast<size_t> (ki)] = 1;
                entry (cl ? ItemKind::approximated : okKind, cl ? Reason::clamped : Reason::exact, area, name + "/plainParams/" + nm, valueText (v), key, fmt (st), detail);
                consume (v);
            };
            {
                // a destination whose Serum value is a linear gain (0 .. 1) is a dB value here: the same relative depth would move it over the whole dB range, so the
                // depth is limited to 24 dB down / 12 dB up (A346)
                double scale = 1.0;
                const int amountNode = get (pp, "kParamAmount");
                const bool sourceFilterLaw = destType == "VoiceFilter" && destId >= 0 && destId < 2
                                             && (destParam == "kParamDrive" || destParam == "kParamLevelOut");
                // the Level knob of an FX unit: the route adds to the knob (gain (2 v)^2, v = 0 .. 1), so the module applies the depth in the knob domain (FxModule::levelGainOf) and the
                // stored amount is the source amount, not the 24 / 12 dB limited one
                const bool fxLevelKnob = destType.rfind ("FX", 0) == 0 && destParam == "kParamLevelOut";
                if (!sourceFilterLaw && !fxLevelKnob && dest.dbLaw && amountNode >= 0)
                {
                    const int diIdx = indexOf (dest.srcKey.empty() ? dest.key : dest.srcKey);
                    if (diIdx >= 0)
                    {
                        const ParamInfo& di = paramTable()[static_cast<size_t> (diIdx)];
                        const double range = static_cast<double> (di.max - di.min);
                        if (range > 0.0)
                        {
                            scale = (num (amountNode) < 0 ? 24.0 : 12.0) / range;
                            if (scale > 1.0) scale = 1.0;
                        }
                    }
                }
                if (scale < 1.0 && amountNode >= 0)
                {
                    bool cl = false;
                    const double st = store (pfx + ".amount", clampd (num (amountNode) * scale, -100, 100), &cl);
                    const int ai = indexOf (pfx + ".amount");
                    if (ai >= 0) setByFile[static_cast<size_t> (ai)] = 1;
                    entry (ItemKind::approximated, Reason::tierNote, area, name + "/plainParams/kParamAmount", valueText (amountNode), pfx + ".amount", fmt (st), "db_destination_depth_limited");
                    consume (amountNode);
                }
                else
                    number ("kParamAmount", "amount", dest.amountScale, -100, 100, "");
            }
            number ("kParamBipolar", "bipolar", 1.0, 0, 1, "");
            number ("kParamBypass", "bypass", 1.0, 0, 1, "");
            number ("kParamAuxInverted", "aux_inv", 1.0, 0, 1, "");
            const auto bend = [&] (const char* nm, const char* tail, bool inactive)
            {
                const int v = get (pp, nm);
                const bool fitted = v >= 0 && std::abs (num (v)) >= 0.5 && !inactive;
                number (nm, tail, 0.1, -10, 10, fitted ? "measured_matrix_curve_fit" : "",
                        fitted ? ItemKind::approximated : ItemKind::imported);
            };
            bend ("kParamCurveIn", "power", !curves.points.empty());
            bend ("kParamAuxCurve", "aux_power", b == 0 || !curves.auxPoints.empty());
            number ("kParamOut", "aux_output", 1.0, 0, 100, "measured_slot_output_scale");
        }
        if (!curves.points.empty() || !curves.auxPoints.empty())
            R.modCurves.push_back (std::move (curves));
        // RISE / FALL of the slot (GROUPB WP-08, A408; the keys modNN.rise / fall since REMAINDER item 1, A449): kParamSmoothRise / Fall are 0 .. 100 of the knob, read as
        // 2000 ms x (v / 100)^2; kParamSmoothLink (absent: linked) makes a missing one follow the stored one
        {
            const int riseNode = get (pp, "kParamSmoothRise"), fallNode = get (pp, "kParamSmoothFall"), linkNode = get (pp, "kParamSmoothLink");
            if (riseNode >= 0 || fallNode >= 0)
            {
                double rise = riseNode >= 0 ? num (riseNode) : 0.0, fall = fallNode >= 0 ? num (fallNode) : 0.0;
                const bool linked = linkNode >= 0 ? num (linkNode) >= 0.5 : true;
                if (linked && riseNode >= 0 && fallNode < 0) fall = rise;
                if (linked && fallNode >= 0 && riseNode < 0) rise = fall;
                const auto toMs = [] (double v) { const double u = clampd (v, 0.0, 100.0) / 100.0; return std::min<double> (kMaxModSlewMs, 2000.0 * u * u); };
                const double riseMs = toMs (rise), fallMs = toMs (fall);
                store (pfx + ".rise", riseMs);
                store (pfx + ".fall", fallMs);
                setByFile[static_cast<size_t> (indexOf (pfx + ".rise"))] = 1;
                setByFile[static_cast<size_t> (indexOf (pfx + ".fall"))] = 1;
                if (riseNode >= 0) { entry (ItemKind::approximated, Reason::enumRemapped, area, name + "/plainParams/kParamSmoothRise", valueText (riseNode), pfx + ".rise", fmt (riseMs), "modulation_rise_knob_law_assumed"); consume (riseNode); }
                if (fallNode >= 0) { entry (ItemKind::approximated, Reason::enumRemapped, area, name + "/plainParams/kParamSmoothFall", valueText (fallNode), pfx + ".fall", fmt (fallMs), "modulation_fall_knob_law_assumed"); consume (fallNode); }
                if (linkNode >= 0) { entry (ItemKind::ignored, Reason::exact, area, name + "/plainParams/kParamSmoothLink", valueText (linkNode), "", "", "rise_fall_link_flag"); consume (linkNode); }
            }
        }
        {
            // the link flag of a slot that has no RISE / FALL: nothing to link
            const int linkLeft = get (pp, "kParamSmoothLink");
            if (linkLeft >= 0 && ! used[static_cast<size_t> (linkLeft)]) { entry (ItemKind::ignored, Reason::exact, area, name + "/plainParams/kParamSmoothLink", valueText (linkLeft), "", "", "rise_fall_link_flag_without_a_time"); consume (linkLeft); }
        }
        // DELAY of the slot (REMAINDER item 1, A450): kParamDelayOffset 0 .. 1 with kParamDelayBeatSync: tempo synced one bar (4 beats) x the value, otherwise 4000 ms x the value
        {
            const int delayNode = get (pp, "kParamDelayOffset"), syncNode = get (pp, "kParamDelayBeatSync");
            if (delayNode >= 0)
            {
                const double v = clampd (num (delayNode), 0.0, 1.0);
                const bool sync = syncNode >= 0 && num (syncNode) >= 0.5;
                const std::string key = pfx + (sync ? ".delay_beats" : ".delay");
                bool cl = false;
                const double st = store (key, sync ? 4.0 * v : 4000.0 * v, &cl);
                setByFile[static_cast<size_t> (indexOf (key))] = 1;
                if (sync)
                {
                    store (pfx + ".delay_sync", 1);
                    setByFile[static_cast<size_t> (indexOf (pfx + ".delay_sync"))] = 1;
                }
                entry (ItemKind::approximated, Reason::enumRemapped, area, name + "/plainParams/kParamDelayOffset", valueText (delayNode), key, fmt (st), "modulation_delay_scale_assumed");
                consume (delayNode);
            }
            if (syncNode >= 0)
            {
                if (delayNode >= 0) entry (ItemKind::imported, Reason::exact, area, name + "/plainParams/kParamDelayBeatSync", valueText (syncNode), pfx + ".delay_sync", "", "modulation_delay_tempo_sync");
                else entry (ItemKind::ignored, Reason::exact, area, name + "/plainParams/kParamDelayBeatSync", valueText (syncNode), "", "", "delay_sync_without_delay");
                consume (syncNode);
            }
        }
        if (mainFlag >= 0) { entry (ItemKind::imported, Reason::exact, area, name + "/plainParams/kParamMainCurveData", valueText (mainFlag), "", "", "curve_flag"); consume (mainFlag); }
        if (auxFlag >= 0) { entry (ItemKind::imported, Reason::exact, area, name + "/plainParams/kParamAuxCurveData", valueText (auxFlag), "", "", "curve_flag"); consume (auxFlag); }
        // what is left of the slot
        std::vector<Unmapped> um;
        forMap (pp, [&] (const std::string& nm, int v, int) { if (! used[static_cast<size_t> (v)]) um.push_back ({ nm, v }); });
        for (const Unmapped& u : um)
        {
            if (u.name == "kParamCurveOut")
            {
                // the output curve value of a slot does not change the modulation (level of a volume route identical at -50 / 0 / 50 / 100, m-558)
                entry (ItemKind::ignored, Reason::exact, area, name + "/plainParams/" + u.name, valueText (u.node), "", "", "output_curve_value_has_no_effect");
                consume (u.node);
                continue;
            }
            const char* why = u.name.rfind ("kParamSmooth", 0) == 0 ? "modulation_slew_not_modelled" : u.name.rfind ("kParamDelay", 0) == 0 ? "modulation_delay_not_modelled" : "serum_feature_not_modelled";
            entry (ItemKind::dropped, Reason::noEngineEquivalent, area, name + "/plainParams/" + u.name, valueText (u.node), "", "", why);
            consume (u.node);
        }
        acctRest (S, ItemKind::dropped, Reason::noEngineEquivalent, area, name, "", "", "modulation_slot_detail_not_modelled");
    }
    // the assignments of bus values to LFO points
    const int as = get (0, "lfoPointModAssignments");
    if (as >= 0 && N (as).type == cbor::Type::array && ! N (as).floatArray)
    {
        for (uint32_t q = 0; q < N (as).count; ++q)
        {
            const int e = static_cast<int> (d.kids[N (as).first + q]);
            const int bus = static_cast<int> (num (get (e, "busID"), -1)), lfoId = static_cast<int> (num (get (e, "lfoID"), -1)), type = static_cast<int> (num (get (e, "lfoType"), -1));
            const int point = static_cast<int> (num (get (e, "pointID"), -1)), target = static_cast<int> (num (get (e, "target"), -1));
            bool done = false;
            if (bus >= 0 && bus < 16 && buses[bus].used && type == 0 && lfoId >= 0 && lfoId < 10 && target >= 0 && target <= 2)
                for (ContentLfoShape& shape : R.lfoShapes)
                    if (shape.lfo == lfoId + 1 && lfoOrigPoints[lfoId] > 0 && static_cast<int> (shape.points.size()) == lfoOrigPoints[lfoId] + lfoPointOffset[lfoId])
                    {
                        const int at = point + lfoPointOffset[lfoId];
                        if (at < 0 || at >= static_cast<int> (shape.points.size())) break;
                        ContentModRef& m = target == 0 ? shape.points[static_cast<size_t> (at)].modX : target == 1 ? shape.points[static_cast<size_t> (at)].modY : shape.points[static_cast<size_t> (at)].modCurve;
                        m.present = true;
                        m.source = buses[bus].source;
                        m.amount = static_cast<float> (buses[bus].amount);
                        done = true;
                    }
            if (done) acctRest (e, ItemKind::approximated, Reason::tierNote, "lfo" + std::to_string (lfoId + 1), "lfoPointModAssignments/" + std::to_string (q), "", "", target == 0 ? "point_x_modulation" : target == 1 ? "point_y_modulation" : "point_curve_modulation");
            else acctRest (e, ItemKind::dropped, Reason::noEngineEquivalent, "lfo", "lfoPointModAssignments/" + std::to_string (q), "", "", "point_modulation_target_not_modelled");
        }
        consume (as);
    }
    (void) slotsUsed;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// velocity / note curves
// ---------------------------------------------------------------------------------------------------------------------------------------
void Importer::curves()
{
    const int sc = get (0, "scalars");
    if (sc < 0) return;
    for (const char* which : { "velo", "note" })
    {
        const int c = get (sc, which);
        if (c < 0) continue;
        const bool velo = std::strcmp (which, "velo") == 0;
        std::vector<ContentPoint> pts;
        bool identity = true;
        if (pointsFromCurve (c, pts, true))
        {
            for (const ContentPoint& p : pts) if (std::fabs (p.y - p.x) > 1e-4 || std::fabs (p.power) > 1e-4) identity = false;
            for (auto& p : pts) { p.modX = {}; p.modY = {}; p.modCurve = {}; }
            if (! identity) (velo ? R.velocityCurve : R.noteCurve) = reduce (pts, kMaxCurvePoints);
        }
        const int lg = get (c, "legato");
        if (lg >= 0)
        {
            const std::string key = velo ? "curve.velocity.legato" : "curve.note.legato";
            store (key, num (lg) >= 0.5 ? 1 : 0);
            entry (ItemKind::imported, Reason::exact, "voice", std::string ("scalars/") + which + "/legato", valueText (lg), key, num (lg) >= 0.5 ? "On" : "Off", "");
            consume (lg);
        }
        acctRest (c, identity ? ItemKind::ignored : ItemKind::imported, identity ? Reason::defaulted : Reason::exact, "voice", std::string ("scalars/") + which, velo ? "velocity curve" : "note curve", "",
                  identity ? "curve_is_the_identity" : "scalar_curve_points_and_bends");
    }
    consume (sc);
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// the sweep and the effect chain / shape files
// ---------------------------------------------------------------------------------------------------------------------------------------
namespace
{
struct Agg { int count = 0; bool ui = false; std::string detail; };

void sweepNode (const cbor::Doc& d, const std::vector<uint8_t>& used, int node, std::string path, int depth, std::map<std::string, Agg>& agg, int& defaults)
{
    if (used[static_cast<size_t> (node)]) return;
    const cbor::Node& n = d.nodes[static_cast<size_t> (node)];
    if (n.type == cbor::Type::map)
    {
        for (uint32_t k = 0; k < n.count; ++k)
        {
            const std::string key = d.text (d.kids[n.first + 2 * k]);
            const int child = static_cast<int> (d.kids[n.first + 2 * k + 1]);
            if (used[static_cast<size_t> (child)]) continue;
            sweepNode (d, used, child, depth < 3 ? (path.empty() ? key : path + "/" + key) : path, depth + 1, agg, defaults);
        }
        return;
    }
    if (n.type == cbor::Type::array)
    {
        if (n.floatArray) { agg[path].count += static_cast<int> (n.count); return; }
        for (uint32_t k = 0; k < n.count; ++k)
            sweepNode (d, used, static_cast<int> (d.kids[n.first + k]), path, depth + 1, agg, defaults);
        return;
    }
    if (n.type == cbor::Type::text && d.isText (static_cast<uint32_t> (node), "default")) { ++defaults; return; }
    agg[path].count += 1;
}
} // namespace

void Importer::finish()
{
    std::map<std::string, Agg> agg;
    int defaults = 0;
    if (! d.nodes.empty()) sweepNode (d, used, 0, "", 0, agg, defaults);
    defaults += defaultLeaves;
    if (defaults > 0) entry (ItemKind::ignored, Reason::defaulted, "voice", "", "default", "", "", "blocks_at_default", defaults);
    for (const auto& kv : agg)
    {
        const std::string& p = kv.first;
        const bool ui = p.find ("kUIParam") != std::string::npos || p.rfind ("SerumGUI", 0) == 0 || p.rfind ("ClipPlayer", 0) == 0;
        const char* detail = "serum_feature_not_modelled";
        if (p.rfind ("Arp", 0) == 0) detail = "arpeggiator_not_modelled";
        else if (p.rfind ("MidiClip", 0) == 0 || p.rfind ("ClipPlayer", 0) == 0 || p.rfind ("ArpClip", 0) == 0) detail = "clip_player_not_modelled";
        else if (p.rfind ("VoicePanel", 0) == 0) detail = "voice_panel_not_modelled";
        else if (p.rfind ("LFOPointModBus", 0) == 0) detail = "lfo_point_modulation_bus_state";
        else if (p.rfind ("midiMap", 0) == 0) detail = "midi_cc_map_not_imported";
        else if (p.rfind ("RetriggerState", 0) == 0) detail = "retrigger_state_not_modelled";
        entry (ui ? ItemKind::ignored : ItemKind::dropped, ui ? Reason::exact : Reason::noEngineEquivalent, "voice", p, "", "", "", ui ? "interface_state" : detail, kv.second.count);
    }
    SerumImportReport& rep = R.report;
    rep.unaccounted = rep.leaves - (rep.numImported + rep.numApproximated + rep.numDropped + rep.numIgnored);
    const auto& signal = rep.losses[static_cast<size_t> (SerumLossImpact::signal)];
    rep.fidelity = signal.droppedIssues > 0 ? Fidelity::degraded : (signal.approximatedIssues > 0 ? Fidelity::close : Fidelity::exact);
    for (size_t i = 0; i < touched.size(); ++i)
        if (touched[i]) R.touched.push_back (static_cast<int> (i));
}

void Importer::runFxFile()
{
    meta();
    const int fxMapNode = 0;
    (void) fxMapNode;
    if (con.fileType == "SerumFXRack")
        fxRack (0, true);
    else
    {
        // a single module: the body is {"FXPhaser": {...}, "fxType": ..., "type": n}
        std::string name;
        forMap (0, [&] (const std::string& nm, int v, int) { if (nm.rfind ("FX", 0) == 0 && nm != "fxType" && isMap (v)) name = nm; });
        if (! name.empty()) fxEntry (std::max (0, std::min (2, opt.fileRack)), 0, 0, "");
        const int ft = get (0, "fxType");
        if (ft >= 0 && ! used[static_cast<size_t> (ft)]) { entry (ItemKind::imported, Reason::exact, "fx", "fxType", valueText (ft), "", "", "effect_type_name"); consume (ft); }
    }
    unmappedTopLevel();
}

void Importer::runShape()
{
    meta();
    const int lfo = get (0, "LFO");
    std::vector<ContentPoint> pts;
    int loop = -1;
    if (lfo >= 0 && pointsFromCurve (lfo, pts, true, &loop))
    {
        R.shape.name = R.meta.name;
        R.shape.smooth = false;
        const bool reduced = pts.size() > static_cast<size_t> (kMaxLfoShapePoints);
        R.shape.points = reduce (pts, kMaxLfoShapePoints);
        for (auto& p : R.shape.points) { p.modX = {}; p.modY = {}; p.modCurve = {}; }
        acctRest (lfo, reduced ? ItemKind::approximated : ItemKind::imported, reduced ? Reason::truncated : Reason::exact, "shape", "LFO", "", "", reduced ? "shape_resampled_to_128_points" : "shape_points_and_curves");
    }
    else if (lfo >= 0) acctRest (lfo, ItemKind::dropped, Reason::noEngineEquivalent, "shape", "LFO", "", "", "shape_unreadable");
    unmappedTopLevel();
}

void Importer::runMidiMap()
{
    meta();
    midiMapSection (get (0, "midiMap"), "midiMap");
    unmappedTopLevel();
}

void Importer::runStyle()
{
    meta();
    voicePanel (true);
    unmappedTopLevel();
}

void Importer::runPzFile()
{
    meta();
    const int single = get (0, "PZ"), multi = get (0, "PZs");
    if (single >= 0) pzFilter (single, -1, "", true, "filter", "PZ");
    else if (multi >= 0) pzFilter (multi, -1, "", true, "filter", "PZs");
    unmappedTopLevel();
}

void Importer::runUnmapped (const char* what)
{
    meta();
    unmappedTopLevel();
    (void) what;
}
} // namespace serumimport
} // namespace synthyboy
