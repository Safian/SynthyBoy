// SynthyBoy - optional MPC OS 3.11+ Lua host bridge client (mpc-host-bridge/SynthyBoyHostBridge/).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "safe_file.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#if defined(__linux__) || defined(__APPLE__)
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace synthyboy_mpc {

namespace hostbridge {

struct LiveState
{
    std::atomic<int64_t> lastHeartbeatMs { 0 };
    std::atomic<int> modeKind { 0 };   // 0 = unknown, 1 = Track Edit, 2 = other
    std::atomic<int> popupKind { 0 };  // 0 = none, 1 = Q-Links, 2 = other
    std::atomic<bool> os311 { false };
};

inline LiveState& liveState() noexcept
{
    static LiveState s;
    return s;
}

inline int64_t steadyNowMs() noexcept
{
    return std::chrono::duration_cast<std::chrono::milliseconds> (
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace hostbridge

} // namespace synthyboy_mpc

#if defined(__GNUC__) || defined(__clang__)
#define SYNTHYBOY_BRIDGE_EXPORT __attribute__((visibility("default"), used))
#else
#define SYNTHYBOY_BRIDGE_EXPORT
#endif

extern "C" {

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_heartbeat (void*) noexcept
{
    synthyboy_mpc::hostbridge::liveState().lastHeartbeatMs.store (
        synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_os_311 (void*) noexcept
{
    auto& s = synthyboy_mpc::hostbridge::liveState();
    s.os311.store (true, std::memory_order_relaxed);
    s.lastHeartbeatMs.store (synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_mode_track_edit (void*) noexcept
{
    auto& s = synthyboy_mpc::hostbridge::liveState();
    s.modeKind.store (1, std::memory_order_relaxed);
    s.lastHeartbeatMs.store (synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_mode_other (void*) noexcept
{
    auto& s = synthyboy_mpc::hostbridge::liveState();
    s.modeKind.store (2, std::memory_order_relaxed);
    s.lastHeartbeatMs.store (synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_popup_none (void*) noexcept
{
    auto& s = synthyboy_mpc::hostbridge::liveState();
    s.popupKind.store (0, std::memory_order_relaxed);
    s.lastHeartbeatMs.store (synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_popup_qlinks (void*) noexcept
{
    auto& s = synthyboy_mpc::hostbridge::liveState();
    s.popupKind.store (1, std::memory_order_relaxed);
    s.lastHeartbeatMs.store (synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

SYNTHYBOY_BRIDGE_EXPORT inline int sb_bridge_popup_other (void*) noexcept
{
    auto& s = synthyboy_mpc::hostbridge::liveState();
    s.popupKind.store (2, std::memory_order_relaxed);
    s.lastHeartbeatMs.store (synthyboy_mpc::hostbridge::steadyNowMs(), std::memory_order_release);
    return 0;
}

} // extern "C"

namespace synthyboy_mpc {

struct HostBridgeState
{
    bool live = false;
    int proto = 0;
    uint64_t seq = 0;
    unsigned project = 1;
    int trackIndex = -1;
    int presetIndex = -1;
    double bpm = 0.0;
    std::string version;
    std::string mode;
    std::string popup;
    std::string trackType;
    std::string presetName;
};

class IHostBridge
{
public:
    virtual ~IHostBridge() = default;
    virtual void pollState (double nowMs) = 0;
    virtual bool live() const noexcept = 0;
    virtual HostBridgeState state() const = 0;
    virtual bool closePopup (int tapX, int tapY) = 0;
    virtual bool showToast (const std::string& primary, const std::string& secondary = {}) = 0;
    virtual bool requestMode (const std::string& modeName) = 0;
    virtual bool pressFKey (int key1To6) = 0;
};

inline std::string hostBridgeEscapeLua (const std::string& s)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve (s.size() + 8);
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20 || c == 0x7f)
                {
                    out += "\\x";
                    out += kHex[(c >> 4) & 0x0f];
                    out += kHex[c & 0x0f];
                }
                else
                {
                    out += static_cast<char> (c);
                }
                break;
        }
    }
    return out;
}

// Escapes quotes, backslashes and all whitespace / control bytes so that zero raw
// whitespace survives in command files read by MPC 3.11's mpc.filesystem.Read().
inline std::string hostBridgeEscapeJson (const std::string& s)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve (s.size() + 8);
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            default:
                if (c <= 0x20 || c == 0x7f)
                {
                    out += "\\u00";
                    out += kHex[(c >> 4) & 0x0f];
                    out += kHex[c & 0x0f];
                }
                else
                {
                    out += static_cast<char> (c);
                }
                break;
        }
    }
    return out;
}

namespace host_bridge_detail {

inline void appendUtf8 (std::string& out, uint32_t cp)
{
    if (cp <= 0x7f)
    {
        out += static_cast<char> (cp);
    }
    else if (cp <= 0x7ff)
    {
        out += static_cast<char> (0xc0 | (cp >> 6));
        out += static_cast<char> (0x80 | (cp & 0x3f));
    }
    else if (cp <= 0xffff)
    {
        out += static_cast<char> (0xe0 | (cp >> 12));
        out += static_cast<char> (0x80 | ((cp >> 6) & 0x3f));
        out += static_cast<char> (0x80 | (cp & 0x3f));
    }
    else if (cp <= 0x10ffff)
    {
        out += static_cast<char> (0xf0 | (cp >> 18));
        out += static_cast<char> (0x80 | ((cp >> 12) & 0x3f));
        out += static_cast<char> (0x80 | ((cp >> 6) & 0x3f));
        out += static_cast<char> (0x80 | (cp & 0x3f));
    }
}

inline int hexDigit (char c) noexcept
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline bool parseHex4 (const std::string& s, size_t pos, uint32_t& out) noexcept
{
    if (pos + 4 > s.size()) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < 4; ++i)
    {
        const int d = hexDigit (s[pos + i]);
        if (d < 0) return false;
        v = (v << 4) | static_cast<uint32_t> (d);
    }
    out = v;
    return true;
}

inline void skipWs (const std::string& s, size_t& i) noexcept
{
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
        ++i;
}

inline bool parseString (const std::string& s, size_t& i, std::string& out)
{
    out.clear();
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    while (i < s.size())
    {
        const char c = s[i++];
        if (c == '"') return true;
        if (c == '\\')
        {
            if (i >= s.size()) return false;
            const char e = s[i++];
            switch (e)
            {
                case '"':  out += '"'; break;
                case '\\': out += '\\'; break;
                case '/':  out += '/'; break;
                case 'b':  out += '\b'; break;
                case 'f':  out += '\f'; break;
                case 'n':  out += '\n'; break;
                case 'r':  out += '\r'; break;
                case 't':  out += '\t'; break;
                case 'u':
                {
                    uint32_t cp = 0;
                    if (! parseHex4 (s, i, cp)) return false;
                    i += 4;
                    if (cp >= 0xd800 && cp <= 0xdbff && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u')
                    {
                        uint32_t low = 0;
                        if (parseHex4 (s, i + 2, low) && low >= 0xdc00 && low <= 0xdfff)
                        {
                            i += 6;
                            cp = 0x10000 + (((cp - 0xd800) << 10) | (low - 0xdc00));
                        }
                        else
                        {
                            cp = 0xfffd;
                        }
                    }
                    else if (cp >= 0xdc00 && cp <= 0xdfff)
                    {
                        cp = 0xfffd;
                    }
                    appendUtf8 (out, cp);
                    break;
                }
                default: return false;
            }
        }
        else if (static_cast<unsigned char> (c) < 0x20)
        {
            return false;
        }
        else
        {
            out += c;
        }
    }
    return false;
}

inline bool skipValue (const std::string& s, size_t& i)
{
    skipWs (s, i);
    if (i >= s.size()) return false;
    const char c = s[i];
    if (c == '"')
    {
        std::string ignored;
        return parseString (s, i, ignored);
    }
    if (c == '{')
    {
        ++i;
        skipWs (s, i);
        if (i < s.size() && s[i] == '}') { ++i; return true; }
        while (i < s.size())
        {
            std::string k;
            skipWs (s, i);
            if (! parseString (s, i, k)) return false;
            skipWs (s, i);
            if (i >= s.size() || s[i] != ':') return false;
            ++i;
            if (! skipValue (s, i)) return false;
            skipWs (s, i);
            if (i >= s.size()) return false;
            if (s[i] == '}') { ++i; return true; }
            if (s[i] != ',') return false;
            ++i;
        }
        return false;
    }
    if (c == '[')
    {
        ++i;
        skipWs (s, i);
        if (i < s.size() && s[i] == ']') { ++i; return true; }
        while (i < s.size())
        {
            if (! skipValue (s, i)) return false;
            skipWs (s, i);
            if (i >= s.size()) return false;
            if (s[i] == ']') { ++i; return true; }
            if (s[i] != ',') return false;
            ++i;
        }
        return false;
    }
    if (s.compare (i, 4, "true") == 0) { i += 4; return true; }
    if (s.compare (i, 5, "false") == 0) { i += 5; return true; }
    if (s.compare (i, 4, "null") == 0) { i += 4; return true; }
    const size_t start = i;
    if (s[i] == '-') ++i;
    bool digits = false;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; digits = true; }
    if (! digits) return false;
    if (i < s.size() && s[i] == '.')
    {
        ++i;
        bool frac = false;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; frac = true; }
        if (! frac) return false;
    }
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
    {
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
        bool exp = false;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; exp = true; }
        if (! exp) return false;
    }
    return i > start;
}

template <class Fn>
inline bool parseObject (const std::string& s, Fn&& onField)
{
    size_t i = 0;
    skipWs (s, i);
    if (i >= s.size() || s[i] != '{') return false;
    ++i;
    skipWs (s, i);
    if (i < s.size() && s[i] == '}') { ++i; skipWs (s, i); return i == s.size(); }
    while (i < s.size())
    {
        skipWs (s, i);
        std::string key;
        if (! parseString (s, i, key)) return false;
        skipWs (s, i);
        if (i >= s.size() || s[i] != ':') return false;
        ++i;
        skipWs (s, i);
        if (i >= s.size()) return false;
        const size_t valStart = i;
        if (s[i] == '"')
        {
            std::string val;
            if (! parseString (s, i, val)) return false;
            onField (key, val, s.substr (valStart, i - valStart), true, false, false);
        }
        else if (s.compare (i, 4, "true") == 0)
        {
            i += 4;
            onField (key, std::string ("true"), std::string ("true"), false, true, true);
        }
        else if (s.compare (i, 5, "false") == 0)
        {
            i += 5;
            onField (key, std::string ("false"), std::string ("false"), false, true, false);
        }
        else
        {
            if (! skipValue (s, i)) return false;
            const std::string raw = s.substr (valStart, i - valStart);
            onField (key, raw, raw, false, false, false);
        }
        skipWs (s, i);
        if (i >= s.size()) return false;
        if (s[i] == '}')
        {
            ++i;
            skipWs (s, i);
            return i == s.size();
        }
        if (s[i] != ',') return false;
        ++i;
    }
    return false;
}

inline bool parseDouble (const std::string& raw, double& out)
{
    std::istringstream in (raw);
    in.imbue (std::locale::classic());
    double v = 0.0;
    if (! (in >> v) || ! std::isfinite (v)) return false;
    char extra = 0;
    if (in >> extra) return false;
    out = v;
    return true;
}

inline bool parseUint64 (const std::string& raw, uint64_t& out)
{
    if (raw.empty() || raw[0] == '-') return false;
    uint64_t v = 0;
    for (char c : raw)
    {
        if (c < '0' || c > '9') return false;
        const uint64_t d = static_cast<uint64_t> (c - '0');
        if (v > (UINT64_MAX - d) / 10) return false;
        v = v * 10 + d;
    }
    out = v;
    return true;
}

inline bool parseInt (const std::string& raw, int& out)
{
    double d = 0.0;
    if (! parseDouble (raw, d) || d < -2147483648.0 || d > 2147483647.0 || std::floor (d) != d)
        return false;
    out = static_cast<int> (d);
    return true;
}

} // namespace host_bridge_detail

inline bool hostBridgeParseState (const std::string& json, HostBridgeState& out)
{
    HostBridgeState parsed;
    bool hasEnd = false;
    const bool ok = host_bridge_detail::parseObject (json, [&] (const std::string& key, const std::string& val,
                                                                 const std::string& raw, bool isStr, bool isBool, bool)
    {
        if (isBool) return;
        if (key == "end" && ! isStr)
        {
            int e = 0;
            if (host_bridge_detail::parseInt (raw, e) && e == 1) hasEnd = true;
        }
        else if (key == "proto" && ! isStr)
            host_bridge_detail::parseInt (raw, parsed.proto);
        else if (key == "seq" && ! isStr)
            host_bridge_detail::parseUint64 (raw, parsed.seq);
        else if (key == "project" && ! isStr)
        {
            uint64_t p = 1;
            if (host_bridge_detail::parseUint64 (raw, p) && p <= 0xffffffffULL)
                parsed.project = static_cast<unsigned> (p);
        }
        else if (key == "trackIdx" && ! isStr)
            host_bridge_detail::parseInt (raw, parsed.trackIndex);
        else if (key == "presetIdx" && ! isStr)
            host_bridge_detail::parseInt (raw, parsed.presetIndex);
        else if (key == "bpm" && ! isStr)
            host_bridge_detail::parseDouble (raw, parsed.bpm);
        else if (key == "ver" && isStr)
            parsed.version = val;
        else if (key == "mode" && isStr)
            parsed.mode = val;
        else if (key == "popup" && isStr)
            parsed.popup = val;
        else if (key == "trackType" && isStr)
            parsed.trackType = val;
        else if (key == "presetName" && isStr)
            parsed.presetName = val;
    });
    if (! ok || ! hasEnd || parsed.proto != 1)
        return false;
    parsed.live = true;
    out = std::move (parsed);
    return true;
}

inline bool hostBridgeParseReply (const std::string& json, uint64_t expectedSeq, bool& okOut, std::string& textOut)
{
    bool hasEnd = false;
    bool hasSeq = false;
    bool hasOk = false;
    uint64_t seq = 0;
    bool replyOk = false;
    std::string text;
    const bool parsed = host_bridge_detail::parseObject (json, [&] (const std::string& key, const std::string& val,
                                                                    const std::string& raw, bool isStr, bool isBool, bool boolVal)
    {
        if (key == "end" && ! isStr && ! isBool)
        {
            int e = 0;
            if (host_bridge_detail::parseInt (raw, e) && e == 1) hasEnd = true;
        }
        else if (key == "seq" && ! isStr && ! isBool)
        {
            hasSeq = host_bridge_detail::parseUint64 (raw, seq);
        }
        else if (key == "ok" && isBool)
        {
            hasOk = true;
            replyOk = boolVal;
        }
        else if (key == "text" && isStr)
        {
            text = val;
        }
    });
    if (! parsed || ! hasEnd || ! hasSeq || ! hasOk || seq != expectedSeq)
        return false;
    okOut = replyOk;
    textOut = std::move (text);
    return true;
}

class FileHostBridge final : public IHostBridge
{
public:
    explicit FileHostBridge (std::string statePath = "/tmp/synthyboy-host-state.json",
                             std::string cmdPath = "/tmp/synthyboy-host-cmd.json",
                             std::string replyPath = "/tmp/synthyboy-host-reply.json",
                             std::string luaCmdPath = {})
        : statePath_ (std::move (statePath)), cmdPath_ (std::move (cmdPath)), replyPath_ (std::move (replyPath)),
          luaCmdPath_ (luaCmdPath.empty() && cmdPath_ == "/tmp/synthyboy-host-cmd.json"
                       ? std::string ("/tmp/synthyboy-host-cmd.lua")
                       : std::move (luaCmdPath)),
          soPath_ (discoverSoPath())
    {}

    static FileHostBridge& instance()
    {
        static FileHostBridge* b = new FileHostBridge();
        return *b;
    }

    void pollState (double /*nowMs*/) override
    {
        ensureInitFile();
        {
            auto& ls = hostbridge::liveState();
            const int64_t lastHb = ls.lastHeartbeatMs.load (std::memory_order_acquire);
            if (lastHb > 0 && (hostbridge::steadyNowMs() - lastHb) <= 2500)
            {
                const int mk = ls.modeKind.load (std::memory_order_relaxed);
                const int pk = ls.popupKind.load (std::memory_order_relaxed);
                const bool is311 = ls.os311.load (std::memory_order_relaxed);
                HostBridgeState next;
                next.live = true;
                next.proto = 1;
                next.mode = (mk == 1) ? "Track Edit" : (mk == 2 ? "Other" : "");
                next.popup = (pk == 1) ? "Q-Links" : (pk == 2 ? "Other" : "");
                next.version = is311 ? "3.11" : "";
                std::lock_guard<std::mutex> g (mu_);
                state_ = std::move (next);
                live_.store (true, std::memory_order_release);
                return;
            }
        }
#if defined(__linux__) || defined(__APPLE__)
        struct stat st {};
        if (::stat (statePath_.c_str(), &st) != 0 || ! S_ISREG (st.st_mode) || st.st_size <= 0 || st.st_size > 65536)
        {
            std::lock_guard<std::mutex> g (mu_);
            live_.store (false, std::memory_order_release);
            state_.live = false;
            haveSig_ = false;
            return;
        }
        const std::time_t nowSec = std::time (nullptr);
        if (nowSec > st.st_mtime && (nowSec - st.st_mtime) > 6)
        {
            std::lock_guard<std::mutex> g (mu_);
            live_.store (false, std::memory_order_release);
            state_.live = false;
            haveSig_ = false;
            return;
        }
        const auto mtimeSec = static_cast<int64_t> (st.st_mtime);
#if defined(__APPLE__)
        const auto mtimeNsec = static_cast<int64_t> (st.st_mtimespec.tv_nsec);
#else
        const auto mtimeNsec = static_cast<int64_t> (st.st_mtim.tv_nsec);
#endif
        const auto size = static_cast<int64_t> (st.st_size);
        const auto ino = static_cast<uint64_t> (st.st_ino);
        {
            std::lock_guard<std::mutex> g (mu_);
            if (haveSig_ && live_.load (std::memory_order_relaxed)
                && lastMtimeSec_ == mtimeSec && lastMtimeNsec_ == mtimeNsec && lastSize_ == size && lastIno_ == ino)
                return;
        }
        std::string contents;
        if (! readFile (statePath_, contents, 65536))
            return;
        HostBridgeState parsed;
        if (! hostBridgeParseState (contents, parsed))
            return;   // Torn mid-write read: retain last good state until next poll.
        std::lock_guard<std::mutex> g (mu_);
        state_ = std::move (parsed);
        lastMtimeSec_ = mtimeSec;
        lastMtimeNsec_ = mtimeNsec;
        lastSize_ = size;
        lastIno_ = ino;
        haveSig_ = true;
        live_.store (true, std::memory_order_release);
#endif
    }

    bool live() const noexcept override { return live_.load (std::memory_order_acquire); }

    HostBridgeState state() const override
    {
        std::lock_guard<std::mutex> g (mu_);
        return state_;
    }

    bool closePopup (int tapX, int tapY) override
    {
        if (! live()) return false;
        std::ostringstream body;
        body.imbue (std::locale::classic());
        body << "\"op\":\"close_popup\",\"x\":" << tapX << ",\"y\":" << tapY;
        uint64_t seq = 0;
        return sendCommand (body.str(), false, seq, "close_popup", {}, 0, tapX, tapY, {}, {});
    }

    bool showToast (const std::string& primary, const std::string& secondary = {}) override
    {
        if (! live()) return false;
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> g (mu_);
            if (haveToast_ && primary == lastToastPrimary_ && secondary == lastToastSecondary_
                && (now - lastToastAt_) < std::chrono::milliseconds (1500))
                return true;
            lastToastPrimary_ = primary;
            lastToastSecondary_ = secondary;
            lastToastAt_ = now;
            haveToast_ = true;
        }
        std::ostringstream body;
        body << "\"op\":\"toast\",\"p\":\"" << hostBridgeEscapeJson (primary) << "\"";
        if (! secondary.empty())
            body << ",\"s\":\"" << hostBridgeEscapeJson (secondary) << "\"";
        const std::string toastText = secondary.empty() ? primary : (primary + ": " + secondary);
        uint64_t seq = 0;
        return sendCommand (body.str(), false, seq, "toast", toastText, 1500, 0, 0, {}, {});
    }

    bool requestMode (const std::string& modeName) override
    {
        if (! live() || modeName.empty()) return false;
        uint64_t seq = 0;
        return sendCommand ("\"op\":\"mode\",\"name\":\"" + hostBridgeEscapeJson (modeName) + "\"", false, seq,
                            "mode", {}, 0, 0, 0, {}, modeName);
    }

    bool pressFKey (int key1To6) override
    {
        if (! live() || key1To6 < 1 || key1To6 > 6) return false;
        uint64_t seq = 0;
        return sendCommand ("\"op\":\"fkey\",\"n\":" + std::to_string (key1To6), false, seq,
                            "fkey", {}, 0, key1To6, 0, {}, {});
    }

    bool tuiTap (int tapX, int tapY)
    {
        if (! live()) return false;
        std::ostringstream body;
        body.imbue (std::locale::classic());
        body << "\"op\":\"tui_tap\",\"x\":" << tapX << ",\"y\":" << tapY;
        uint64_t seq = 0;
        return sendCommand (body.str(), false, seq, "tui_tap", {}, 0, tapX, tapY, {}, {});
    }

    bool setSetting (const std::string& key, const std::string& val)
    {
        if (! live() || key.empty()) return false;
        uint64_t seq = 0;
        return sendCommand ("\"op\":\"set_setting\",\"key\":\"" + hostBridgeEscapeJson (key)
                            + "\",\"val\":\"" + hostBridgeEscapeJson (val) + "\"",
                            false, seq, "set_setting", {}, 0, 0, 0, key, val);
    }

    std::string externalModRpc (const std::string& cmd, bool /*list*/)
    {
        pollState (0.0);
        if (! live()) return {};
        std::string body;
        std::istringstream in (cmd);
        in.imbue (std::locale::classic());
        std::string verb;
        if (! (in >> verb)) return {};
        if (verb == "hello")
        {
            body = "\"op\":\"ext_hello\"";
        }
        else if (verb == "tracks")
        {
            body = "\"op\":\"ext_tracks\"";
        }
        else if (verb == "params")
        {
            body = "\"op\":\"ext_params\"";
        }
        else if (verb == "get")
        {
            int track = 0, param = -1;
            std::string target;
            if (! (in >> track >> target >> param) || target != "prog") return {};
            body = "\"op\":\"ext_get\",\"track\":" + std::to_string (track) + ",\"param\":" + std::to_string (param);
        }
        else if (verb == "set")
        {
            int track = 0, param = -1;
            double value = 0.0;
            std::string target;
            if (! (in >> track >> target >> param >> value) || target != "prog" || ! std::isfinite (value)) return {};
            std::ostringstream out;
            out.imbue (std::locale::classic());
            out << "\"op\":\"ext_set\",\"track\":" << track << ",\"param\":" << param << ",\"value\":" << value;
            body = out.str();
        }
        else
        {
            return {};
        }

        std::lock_guard<std::mutex> rpcLock (rpcMu_);
        std::remove (replyPath_.c_str());
        uint64_t seq = 0;
        if (! sendCommand (body, true, seq))
            return {};
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (400);
        while (std::chrono::steady_clock::now() < deadline)
        {
            std::string contents;
            if (readFile (replyPath_, contents, 262144))
            {
                bool ok = false;
                std::string text;
                if (hostBridgeParseReply (contents, seq, ok, text))
                {
                    std::remove (replyPath_.c_str());
                    return ok || ! text.empty() ? text : std::string {};
                }
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        return {};
    }

private:
    static std::string discoverSoPath()
    {
#if defined(__linux__)
        Dl_info info {};
        if (dladdr (reinterpret_cast<const void*> (&sb_bridge_heartbeat), &info) != 0 && info.dli_fname)
            return std::string (info.dli_fname);
#endif
        return {};
    }

    void ensureInitFile()
    {
        if (luaCmdPath_.empty()) return;
        if (initWritten_.load (std::memory_order_acquire)) return;
        std::lock_guard<std::mutex> g (cmdMu_);
        if (initWritten_.load (std::memory_order_relaxed)) return;
        writeLuaCommandLocked (0, "init", {}, 0, 0, 0, {}, {});
        initWritten_.store (true, std::memory_order_release);
    }

    bool writeLuaCommandLocked (uint64_t seq, const std::string& cmd, const std::string& text, int ttl,
                                int x, int y, const std::string& key, const std::string& val)
    {
        if (luaCmdPath_.empty()) return true;
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out << "return {so=\"" << hostBridgeEscapeLua (soPath_) << "\""
            << ",seq=" << seq
            << ",cmd=\"" << hostBridgeEscapeLua (cmd) << "\""
            << ",text=\"" << hostBridgeEscapeLua (text) << "\""
            << ",ttl=" << ttl
            << ",x=" << x
            << ",y=" << y
            << ",key=\"" << hostBridgeEscapeLua (key) << "\""
            << ",val=\"" << hostBridgeEscapeLua (val) << "\"}\n";
        const std::string s = out.str();
        return safefile::writeReplacing (luaCmdPath_.c_str(), s.data(), s.size());
    }

    bool sendCommand (const std::string& bodyNoBraces, bool wantReply, uint64_t& outSeq,
                      const std::string& luaCmd = {}, const std::string& text = {}, int ttl = 0,
                      int x = 0, int y = 0, const std::string& key = {}, const std::string& val = {})
    {
        std::lock_guard<std::mutex> g (cmdMu_);
        const uint64_t seq = ++seq_;
        outSeq = seq;
        const std::string payload = "{\"seq\":" + std::to_string (seq) + "," + bodyNoBraces
            + ",\"reply\":" + (wantReply ? "true" : "false") + "}";
        const bool okJson = safefile::writeReplacing (cmdPath_.c_str(), payload.data(), payload.size());
        const bool okLua = luaCmd.empty() ? true : writeLuaCommandLocked (seq, luaCmd, text, ttl, x, y, key, val);
        initWritten_.store (true, std::memory_order_release);
        return okJson && okLua;
    }

    static bool readFile (const std::string& path, std::string& out, size_t maxBytes)
    {
        std::ifstream in (path, std::ios::binary);
        if (! in.is_open()) return false;
        out.clear();
        char buf[4096];
        while (in && out.size() < maxBytes)
        {
            in.read (buf, static_cast<std::streamsize> (std::min (sizeof buf, maxBytes - out.size())));
            const std::streamsize n = in.gcount();
            if (n > 0) out.append (buf, static_cast<size_t> (n));
        }
        return ! out.empty() && out.size() < maxBytes;
    }

    std::string statePath_;
    std::string cmdPath_;
    std::string replyPath_;
    std::string luaCmdPath_;
    std::string soPath_;
    std::atomic<bool> initWritten_ { false };
    mutable std::mutex mu_;
    std::mutex cmdMu_;
    std::mutex rpcMu_;
    std::atomic<bool> live_ { false };
    HostBridgeState state_;
    bool haveSig_ = false;
    int64_t lastMtimeSec_ = 0;
    int64_t lastMtimeNsec_ = 0;
    int64_t lastSize_ = 0;
    uint64_t lastIno_ = 0;
    uint64_t seq_ = 0;
    bool haveToast_ = false;
    std::string lastToastPrimary_;
    std::string lastToastSecondary_;
    std::chrono::steady_clock::time_point lastToastAt_ {};
};

} // namespace synthyboy_mpc
