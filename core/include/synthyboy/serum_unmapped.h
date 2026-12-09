// SynthyBoy - core: collector of the source values the Serum 2 importer drops or replaces (read by the command line tool, `--report-unmapped`).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// `noteUnmapped (family, value)` is called from the one place every importer report entry passes (Importer::entry) for a dropped value or a value replaced by the nearest
// one, on the active signal path. A family is `<module type>.<parameter>` (digits of the module name removed, e.g. `WTOsc.kParamWarpMenu`, `ModSlot.source`). The pairs are
// only collected: they never influence an import. Bounded, thread safe.
#pragma once

#include <cstddef>
#include <map>
#include <mutex>
#include <string>
#include <utility>

namespace synthyboy
{
namespace unmappedDetail
{
struct Store
{
    std::mutex lock;
    std::map<std::pair<std::string, std::string>, std::pair<int, std::string>> pairs; // count and the first detail text seen
};

inline Store& store()
{
    static Store s;
    return s;
}

inline std::string withoutDigits (const std::string& s)
{
    std::string out;
    for (const char c : s)
        if (c < '0' || c > '9') out += c;
    return out;
}
} // namespace unmappedDetail

/** Family name of a source path such as `Oscillator0/WTOsc0/plainParams/kParamWarpMenu` -> `WTOsc.kParamWarpMenu`. */
inline std::string unmappedFamilyOf (const std::string& path)
{
    std::string param = path, container;
    const size_t last = path.rfind ('/');
    if (last != std::string::npos)
    {
        param = path.substr (last + 1);
        std::string rest = path.substr (0, last);
        if (rest.size() >= 11 && rest.compare (rest.size() - 11, 11, "plainParams") == 0)
        {
            rest.resize (rest.size() > 11 ? rest.size() - 12 : 0);
        }
        const size_t prev = rest.rfind ('/');
        container = prev == std::string::npos ? rest : rest.substr (prev + 1);
    }
    if (param.find_first_not_of ("0123456789") == std::string::npos) // an array index names the element, not a parameter
        return container.empty() ? param : unmappedDetail::withoutDigits (container);
    return container.empty() ? unmappedDetail::withoutDigits (param) : unmappedDetail::withoutDigits (container) + "." + param;
}

inline void noteUnmapped (const std::string& family, const std::string& value, const std::string& detail = std::string())
{
    unmappedDetail::Store& s = unmappedDetail::store();
    const std::lock_guard<std::mutex> g (s.lock);
    const auto key = std::make_pair (family, value);
    const auto it = s.pairs.find (key);
    if (it != s.pairs.end()) ++it->second.first;
    else if (s.pairs.size() < 4096) s.pairs.emplace (key, std::make_pair (1, detail));
}

/** The collected pairs as JSON: {"unmapped":[{"family":..,"value":..,"count":n,"detail":..},...]}. */
inline std::string unmappedJson()
{
    const auto quote = [] (const std::string& in)
    {
        std::string out = "\"";
        for (const unsigned char c : in)
        {
            if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char> (c); }
            else if (c < 0x20) out += ' ';
            else out += static_cast<char> (c);
        }
        return out + "\"";
    };
    unmappedDetail::Store& s = unmappedDetail::store();
    const std::lock_guard<std::mutex> g (s.lock);
    std::string out = "{\"unmapped\":[";
    bool first = true;
    for (const auto& kv : s.pairs)
    {
        out += std::string (first ? "" : ",") + "{\"family\":" + quote (kv.first.first) + ",\"value\":" + quote (kv.first.second) + ",\"count\":" + std::to_string (kv.second.first) + ",\"detail\":" + quote (kv.second.second) + "}";
        first = false;
    }
    return out + "]}\n";
}
} // namespace synthyboy
