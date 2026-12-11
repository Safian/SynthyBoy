// SynthyBoy - core/serum-import: the importer for a .SerumPreset.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// One pass over the value tree of the file. Every leaf is accounted exactly once: imported (a row of the tables of serum_map.cpp or a special rule),
// approximated (a nearest feature, a clamped range), dropped (no home in our model), or ignored (interface state, derived data, the "default" blocks).
// The final sweep reports whatever no rule consumed, so the numbers of the report always add up to the leaves of the file.
#include "serum_importer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "sha256.h"
#include "synthyboy/filters/filter_types.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/modulation.h"
#include "synthyboy/serum_unmapped.h"
#include "serum_helpers.h"

namespace synthyboy
{
namespace serumimport
{
namespace
{
int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string trimNumber (double v)
{
    char buf[48];
    if (std::fabs (v) >= 1e15) std::snprintf (buf, sizeof buf, "%.6g", v);
    else if (v == std::floor (v) && std::fabs (v) < 1e9) std::snprintf (buf, sizeof buf, "%.0f", v);
    else std::snprintf (buf, sizeof buf, "%.9g", v);
    return buf;
}

} // namespace

int leavesUnder (const cbor::Doc& d, int node)
{
    const cbor::Node& n = d.nodes[static_cast<size_t> (node)];
    switch (n.type)
    {
        case cbor::Type::map:
        {
            int total = 0;
            for (uint32_t k = 0; k < n.count; ++k)
                total += leavesUnder (d, static_cast<int> (d.kids[n.first + 2 * k + 1]));
            return total;
        }
        case cbor::Type::array:
        {
            if (n.floatArray) return static_cast<int> (n.count);
            int total = 0;
            for (uint32_t k = 0; k < n.count; ++k)
                total += leavesUnder (d, static_cast<int> (d.kids[n.first + k]));
            return total;
        }
        default: return 1;
    }
}

std::string jsonEscapeString (const std::string& s)
{
    std::string out = "\"";
    for (const unsigned char c : s)
    {
        switch (c)
        {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf (b, sizeof b, "\\u%04x", c); out += b; }
                else out += static_cast<char> (c);
        }
    }
    out += '"';
    return out;
}

Importer::Importer (const Container& c, const SerumImportOptions& o, SerumImportResult& r, const uint8_t*, size_t)
    : d (c.body), con (c), opt (o), R (r)
{
    used.assign (d.nodes.size(), 0);
    touched.assign (paramCount(), 0);
    setByFile.assign (paramCount(), 0);
    for (int& v : randomLfoOf) v = 0;
    for (int& v : lfoOrigPoints) v = 0;
    for (int& v : lfoPointOffset) v = 0;
    startMs = nowMs();
    leafCount = d.nodes.empty() ? 0 : leavesUnder (d, 0);
    R.report.leaves = leafCount;
}

bool Importer::cancelled()
{
    if (opt.cancel && opt.cancel()) return true;
    if (opt.limits.deadlineMs != 0 && nowMs() - startMs > static_cast<int64_t> (opt.limits.deadlineMs)) { deadlineHit = 1; return true; }
    return false;
}

double Importer::num (int i, double fb) const
{
    if (i < 0) return fb;
    const cbor::Node& n = N (i);
    if (n.type == cbor::Type::boolean) return n.b ? 1.0 : 0.0;
    if (n.type == cbor::Type::integer || n.type == cbor::Type::real) return std::isfinite (n.d) ? n.d : fb;
    return fb;
}

std::string Importer::fmt (double v) const { return trimNumber (v); }

std::string Importer::valueText (int node) const
{
    if (node < 0) return {};
    const cbor::Node& n = N (node);
    switch (n.type)
    {
        case cbor::Type::text: return serumhelpers::cleanText (d.text (static_cast<uint32_t> (node)), 64, true);
        case cbor::Type::boolean: return n.b ? "true" : "false";
        case cbor::Type::integer: case cbor::Type::real: return trimNumber (n.d);
        case cbor::Type::null: return "null";
        case cbor::Type::bytes: return "bytes[" + std::to_string (n.len) + "]";
        case cbor::Type::array: return "array[" + std::to_string (n.count) + "]";
        case cbor::Type::map: return "map[" + std::to_string (n.count) + "]";
    }
    return {};
}

void Importer::consume (int node)
{
    if (node < 0) return;
    const cbor::Node& n = N (node);
    used[static_cast<size_t> (node)] = 1;
    if (n.type == cbor::Type::map)
        for (uint32_t k = 0; k < n.count; ++k)
        {
            used[d.kids[n.first + 2 * k]] = 1;
            consume (static_cast<int> (d.kids[n.first + 2 * k + 1]));
        }
    else if (n.type == cbor::Type::array && ! n.floatArray)
        for (uint32_t k = 0; k < n.count; ++k)
            consume (static_cast<int> (d.kids[n.first + k]));
}

int Importer::unusedLeaves (int node) const
{
    if (node < 0 || used[static_cast<size_t> (node)]) return 0;
    const cbor::Node& n = N (node);
    if (n.type == cbor::Type::map)
    {
        int total = 0;
        for (uint32_t k = 0; k < n.count; ++k)
            total += unusedLeaves (static_cast<int> (d.kids[n.first + 2 * k + 1]));
        return total;
    }
    if (n.type == cbor::Type::array)
    {
        if (n.floatArray) return static_cast<int> (n.count);
        int total = 0;
        for (uint32_t k = 0; k < n.count; ++k)
            total += unusedLeaves (static_cast<int> (d.kids[n.first + k]));
        return total;
    }
    return 1;
}

void Importer::acctRest (int node, ItemKind kind, Reason reason, const std::string& area, const std::string& path, const std::string& key, const std::string& ours, const std::string& detail)
{
    if (node < 0) return;
    const int left = unusedLeaves (node);
    if (left > 0) entry (kind, reason, area, path, valueText (node), key, ours, detail, left);
    consume (node);
}

void Importer::acctRestNamed (int node, ItemKind kind, Reason reason, const std::string& area, const std::string& path, const std::string& detail)
{
    if (node < 0 || used[static_cast<size_t> (node)]) return;
    if (isMap (node))
    {
        forMap (node, [&] (const std::string& nm, int v, int)
        {
            acctRestNamed (v, kind, reason, area, path.empty() ? nm : path + "/" + nm, detail);
        });
        consume (node);
        return;
    }
    const int left = unusedLeaves (node);
    if (left > 0) entry (kind, reason, area, path, valueText (node), "", "", detail, left);
    consume (node);
}

void Importer::noteDefault (int node)
{
    if (node < 0 || used[static_cast<size_t> (node)]) return;
    used[static_cast<size_t> (node)] = 1;
    ++defaultLeaves;
}

bool Importer::isDefaultBlock (int plain) const { return plain >= 0 && N (plain).type == cbor::Type::text && d.isText (static_cast<uint32_t> (plain), "default"); }

void Importer::prepareReportPaths()
{
    // A silent oscillator can still supply a warp or another oscillator's pitch. Leave voice sources
    // unclassified in these patches. Level, mix and routing alone never prove a module is inactive.
    bool voiceSourcesUsed = false;
    for (int i = 0; i < 3; ++i)
    {
        const int module = get (0, ("Oscillator" + std::to_string (i)).c_str());
        const int pitch = get (get (module, "plainParams"), "kParamPitchMode");
        if (pitch >= 0 && str (pitch) != "Semitones") voiceSourcesUsed = true;
        forMap (module, [&] (const std::string&, int block, int)
        {
            for (const char* knob : { "kParamWarpMenu", "kParamWarpMenu2" })
            {
                const int mode = get (get (block, "plainParams"), knob);
                if (mode >= 0 && str (mode) != "kNoWarp") voiceSourcesUsed = true;
            }
        });
    }
    bool lfoLoose[10] = {}, lfoStrict[10] = {};
    for (int k = 0; k < 64; ++k)
    {
        const int slot = get (0, ("ModSlot" + std::to_string (k)).c_str());
        const int source = get (slot, "source");
        const int slotBypass = get (get (slot, "plainParams"), "kParamBypass");
        const bool bypassed = isNumber (slotBypass) && num (slotBypass) == 1.0;
        if (source >= 0)
            for (uint32_t lane = 0; lane < std::min (2u, d.arraySize (static_cast<uint32_t> (source))); ++lane)
            {
                const double id = d.arrayNumber (static_cast<uint32_t> (source), lane);
                if (id == 20 || (id >= 49 && id <= 54)) voiceSourcesUsed = true; // noise, oscillator or filter output
                const int lfoIndex = id >= 6 && id <= 15 ? static_cast<int> (id) - 6 : id >= 39 && id <= 48 ? static_cast<int> (id) - 39 : -1;
                if (lfoIndex >= 0 && d.arrayNumber (static_cast<uint32_t> (source), 0) != 0.0) { lfoLoose[lfoIndex] = true; if (! bypassed) lfoStrict[lfoIndex] = true; }
            }
        const std::string target = str (get (slot, "destModuleParamName"));
        if (target == "kParamEnable" || target == "kParamBypass") switchesModulated = true;
        if (target == "kParamWarpMenu" || target == "kParamWarpMenu2" || target == "kParamPitchMode") voiceSourcesUsed = true;
    }
    for (int i = 0; i < 10; ++i) lfoSourceUsed[i] = switchesModulated ? lfoLoose[i] : lfoStrict[i];
    // The four random LFO slots: with four or fewer random LFOs in the file every one takes a slot in file order (the source instrument keeps drawing for an unused one, and the draws of
    // the oscillators depend on their number); with more, the ones whose output is a source come first, the unused ones fill what is left.
    {
        bool isRandom[10] = {};
        int total = 0;
        for (int i = 0; i < 10; ++i)
        {
            const int type = get (get (get (0, ("LFO" + std::to_string (i)).c_str()), "plainParams"), "kParamType");
            if (isText (type)) { const std::string s = str (type); isRandom[i] = s == "RandomSH" || s == "Lorenz" || s == "Rossler"; }
            total += isRandom[i] ? 1 : 0;
        }
        int next = 0;
        for (int i = 0; i < 10; ++i) randomSlotPlan[i] = 0;
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < 10; ++i)
                if (isRandom[i] && randomSlotPlan[i] == 0 && next < 4 && (total <= 4 || (pass == 0) == lfoSourceUsed[i]))
                    randomSlotPlan[i] = ++next;
        if (total <= 4)
            for (int i = 0, n = 0; i < 10; ++i)
                if (isRandom[i]) randomSlotPlan[i] = ++n;
    }
    // An FX unit with a stored kParamEnable of 0 that nothing modulates is inactive: the key `<unit type><destModuleID>` (the id is 100 * rack + position in the rack, e.g. "FXReverb1" or
    // "FXDistortion204") lets the route mapping of serum_fx.cpp mark a modulation route whose destination is that unit as inactive (the same lookup it does for an
    // Oscillator or a VoiceFilter destination).
    if (! switchesModulated)
    {
        for (int rack = 0; rack < 3; ++rack)
        {
            const int list = get (get (0, ("FXRack" + std::to_string (rack)).c_str()), "FX");
            if (list < 0 || N (list).type != cbor::Type::array || N (list).floatArray) continue;
            for (uint32_t i = 0; i < N (list).count; ++i)
            {
                const int unitId = rack * 100 + static_cast<int> (i);
                const int unit = static_cast<int> (d.kids[N (list).first + i]);
                std::string name;
                int body = -1;
                forMap (unit, [&] (const std::string& nm, int v, int) { if (nm.rfind ("FX", 0) == 0 && isMap (v)) { name = nm; body = v; } });
                const int enable = get (get (body, "plainParams"), "kParamEnable");
                if (body >= 0 && isNumber (enable) && num (enable, 1.0) == 0.0 && name.rfind ("FXSplit", 0) != 0)
                    reportPaths[name + std::to_string (unitId)] = SerumLossImpact::inactive;
            }
        }
    }
    if (switchesModulated || voiceSourcesUsed) return;
    for (const char* kind : { "Oscillator", "VoiceFilter" })
    {
        const bool osc = std::string (kind) == "Oscillator";
        for (int i = 0; i < (osc ? 5 : 2); ++i)
        {
            const std::string path = kind + std::to_string (i);
            const int module = get (0, path.c_str());
            const int pp = get (module, "plainParams"), sw = get (pp, "kParamEnable");
            if (! isMap (module) || (pp >= 0 && ! isMap (pp) && ! isDefaultBlock (pp))) continue;
            if ((sw < 0 && ! (osc && i == 0)) || (isNumber (sw) && num (sw, 1.0) == 0.0))
                reportPaths[path] = SerumLossImpact::inactive;
        }
    }
}

SerumLossImpact Importer::lossImpact (const std::string& path, const std::string& detail) const
{
    for (std::string prefix = path; ! prefix.empty();)
    {
        auto found = reportPaths.find (prefix);
        if (found != reportPaths.end()) return found->second;
        const size_t slash = prefix.rfind ('/');
        if (slash == std::string::npos) break;
        prefix.resize (slash);
    }
    if (detail == "text_truncated") return SerumLossImpact::metadata;
    if (path == "mpeConfig" || detail == "clip_player_not_modelled" || detail == "arpeggiator_not_modelled"
        || detail == "midi_cc_map_not_imported" || detail == "midi_map_parameter_not_decoded" || detail == "midi_map_cc_not_learnable")
        return SerumLossImpact::performance;
    return SerumLossImpact::signal;
}

void Importer::entry (ItemKind kind, Reason reason, const std::string& area, const std::string& path, const std::string& value, const std::string& key, const std::string& ours,
                      const std::string& detail, int count)
{
    SerumImportReport& rep = R.report;
    switch (kind)
    {
        case ItemKind::imported: rep.numImported += count; break;
        case ItemKind::approximated: rep.numApproximated += count; break;
        case ItemKind::dropped: rep.numDropped += count; break;
        case ItemKind::ignored: rep.numIgnored += count; break;
    }
    SerumLossImpact impact = SerumLossImpact::signal;
    if (kind == ItemKind::dropped || kind == ItemKind::approximated)
    {
        impact = lossImpact (path, detail);
        if (impact == SerumLossImpact::signal && (kind == ItemKind::dropped || reason == Reason::enumRemapped || reason == Reason::renderFallback))
            noteUnmapped (unmappedFamilyOf (path), value, detail);   // collector of the unmapped source values (serum_unmapped.h)
        auto& loss = rep.losses[static_cast<size_t> (impact)];
        if (kind == ItemKind::dropped) { ++loss.droppedIssues; loss.droppedLeaves += count; }
        else { ++loss.approximatedIssues; loss.approximatedLeaves += count; }
    }
    if (static_cast<int> (rep.entries.size()) >= opt.limits.maxReportEntries)
    {
        rep.truncated = true;
        return;
    }
    SerumReportEntry e;
    e.kind = kind;
    e.impact = impact;
    e.reason = reason;
    e.area = area;
    e.serumPath = path;
    e.serumValue = value;
    e.ourKey = key;
    e.ourValue = ours;
    e.detail = detail;
    e.count = count;
    rep.entries.push_back (std::move (e));
}

int Importer::indexOf (const std::string& key) const { return findParamIndex (hashKey (key.c_str())); }

std::string Importer::keyOf (const char* pattern, int n)
{
    std::string s = pattern;
    const size_t p = s.find ('#');
    if (p != std::string::npos) s.replace (p, 1, std::to_string (n));
    return s;
}

double Importer::store (const std::string& key, double v, bool* clamped)
{
    const int idx = indexOf (key);
    if (idx < 0) return v;
    const ParamInfo& info = paramTable()[idx];
    const float stored = constrainValue (info, static_cast<float> (v));
    R.values.plain[idx] = stored;
    touched[static_cast<size_t> (idx)] = 1;
    if (clamped)
    {
        const double tol = info.interval > 0 ? 0.5 * info.interval + 1e-6 : 1e-4 * std::max (1.0, std::fabs (v));
        *clamped = std::fabs (static_cast<double> (stored) - v) > tol;
    }
    return stored;
}

bool Importer::applyRuleValue (const Rule& r, int node, int n, const std::string& area, const std::string& path, double* storedOut)
{
    if (r.key[0] == '\0') return false;
    const std::string key = keyOf (r.key, n);
    const int idx = indexOf (key);
    if (idx < 0) return false;
    double ours = 0.0;
    Fid fid = r.fid;
    std::string detail = r.note;
    Reason reason = Reason::exact;
    if (r.conv == Conv::enumName)
    {
        if (! isText (node))
        {
            entry (ItemKind::dropped, Reason::typeMismatch, area, path, valueText (node), key, "", "enum_expected_text");
            consume (node);
            return true;
        }
        const std::string name = str (node);
        const EnumEntry* hit = nullptr;
        for (int k = 0; k < r.en->count; ++k)
            if (name == r.en->entries[k].name) { hit = &r.en->entries[k]; break; }
        if (! hit)
        {
            const bool source = name.find ("_NOISE") != std::string::npos || name.find ("_SUB") != std::string::npos || name.find ("_FILT") != std::string::npos;
            entry (ItemKind::dropped, source ? Reason::noEngineEquivalent : Reason::enumRemapped, area, path, name, key, "", source ? "warp_source_unsupported" : "enum_value_unknown");
            consume (node);
            return true;
        }
        ours = hit->value;
        if (hit->fid == Fid::approx || (hit->fid == Fid::close && fid == Fid::exact)) fid = hit->fid == Fid::approx ? Fid::approx : Fid::close;
        if (hit->fid == Fid::approx) { reason = Reason::enumRemapped; if (detail.empty()) detail = std::string ("nearest_") + r.en->area; }
    }
    else
    {
        if (! isNumber (node))
        {
            entry (ItemKind::dropped, Reason::typeMismatch, area, path, valueText (node), key, "", "number_expected");
            consume (node);
            return true;
        }
        ours = convert (r, num (node), n);
    }
    bool clamped = false;
    const double stored = store (key, ours, &clamped);
    setByFile[static_cast<size_t> (idx)] = 1;
    if (storedOut) *storedOut = stored;
    ItemKind kind = fid == Fid::approx ? ItemKind::approximated : ItemKind::imported;
    if (clamped) { kind = ItemKind::approximated; reason = Reason::clamped; if (detail.empty()) detail = "clamped_to_range"; }
    char text[64];
    valueToText (paramTable()[idx], static_cast<float> (stored), text, sizeof text);
    entry (kind, reason, area, path, valueText (node), key, text, detail);
    consume (node);
    return true;
}

void Importer::applyScope (std::initializer_list<const char*> scopes, int plain, int n, const std::string& area, const std::string& path, std::vector<Unmapped>& unmapped,
                           bool applyDefaults, const std::vector<const char*>& skip)
{
    std::vector<const Rule*> rows;
    for (const char* scope : scopes)
    {
        size_t count = 0;
        const Rule* rules = rulesOf (scope, count);
        for (size_t i = 0; i < count; ++i)
            if (std::strcmp (rules[i].scope, scope) == 0)
                rows.push_back (rules + i);
    }
    if (isMap (plain))
        forMap (plain, [&] (const std::string& name, int value, int keyNode)
        {
            for (const char* s : skip)
                if (name == s) return;
            bool handled = false;
            for (const Rule* r : rows)
                if (name == r->param)
                {
                    // several rows can share one parameter (the compressor writes three bands); the first one marks the leaf, the others store silently
                    if (! handled)
                    {
                        handled = applyRuleValue (*r, value, n, area, path + "/" + name);
                        if (handled) used[static_cast<size_t> (keyNode)] = 1;
                    }
                    else if (r->conv != Conv::enumName && isNumber (value))
                    {
                        const std::string extraKey = keyOf (r->key, n);
                        const int extraIdx = indexOf (extraKey);
                        store (extraKey, convert (*r, num (value), n));
                        if (extraIdx >= 0) setByFile[static_cast<size_t> (extraIdx)] = 1; // prevent applyDefaults from overwriting secondary bands
                    }
                }
            if (! handled)
                unmapped.push_back ({ name, value });
        });
    if (applyDefaults)
        for (const Rule* r : rows)
        {
            if (! std::isfinite (r->serumDefault) || r->key[0] == '\0' || r->conv == Conv::enumName) continue;
            const int idx = indexOf (keyOf (r->key, n));
            if (idx < 0 || setByFile[static_cast<size_t> (idx)]) continue;
            store (keyOf (r->key, n), convert (*r, r->serumDefault, n));
            ++R.report.numDefaulted;
        }
}

void Importer::dropUnmapped (const std::vector<Unmapped>& list, const std::string& area, const std::string& path, const char* detail, Reason code)
{
    for (const Unmapped& u : list)
    {
        if (used[static_cast<size_t> (u.node)]) continue;
        const int leaves = leavesUnder (d, u.node);
        const bool ui = u.name.rfind ("kUIParam", 0) == 0;
        entry (ui ? ItemKind::ignored : ItemKind::dropped, ui ? Reason::exact : code, area, path + "/" + u.name, valueText (u.node), "", "", ui ? "interface_state" : detail, leaves);
        consume (u.node);
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// text and tuning of the preset
// ---------------------------------------------------------------------------------------------------------------------------------------
void Importer::meta()
{
    using namespace serumhelpers;
    json::Doc hdr;
    std::string name, author, description, comment;
    std::vector<std::string> tags;
    if (json::parse (con.headerText.data(), con.headerText.size(), 6, 1u << 20, hdr) == json::Status::ok && ! hdr.nodes.empty())
    {
        const auto text = [&] (const char* key) -> std::string
        {
            const int n = hdr.find (0, key);
            return n >= 0 && hdr.nodes[static_cast<size_t> (n)].type == json::Type::string ? hdr.text (hdr.nodes[static_cast<size_t> (n)].str) : std::string();
        };
        name = text ("presetName");
        author = text ("presetAuthor");
        description = text ("presetDescription");
        comment = text ("presetComment");
        R.report.serumVersion = text ("productVersion");
        const int ver = hdr.find (0, "version");
        if (ver >= 0 && hdr.nodes[static_cast<size_t> (ver)].type == json::Type::number) R.report.fileVersion = static_cast<uint32_t> (hdr.nodes[static_cast<size_t> (ver)].number);
        const int tg = hdr.find (0, "tags");
        if (tg >= 0 && hdr.nodes[static_cast<size_t> (tg)].type == json::Type::array)
            for (int e = hdr.nodes[static_cast<size_t> (tg)].first; e >= 0; e = hdr.nodes[static_cast<size_t> (e)].next)
                if (hdr.nodes[static_cast<size_t> (e)].type == json::Type::string) tags.push_back (cleanText (hdr.text (hdr.nodes[static_cast<size_t> (e)].str), 40, true));
    }
    bool cutName = false, cutAuthor = false, cutDesc = false;
    R.meta.name = cleanText (name, 255, true, &cutName);
    if (R.meta.name.empty() && opt.fallbackName && opt.fallbackName[0]) R.meta.name = cleanText (opt.fallbackName, 255, false);
    if (R.meta.name.empty()) R.meta.name = "Imported";
    R.meta.author = cleanText (author, 255, true, &cutAuthor);
    std::string desc = description;
    if (! comment.empty()) desc += (desc.empty() ? "" : " - ") + comment;
    const std::string cleaned = cleanText (desc, 250, true, &cutDesc);
    R.meta.description = cutDesc ? cleaned + "\xE2\x80\xA6" : cleaned;
    R.meta.license = "Imported, user-supplied; original terms apply";
    R.meta.category = "Lead";
    const std::string src = R.sourceSha256.substr (0, 12);
    std::string tagText = "imported,serum2";
    for (const std::string& t : tags) tagText += "," + t;
    tagText += ",src:" + src;
    if (tagText.size() > 255) tagText = "imported,serum2,src:" + src;
    R.meta.tags = tagText;
    if (cutName || cutAuthor || cutDesc)
        entry (ItemKind::approximated, Reason::truncated, "meta", "header", "", "", "", "text_truncated", 0);
    // the header strings are leaves of the file but not of the value tree (they sit in the JSON header): they are not part of `leaves`
    // the same keys appear again in the body (presetName, presetAuthor, ...): they are consumed in unmappedTopLevel ()
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// the preset
// ---------------------------------------------------------------------------------------------------------------------------------------
void Importer::runPreset()
{
    meta();
    if (! isMap (0)) return;
    prepareReportPaths();
    store ("warp.classic_transfer", 1);
    store ("filter.classic_cutoff_depth", 1);
    store ("matrix.classic_transfer", 1);
    // the performance parameters of the init state are Serum's, not ours: start from our defaults and overwrite what the file (and the Serum defaults) say
    for (int i = 0; i < 3 && ! cancelled(); ++i) oscillator (i);
    noiseOsc();
    subOsc();
    routing();
    for (int i = 0; i < 2 && ! cancelled(); ++i) voiceFilter (i);
    for (int i = 0; i < 4 && ! cancelled(); ++i) envelope (i);
    for (int i = 0; i < 10 && ! cancelled(); ++i) lfo (i);
    for (int i = 0; i < 8; ++i) macro (i);
    global();
    voicePanel (false);
    for (int r = 0; r < 3 && ! cancelled(); ++r) fxRack (r, false);
    modSlots();
    adjustVoiceModSlots();
    curves();
    midiMapSection (get (0, "midiMap"), "midiMap");
    arp();
    clipPlayer();
    exportMidiClips();
    unmappedTopLevel();
}

void Importer::adjustVoiceModSlots()
{
    for (int k = 0; k < 64 && ! cancelled(); ++k)
    {
        const std::string name = "ModSlot" + std::to_string (k);
        const int S = get (0, name.c_str());
        if (S < 0)
            continue;
        const int src = get (S, "source");
        if (src < 0 || N (src).type != cbor::Type::array || N (src).count < 1 || d.arrayNumber (static_cast<uint32_t> (src), 0) == 0.0)
            continue;
        const int typeNode = get (S, "destModuleTypeString"), idNode = get (S, "destModuleID"), paramNode = get (S, "destModuleParamName");
        const std::string destType = isText (typeNode) ? str (typeNode) : "";
        const std::string destParam = isText (paramNode) ? str (paramNode) : "";
        const int destId = idNode >= 0 ? static_cast<int> (num (idNode)) : 0;
        const int pp = get (S, "plainParams");
        const int amountNode = get (pp, "kParamAmount");
        if (amountNode < 0)
            continue;
        char pfxBuf[16];
        std::snprintf (pfxBuf, sizeof pfxBuf, "mod%02d", k + 1);
        const std::string area = "mod" + std::to_string (k + 1), amtKey = std::string (pfxBuf) + ".amount";
        if (destType == "Oscillator" && destId >= 0 && destId <= 2 && destParam == "kParamPitch")
        {
            // The source pitch knob spans -12 .. +12 st and the modulation is summed in that knob domain: a bipolar source moves it +-12 st at 100%,
            // a unipolar one 24 st at 100%. osc#.transpose spans -48 .. +48 st and a bipolar source moves it by half the width, so the depth is x0.25.
            const double st = store (amtKey, std::clamp (num (amountNode) * 0.25, -100.0, 100.0));
            for (auto& e : R.report.entries)
                if (e.area == area && e.ourKey == amtKey)
                    e.ourValue = fmt (st);
        }
        else if (destType == "Global" && destParam == "kParamVoiceAmp")
        {
            // VoiceAmp modulates per-voice linear gain [0, 2]; undo the dB-destination clamp applied by modSlots().
            const double st = store (amtKey, std::clamp (num (amountNode), -100.0, 100.0));
            for (auto& e : R.report.entries)
                if (e.area == area && e.ourKey == amtKey && e.kind == ItemKind::approximated && e.detail == "db_destination_depth_limited")
                {
                    R.report.numApproximated = std::max (0, R.report.numApproximated - e.count);
                    R.report.numImported += e.count;
                    auto& loss = R.report.losses[static_cast<size_t> (e.impact)];
                    loss.approximatedIssues = std::max (0, loss.approximatedIssues - 1);
                    loss.approximatedLeaves = std::max (0, loss.approximatedLeaves - e.count);
                    e.kind = ItemKind::imported;
                    e.reason = Reason::exact;
                    e.ourValue = fmt (st);
                    e.detail.clear();
                    break;
                }
        }
        else if (destType == "NoiseOsc" && destParam == "kParamColor" && R.values.plain[static_cast<size_t> (indexOf ("noise.type"))] >= 0.5)
        {
            // A noise file plays at the rate of its colour dial: the modulation moves the playback rate, not the colour filter. The dial is 384 st per unit
            // below its middle and 96 st per unit above it; noise.pitch spans 96 st at a depth of 1, so the depth follows the side of the stored dial.
            const int pitchIdx = indexOf ("noise.pitch");
            const int colorNode = get (get (get (0, "Oscillator3"), "NoiseOsc3"), "plainParams");
            const double color = num (get (colorNode, "kParamColor"), 0.5);
            const double st = store (amtKey, std::clamp (num (amountNode) * (color < 0.5 ? 4.0 : 1.0), -100.0, 100.0));
            store (std::string (pfxBuf) + ".destination", static_cast<double> (modDestinationChoiceOf (static_cast<size_t> (pitchIdx))));
            for (auto& e : R.report.entries)
                if (e.area == area && e.ourKey == amtKey)
                    e.ourValue = fmt (st);
                else if (e.area == area && e.ourKey == std::string (pfxBuf) + ".destination")
                {
                    e.ourValue = "noise.pitch";
                    e.detail = "noise_sample_color_modulates_playback_rate";
                }
        }
    }
}

// GROUPA2 (WP-02): the CC map of a preset or of a .SerumMIDIMap file. The ids are `module * 1,000,000 + index * 1,000 + parameter`; only the macros are decoded
// ("Macros CC14-21" is the map of the factory presets that carry one), every other id is reported and left out.
std::string legacyMidiParamKey (long long paramId)
{
    // module * 1,000,000 + index * 1,000 + parameter; module 7 is the macro module ("Macros CC14-21": 7000000, 7001000 ... 7007000)
    if (paramId < 0)
        return {};
    const long long module = paramId / 1000000, index = (paramId / 1000) % 1000, parameter = paramId % 1000;
    if (module == 7 && index >= 0 && index < 8 && parameter == 0)
        return "macro." + std::to_string (index + 1);
    return {};
}

bool isLearnableCc (int cc) noexcept
{
    if (cc < 1 || cc > 119)
        return false;
    return cc != 32 && cc != 64 && cc != 6 && cc != 38 && (cc < 96 || cc > 101);
}

void Importer::midiMapSection (int arrayNode, const std::string& path)
{
    if (arrayNode < 0 || N (arrayNode).type != cbor::Type::array || N (arrayNode).floatArray)
        return;
    const cbor::Node& list = N (arrayNode);
    for (uint32_t k = 0; k < list.count; ++k)
    {
        const int e = static_cast<int> (d.kids[list.first + k]);
        if (! isMap (e))
            continue;
        const int ccNode = get (e, "ccNum"), ids = get (e, "paramIDs");
        const int cc = isNumber (ccNode) ? static_cast<int> (num (ccNode)) : -1;
        const int leaves = leavesUnder (d, e);
        std::string key;
        if (ids >= 0 && N (ids).type == cbor::Type::array)
            for (uint32_t j = 0; j < N (ids).count && key.empty(); ++j)
            {
                if (N (ids).floatArray) // an array of numbers is stored compactly
                {
                    key = legacyMidiParamKey (static_cast<long long> (d.arrayNumber (static_cast<uint32_t> (ids), j)));
                    continue;
                }
                const int idNode = static_cast<int> (d.kids[N (ids).first + j]);
                if (isNumber (idNode))
                    key = legacyMidiParamKey (static_cast<long long> (num (idNode)));
            }
        const std::string where = path + "/" + std::to_string (k);
        if (! key.empty() && isLearnableCc (cc))
        {
            R.midiMap.emplace_back (cc, key);
            entry (ItemKind::imported, Reason::exact, "voice", where, "CC " + std::to_string (cc), key, "CC " + std::to_string (cc), "midi_map_entry", leaves);
        }
        else
            entry (ItemKind::dropped, Reason::noEngineEquivalent, "voice", where, "CC " + std::to_string (cc), "", "",
                   key.empty() ? "midi_map_parameter_not_decoded" : "midi_map_cc_not_learnable", leaves);
        consume (e);
    }
    consume (arrayNode); // the shell of the array
    std::sort (R.midiMap.begin(), R.midiMap.end());
    R.midiMap.erase (std::unique (R.midiMap.begin(), R.midiMap.end(), [] (const auto& a, const auto& b) { return a.first == b.first; }), R.midiMap.end());
}

void Importer::macro (int i)
{
    const std::string name = "Macro" + std::to_string (i);
    const int m = get (0, name.c_str());
    const int n = i + 1;
    const std::string area = "macro" + std::to_string (n);
    if (m < 0) return;
    const int nm = get (m, "name");
    if (isText (nm))
    {
        R.macroNames[i] = serumhelpers::cleanText (str (nm), 32, true);
        entry (ItemKind::imported, Reason::exact, area, name + "/name", R.macroNames[i], "", "", "macro_name");
        consume (nm);
    }
    const int pp = get (m, "plainParams");
    std::vector<Unmapped> um;
    if (isDefaultBlock (pp)) noteDefault (pp);
    else applyScope ({ "Macro" }, pp, n, area, name + "/plainParams", um, false);
    dropUnmapped (um, area, name + "/plainParams", "serum_feature_not_modelled");
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// GROUPA2 (WP-07): the voice panel, VoicePanel0 -> voicectl.*
// ---------------------------------------------------------------------------------------------------------------------------------------
void Importer::voicePanel (bool resetAll)
{
    if (resetAll)
    {
        // a style is a complete configuration: what it does not mention is the Serum default, which is ours (all steps zero, 8 steps, scaling 100 %, every target)
        for (size_t i = 0; i < paramCount(); ++i)
            if (std::strncmp (paramTable()[i].key, "voicectl.", 9) == 0)
                store (paramTable()[i].key, paramTable()[i].def);
    }
    const int vp = get (0, "VoicePanel0");
    if (vp < 0) return;
    const int dn = get (vp, "displayName");
    if (dn >= 0)
    {
        entry (ItemKind::ignored, Reason::exact, "voice", "VoicePanel0/displayName", valueText (dn), "", "", "interface_state");
        consume (dn);
    }
    const int pp = get (vp, "plainParams");
    if (pp < 0) return;
    const std::string path = "VoicePanel0/plainParams";
    if (isDefaultBlock (pp)) { noteDefault (pp); return; }
    std::vector<Unmapped> um;
    if (isMap (pp))
        forMap (pp, [&] (const std::string& name, int value, int keyNode)
        {
            std::string key, detail;
            double v = isNumber (value) ? num (value) : 0.0;
            ItemKind kind = ItemKind::imported;
            Reason reason = Reason::exact;
            static const struct { const char* suffix; const char* row; } rows[] = { { "Pan", "pan" }, { "Detune", "detune" }, { "FilterCutoff", "cutoff" }, { "EnvTime", "env" },
                                                                                   { "Mod1", "mod1" }, { "Mod2", "mod2" } };
            if (name == "kParamVoiceCount")
                key = "voicectl.length";
            else if (name.rfind ("kParamVoice", 0) == 0 && name.size() > 12 && name[11] >= '1' && name[11] <= '8')
            {
                for (const auto& r : rows)
                    if (name.compare (12, std::string::npos, r.suffix) == 0)
                        key = std::string ("voicectl.s") + name[11] + "." + r.row;
            }
            else if (name == "kParamGlobalRandomOscPan") key = "voicectl.rand.pan";
            else if (name == "kParamGlobalRandomOscDetune") key = "voicectl.rand.detune";
            else if (name == "kParamGlobalRandomOscDetune10x") { key = "voicectl.rand.detune10x"; v = v >= 0.5 ? 1.0 : 0.0; }
            else if (name == "kParamGlobalRandomFilterCutoff") key = "voicectl.rand.cutoff";
            else if (name == "kParamGlobalRandomEnvTime") key = "voicectl.rand.env";
            else if (name == "kParamGlobalScalingEnvTime") key = "voicectl.scale.env";
            else if (name == "kParamGlobalScalingLfoTime") key = "voicectl.scale.lfo";
            else if (name == "kParamGlobalScalingLfoTimeSnap")
            {
                // the Snap switch of the LFO scaling field is read as "set by rate" (A374, question 72)
                key = "voicectl.scale.lfo_mode";
                v = v >= 0.5 ? 1.0 : 0.0;
                kind = ItemKind::approximated;
                reason = Reason::enumRemapped;
                detail = "lfo_scaling_snap_as_rate_mode";
            }
            else if (name == "kParamOscA") { key = "voicectl.osc.a"; v = v >= 0.5 ? 1.0 : 0.0; }
            else if (name == "kParamOscB") { key = "voicectl.osc.b"; v = v >= 0.5 ? 1.0 : 0.0; }
            else if (name == "kParamOscC") { key = "voicectl.osc.c"; v = v >= 0.5 ? 1.0 : 0.0; }
            else if (name == "kParamOscN") { key = "voicectl.osc.noise"; v = v >= 0.5 ? 1.0 : 0.0; }
            else if (name == "kParamOscS") { key = "voicectl.osc.sub"; v = v >= 0.5 ? 1.0 : 0.0; }
            const int idx = key.empty() ? -1 : indexOf (key);
            if (idx < 0) return;
            used[static_cast<size_t> (keyNode)] = 1;
            if (! isNumber (value))
            {
                entry (ItemKind::dropped, Reason::typeMismatch, "voice", path + "/" + name, valueText (value), key, "", "number_expected");
                consume (value);
                return;
            }
            bool clamped = false;
            const double stored = store (key, v, &clamped);
            setByFile[static_cast<size_t> (idx)] = 1;
            if (clamped) { kind = ItemKind::approximated; reason = Reason::clamped; detail = "clamped_to_range"; }
            char text[64];
            valueToText (paramTable()[idx], static_cast<float> (stored), text, sizeof text);
            entry (kind, reason, "voice", path + "/" + name, valueText (value), key, text, detail);
            consume (value);
        });
    // the names the lambda skipped (it returns before it marks them) are the unknown ones
    forMap (pp, [&] (const std::string& name, int value, int keyNode)
    {
        if (! used[static_cast<size_t> (keyNode)]) um.push_back ({ name, value });
    });
    dropUnmapped (um, "voice", path, "voice_panel_parameter_unknown");
}

void Importer::global()
{
    const int g = get (0, "Global0");
    const int pp = get (g, "plainParams");
    const std::string path = "Global0/plainParams";
    std::vector<Unmapped> um;
    if (isDefaultBlock (pp)) noteDefault (pp);
    {
        // the velocity of a note does not scale the level in Serum (the level is the same at velocity 10 and 127, measured against Serum 2.1.5); a preset that wants it routes the velocity
        // source through its matrix. Polyphony overflow steals immediately rather than fading over 50 ms.
        store ("master.velocity_track", 0);
        store ("master.voice_override", 1);
        applyScope ({ "Global" }, pp, 1, "voice", path, um, true);
        // the specials
        for (const Unmapped& u : um)
        {
            if (used[static_cast<size_t> (u.node)]) continue;
            const std::string p = path + "/" + u.name;
            const double v = num (u.node);
            const auto done = [&] (ItemKind k, Reason r, const std::string& key, const std::string& ours, const std::string& detail)
            {
                entry (k, r, "voice", p, valueText (u.node), key, ours, detail);
                consume (u.node);
            };
            if (u.name == "kParamBendRangeDn")
            {
                bool cl = false;
                const double st = store ("master.bend_down_range", -v, &cl);
                const int dnIdx = indexOf ("master.bend_down_range");
                if (dnIdx >= 0) setByFile[static_cast<size_t> (dnIdx)] = 1;
                done (cl ? ItemKind::approximated : ItemKind::imported, cl ? Reason::clamped : Reason::exact, "master.bend_down_range", fmt (st), "");
            }
            else if (u.name == "kParamMonoToggle")
            {
                if (v >= 0.5) store ("master.polyphony", 1);
                if (v >= 0.5) done (ItemKind::imported, Reason::exact, "master.polyphony", "1", "mono_is_polyphony_one_with_envelope_carry");   // measured on note scripts with return to the held note, legato and retrigger (m-553)
                else done (ItemKind::imported, Reason::exact, "master.polyphony", "", "mono_off");   // the polyphony count of the file's own setting is read elsewhere
            }
            else if (u.name == "kParamLimitSameNotePolyphony")
            {
                store ("master.voice.same_note", v >= 0.5 ? 0 : 1);
                if (v >= 0.5) done (ItemKind::imported, Reason::exact, "master.voice.same_note", "Steal", "same_note_limit_on");
                else done (ItemKind::imported, Reason::exact, "master.voice.same_note", "Stack", "same_note_limit_off");
            }
            else if (u.name == "kParamOversampling")
            {
                // The reference renders every value from 1 on identically (one render for 1, 2, 3 and 4 on h-lead, m-563) and the 4x switch on matches it; 0 aliases (2.19 dB spectrum
                // against the oversampled render) and the native off state does not reproduce that: approximated.
                store ("quality.oversample_4x", v >= 1.0 ? 1 : 0);
                if (v >= 1.0) done (ItemKind::imported, Reason::exact, "quality.oversample_4x", "On", "oversampling_on");
                else done (ItemKind::approximated, Reason::enumRemapped, "quality.oversample_4x", "Off", "oversampling_off_native_does_not_alias_like_the_source");
            }
            else if (u.name == "kParamVoicePriority")
            {
                const std::string s = str (u.node);
                const int idx = s == "Low" ? 3 : s == "High" ? 2 : s == "Last" ? 0 : s == "First" ? 1 : -1;
                if (idx >= 0) { store ("master.voice.steal_priority", idx); done (ItemKind::imported, Reason::exact, "master.voice.steal_priority", s, ""); }
                else done (ItemKind::dropped, Reason::enumRemapped, "", "", "enum_value_unknown");
            }
            else if (u.name == "kParamMasterTuning" || u.name == "kParamVoiceAmp") // normally rules; reached only if the type was not a number
                done (ItemKind::dropped, Reason::typeMismatch, "", "", "number_expected");
            else if (u.name == "kParamModWheel" || u.name == "kParamProgram" || u.name == "kParamMidiOut" || u.name == "kParamNoteLatch" || u.name == "kParamPitchBendAuto"
                     || u.name == "kParamBypass")
                done (ItemKind::ignored, Reason::exact, "", "", "performance_state_not_part_of_a_patch");
            else if (u.name == "kParamS1Compatibility" || u.name == "kParamUseUltraOnRender" || u.name == "kParamSmoothingDisable")
                done (ItemKind::dropped, Reason::noEngineEquivalent, "", "", "serum_mode_not_modelled");
            else if (u.name == "kParamSwing" || u.name == "kParamSwingDiv")
            {
                // The swing shifts the steps of the arpeggiator and of the clip player (and the LFOs that carry the swing flag, imported as lfoN.swing): a patch with neither enabled has
                // nothing the value could move; 50 is no swing.
                const auto enabled = [&] (const char* module, const char* key)
                {
                    const int e = get (get (get (0, module), "plainParams"), key);
                    return isNumber (e) && num (e) >= 0.5;
                };
                if (u.name == "kParamSwing" && num (u.node) == 50.0) done (ItemKind::ignored, Reason::exact, "", "", "swing_is_off");
                else if (! enabled ("Arp0", "kParamEnabled") && ! enabled ("ClipPlayer0", "kParamEnabled"))
                    done (ItemKind::ignored, Reason::exact, "", "", "swing_without_an_arpeggiator_or_clip_player");
                else done (ItemKind::dropped, Reason::noEngineEquivalent, "", "", "global_swing_not_modelled");
            }
            else if (u.name == "kParamPolyCount") {}
        }
    }
    // absent Serum defaults of the voice settings (each bend direction defaults independently so kParamBendRangeDn alone is not clobbered)
    const int bendUpIdx = indexOf ("master.bend_range"), bendDnIdx = indexOf ("master.bend_down_range");
    if (bendUpIdx >= 0 && ! setByFile[static_cast<size_t> (bendUpIdx)]) store ("master.bend_range", 2);
    if (bendDnIdx >= 0 && ! setByFile[static_cast<size_t> (bendDnIdx)]) store ("master.bend_down_range", 2);
    if (bendUpIdx >= 0 && bendDnIdx >= 0)
        store ("master.bend_down_link", R.values.plain[static_cast<size_t> (bendUpIdx)] == R.values.plain[static_cast<size_t> (bendDnIdx)] ? 1 : 0);
    dropUnmapped (um, "voice", path, "serum_feature_not_modelled");
    // MPE and tuning at the top level
    const int mpe = get (0, "mpeEnabled");
    if (mpe >= 0) { store ("master.mpe.on", num (mpe)); entry (ItemKind::imported, Reason::exact, "voice", "mpeEnabled", valueText (mpe), "master.mpe.on", num (mpe) >= 0.5 ? "On" : "Off", ""); consume (mpe); }
    const int pbr = get (0, "mpePitchBendRange");
    if (pbr >= 0)
    {
        bool cl = false;
        const double st = store ("master.mpe.bend_range", num (pbr), &cl);
        entry (cl ? ItemKind::approximated : ItemKind::imported, cl ? Reason::clamped : Reason::exact, "voice", "mpePitchBendRange", valueText (pbr), "master.mpe.bend_range", fmt (st), "");
        consume (pbr);
    }
    // GROUPA1 (WP-09, A350): mpeConfig is the number of the main menu mappings (XYZ -> Macro ..., Y -> Mod Wheel). 0 (all of the 656 presets of the installation) is
    // "no mapping": the keys stay Off. A number we have never seen is not decoded: the mappings stay Off and the value is reported
    const int mpeConfig = get (0, "mpeConfig");
    if (mpeConfig >= 0)
    {
        if (isNumber (mpeConfig) && num (mpeConfig) == 0.0)
        {
            store ("master.mpe.xyz_macro", 0);
            entry (ItemKind::imported, Reason::exact, "voice", "mpeConfig", valueText (mpeConfig), "master.mpe.xyz_macro", "Off", "mpe_config_no_mapping");
        }
        else
            entry (ItemKind::dropped, Reason::noEngineEquivalent, "voice", "mpeConfig", valueText (mpeConfig), "master.mpe.xyz_macro", "Off", "mpe_config_value_not_decoded");
        consume (mpeConfig);
    }
    const int pq = get (0, "PitchQuantizer0");
    if (pq >= 0)
    {
        const int sn = get (pq, "scaleName"), pp2 = get (pq, "plainParams");
        const std::string scaleName = isText (sn) ? str (sn) : std::string();
        static const struct { const char* name; int type; } scales[] = { { "Major", 1 }, { "Minor", 2 }, { "Natural Minor", 2 }, { "Minor (Harmonic)", 3 }, { "Harmonic Minor", 3 },
                                                                          { "Minor (Melodic)", 4 }, { "Melodic Minor", 4 }, { "Dorian", 5 }, { "Phrygian", 6 }, { "Lydian", 7 },
                                                                          { "Mixolydian", 8 }, { "Locrian", 9 }, { "Blues", 12 }, { "Whole Tone", 13 } };
        int type = -1;
        for (const auto& s : scales) if (scaleName == s.name) type = s.type;
        const int sc = get (pp2, "kParamScale"), ky = get (pp2, "kParamKey");
        // Source key 0 disables note conforming. Keys 1 through 12 are C through B.
        const double key = num (ky, -1.0);
        const bool active = key >= 1 && key <= 12 && key == std::floor (key) && sc >= 0;
        store ("master.scale.type", active && type > 0 ? type : 0);
        if (key >= 0 && key <= 12 && key == std::floor (key))
        {
            if (active && type > 0) store ("master.scale.key", key - 1);
            acctRest (ky, ItemKind::imported, Reason::exact, "voice", "PitchQuantizer0/plainParams/kParamKey",
                      active ? "master.scale.key" : "master.scale.type", active ? fmt (key - 1) : "0", "pitch_key_enum");
        }
        if (active && type < 0)
            acctRest (pq, ItemKind::dropped, Reason::noEngineEquivalent, "voice", "PitchQuantizer0", "master.scale.type", "", "unsupported_pitch_scale");
        else
            acctRest (pq, ItemKind::ignored, Reason::exact, "voice", "PitchQuantizer0", "", "", active ? "scale_notes_derived_from_name" : "pitch_quantizer_disabled");
    }
    // the tuning table
    const int tn = get (0, "tuningName"), td = get (0, "tuningData");
    if (td >= 0)
    {
        entry (ItemKind::dropped, Reason::tuningUnsupported, "voice", "tuningData", isText (tn) ? str (tn) : "", "", "", "serum_tuning_table_not_imported", leavesUnder (d, td));
        consume (td);
    }
    if (tn >= 0 && ! used[static_cast<size_t> (tn)])
    {
        entry (ItemKind::dropped, Reason::tuningUnsupported, "voice", "tuningName", valueText (tn), "", "", "serum_tuning_table_not_imported");
        consume (tn);
    }
}

void Importer::unmappedTopLevel()
{
    // the strings of the preset header that the value tree repeats
    static const char* const metaKeys[] = { "presetName", "presetAuthor", "presetDescription", "presetComment", "tags", "fileType", "product", "productVersion", "url", "vendor", "version" };
    forMap (0, [&] (const std::string& name, int value, int keyNode)
    {
        if (used[static_cast<size_t> (value)]) { used[static_cast<size_t> (keyNode)] = 1; return; }
        for (const char* k : metaKeys)
            if (name == k)
            {
                entry (ItemKind::imported, Reason::exact, "meta", name, valueText (value), "", "", "preset_meta", leavesUnder (d, value));
                consume (value);
                return;
            }
        if (name == "lockOversampling" || name == "lockTuning" || name == "SerumGUI" || name == "ClipPlayer" || name == "Osc" || name == "WTOsc" || name == "SpectralOsc"
            || name == "GranularOsc" || name == "MultiSampleOsc" || name == "Filter" || name == "arpBankDisplayName" || name == "clipBankDisplayName")
        {
            entry (ItemKind::ignored, Reason::exact, "ui", name, "", "", "", "interface_state", leavesUnder (d, value));
            consume (value);
        }
    });
}

} // namespace serumimport
} // namespace synthyboy
