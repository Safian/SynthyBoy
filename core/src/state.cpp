// SynthyBoy - core: versioned state (deterministic JSON text) with a bounded hand-written parser.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/fx_types.h"
#include "synthyboy/modulation.h"
#include "synthyboy/state.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

#include "number.h"
#include "env_lfo/lfo_eval.h"
#include "voice/param_index.h"

namespace synthyboy
{
namespace
{
constexpr const char* kFormatName = "synthyboy-state";
constexpr int kMaxDepth = 8;
constexpr size_t kMaxKeyChars = 63;

/** What the parser collected; indexed like paramTable(). Migrations rewrite it before it is applied. */
struct Parsed
{
    double value[kMaxParams] = {};
    bool has[kMaxParams] = {};
    bool derived[kMaxParams] = {}; // set by a migration, not taken from the document: not counted as applied
    int version = 0;

    /** The content section (state version 3): its status, and its data when the caller asked for it (loadStateWithContent). */
    ContentStatus contentStatus = ContentStatus::absent;
    StateContent content;

    /** The three keys of format version 1 ("gain", "waveform", "cutoff"), collected whatever the version says (the key
        order of a document is free); only a version 1 document is migrated from them. */
    double legacyValue[3] = {};
    bool legacyHas[3] = {};
};

constexpr const char* kLegacyKeys[3] = { "gain", "waveform", "cutoff" };

int legacyIndex (const char* key) noexcept
{
    for (int i = 0; i < 3; ++i)
        if (std::strcmp (key, kLegacyKeys[i]) == 0)
            return i;
    return -1;
}

void setParsed (Parsed& p, uint32_t id, double v) noexcept
{
    const int i = findParamIndex (id);
    if (i >= 0)
    {
        p.value[i] = v;
        p.has[i] = true;
    }
}

/** Version 1 -> 2. The three parameters of version 1 became:
      gain     (dB, -60..6)        -> master.volume  (dB, -60..6): the same unit and range, the value is carried over unchanged
      waveform (0 Sine, 1 Saw)     -> osc1.wavetable (index 0 = Sine, 1 = Saw: the first two built-in wavetables, same indices)
      cutoff   (Hz, 20..20000)     -> filter1.cutoff (Hz, 20..20000, same value) and filter1.on = 1 (the old filter was always on) */
void migrateV1ToV2 (Parsed& p) noexcept
{
    if (p.legacyHas[0])
        setParsed (p, kParamMasterVolume, p.legacyValue[0]);
    if (p.legacyHas[1])
        setParsed (p, kParamOsc1Wavetable, p.legacyValue[1] < 0.5 ? 0.0 : 1.0); // v1 knew two values; anything else is the saw
    if (p.legacyHas[2])
    {
        setParsed (p, kParamFilter1Cutoff, p.legacyValue[2]);
        setParsed (p, kParamFilter1On, 1.0);
    }
}

/** Version 2 -> 3. Nothing is renamed or rescaled (the 604 keys of version 3 are appended, every choice list only grew); a document of
    version 2 loads with each new key at the value it already has in the caller's ParamValues, except the seven fx.order.10 .. 16 that
    complete the 16-effect permutation: they are written explicitly (identity: slot 10 = effect 9 ... slot 16 = effect 15), so a
    version 2 patch always runs its nine effects in the order it stored, whatever chain the previous patch had. They are derived
    values: not counted as applied. */
void migrateV2ToV3 (Parsed& p) noexcept
{
    char key[16];
    for (int slot = kNumLegacyFxSlots + 1; slot <= kNumFxSlots; ++slot)
    {
        std::snprintf (key, sizeof key, "fx.order.%d", slot);
        const int i = findParamIndex (hashKey (key));
        if (i >= 0)
        {
            p.value[i] = static_cast<double> (slot - 1);
            p.has[i] = true;
            p.derived[i] = true;
        }
    }
}

/** Version 3 -> 4 (REFCOMPARE round 3, question 129): the ranges of the EQ gains and of the compressor thresholds and gains grew and `compressor.limit` got a third
    value; the pool of effect instances stores normalised values, so those are rescaled, and the keys that are new in version 4 are written at their defaults
    (fxPoolMigrateFromV3, fx_types.h). The plain keys keep their values (a plain dB value means the same in the wider range). */
void migrateV3ToV4 (Parsed& p) noexcept
{
    fxPoolMigrateFromV3 (p.value, p.has, p.derived);
}

/** Version 4 -> 5: only content.lfo_shapes[].grid_x / grid_y are new (optional); nothing to convert, an older document has no grid and the editor takes its default. */
void migrateV4ToV5 (Parsed&) noexcept {}

/** A migration upgrades `Parsed` from version `from` to `from + 1` (rename keys, rescale values, ...). Later versions
    append entries here. */
using MigrateFn = void (*) (Parsed&) noexcept;
struct Migration
{
    int from;
    MigrateFn apply;
};
constexpr std::array<Migration, 4> kMigrations { { { 1, migrateV1ToV2 }, { 2, migrateV2ToV3 }, { 3, migrateV3ToV4 }, { 4, migrateV4ToV5 } } };

void migrate (Parsed& parsed) noexcept
{
    for (int v = parsed.version; v < kStateVersion; ++v)
        for (const auto& m : kMigrations)
            if (m.from == v)
                m.apply (parsed);
}

/** REMAINDER item 1 (13-new-keys.md 4.41): the RISE / FALL of a modulation slot used to be stored in the slot's record of content.mod_curves ("rise" / "fall", ms,
    GROUPB WP-08). They are the keys modNN.rise / modNN.fall now. A document that still holds them gets the values written into the keys (unless the document states the
    key itself), the record loses them and is dropped when it holds no points: the sound is the one of the old document, a save writes the keys only. */
void migrateSlewRecords (Parsed& p) noexcept
{
    char key[24];
    auto& records = p.content.modCurves;
    for (auto it = records.begin(); it != records.end();)
    {
        if (it->slot >= 1 && it->slot <= kNumModSlots)
        {
            const float legacy[2] = { it->riseMs, it->fallMs };
            const char* const names[2] = { "rise", "fall" };
            for (int q = 0; q < 2; ++q)
            {
                std::snprintf (key, sizeof key, "mod%02d.%s", it->slot, names[q]);
                const int i = findParamIndex (hashKey (key));
                if (i >= 0 && legacy[q] > 0.0f && ! p.has[i])
                {
                    p.value[i] = static_cast<double> (legacy[q]);
                    p.has[i] = true;
                    p.derived[i] = true;
                }
            }
        }
        it->riseMs = 0.0f;
        it->fallMs = 0.0f;
        it = it->points.empty() ? records.erase (it) : it + 1;
    }
}

class Parser
{
public:
    Parser (const char* b, const char* e, bool takeContent = false) noexcept : p (b), end (e), wantContent (takeContent) {}

    bool parseDocument (Parsed& out, bool& formatOk, bool& versionSeen) noexcept
    {
        if (end - p >= 3 && static_cast<unsigned char> (p[0]) == 0xef && static_cast<unsigned char> (p[1]) == 0xbb
            && static_cast<unsigned char> (p[2]) == 0xbf)
            p += 3; // UTF-8 byte order mark

        skipWs();
        if (! consume ('{'))
            return false;

        skipWs();
        if (! consume ('}'))
        {
            for (;;)
            {
                char key[kMaxKeyChars + 1];
                bool truncated = false;
                skipWs();
                if (! parseString (key, sizeof key, truncated))
                    return false;
                skipWs();
                if (! consume (':'))
                    return false;
                skipWs();

                if (! truncated && std::strcmp (key, "format") == 0)
                {
                    char text[32];
                    bool tooLong = false;
                    if (p < end && *p == '"')
                    {
                        if (! parseString (text, sizeof text, tooLong))
                            return false;
                        formatOk = ! tooLong && std::strcmp (text, kFormatName) == 0;
                    }
                    else
                    {
                        formatOk = false;
                        if (! skipValue (1))
                            return false;
                    }
                }
                else if (! truncated && std::strcmp (key, "version") == 0)
                {
                    double v = 0.0;
                    if (! parseNumber (v) || v != std::floor (v) || v < 1.0 || v > 1.0e9)
                        return false;
                    out.version = static_cast<int> (v);
                    versionSeen = true;
                }
                else if (! truncated && std::strcmp (key, "params") == 0 && p < end && *p == '{')
                {
                    if (! parseParams (out))
                        return false;
                }
                else if (! truncated && std::strcmp (key, "content") == 0)
                {
                    // whether a version 1 / 2 document may carry it is decided in the loader (the version key can come later)
                    if (! parseContentSection (out))
                        return false;
                }
                else if (! skipValue (1))
                {
                    return false;
                }

                skipWs();
                if (consume (','))
                    continue;
                if (consume ('}'))
                    break;
                return false;
            }
        }

        skipWs();
        return p == end; // nothing but white space may follow
    }

private:
    const char* p;
    const char* end;
    bool wantContent;
    bool contentBad = false; // a value of the content section was outside what content_state.h allows

    bool consume (char c) noexcept
    {
        if (p < end && *p == c)
        {
            ++p;
            return true;
        }
        return false;
    }

    void skipWs() noexcept
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
            ++p;
    }

    static int hexValue (char c) noexcept
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    /** Parses a JSON string at p (which must be '"'). put (char) receives the decoded bytes, putCode (int) a \u escape. */
    template <typename Put, typename PutCode>
    bool parseStringWith (Put&& put, PutCode&& putCode) noexcept(noexcept (put ('x')) && noexcept (putCode (0)))
    {
        if (! consume ('"'))
            return false;

        while (p < end)
        {
            const unsigned char c = static_cast<unsigned char> (*p++);
            if (c == '"')
                return true;
            if (c < 0x20)
                return false; // raw control characters are not allowed in JSON strings
            if (c != '\\')
            {
                put (static_cast<char> (c));
                continue;
            }

            if (p >= end)
                return false;
            const char e = *p++;
            switch (e)
            {
                case '"': put ('"'); break;
                case '\\': put ('\\'); break;
                case '/': put ('/'); break;
                case 'b': put ('\b'); break;
                case 'f': put ('\f'); break;
                case 'n': put ('\n'); break;
                case 'r': put ('\r'); break;
                case 't': put ('\t'); break;
                case 'u':
                {
                    if (end - p < 4)
                        return false;
                    int code = 0;
                    for (int i = 0; i < 4; ++i)
                    {
                        const int h = hexValue (p[i]);
                        if (h < 0)
                            return false;
                        code = code * 16 + h;
                    }
                    p += 4;
                    putCode (code);
                    break;
                }
                default: return false;
            }
        }
        return false; // unterminated
    }

    /** Copies at most cap - 1 decoded characters into out (out may be null to just validate); truncated is set if more were present. */
    bool parseString (char* out, size_t cap, bool& truncated) noexcept
    {
        truncated = false;
        size_t n = 0;
        auto put = [&] (char c) noexcept
        {
            if (out != nullptr && n + 1 < cap)
                out[n++] = c;
            else
                truncated = true;
        };
        const bool ok = parseStringWith (put, [&] (int code) noexcept { put (code > 0 && code < 0x80 ? static_cast<char> (code) : '\x01'); }); // keys are ASCII
        if (ok && out != nullptr && cap > 0)
            out[n] = '\0';
        return ok;
    }

    /** A string of the content section: UTF-8, at most maxBytes (longer: tooLong, the rest is dropped). Not noexcept (allocates). */
    bool parseStringInto (std::string& out, size_t maxBytes, bool& tooLong)
    {
        out.clear();
        tooLong = false;
        auto put = [&] (char c)
        {
            if (out.size() < maxBytes)
                out.push_back (c);
            else
                tooLong = true;
        };
        return parseStringWith (put, [&] (int code)
        {
            if (code >= 0xd800 && code <= 0xdfff)
                code = 0xfffd; // a lone surrogate half
            if (code == 0)
                code = 0xfffd;
            if (code < 0x80)
                put (static_cast<char> (code));
            else if (code < 0x800)
            {
                put (static_cast<char> (0xc0 | (code >> 6)));
                put (static_cast<char> (0x80 | (code & 0x3f)));
            }
            else
            {
                put (static_cast<char> (0xe0 | (code >> 12)));
                put (static_cast<char> (0x80 | ((code >> 6) & 0x3f)));
                put (static_cast<char> (0x80 | (code & 0x3f)));
            }
        });
    }

    bool parseNumber (double& v) noexcept
    {
        const char* next = nullptr;
        if (! number::parseDecimal (p, end, true, v, next))
            return false;
        p = next;
        return true;
    }

    bool skipLiteral (const char* word) noexcept
    {
        const size_t n = std::strlen (word);
        if (static_cast<size_t> (end - p) < n || std::memcmp (p, word, n) != 0)
            return false;
        p += n;
        return true;
    }

    /** Validates and skips one JSON value; depth is the nesting level of this value. */
    bool skipValue (int depth) noexcept
    {
        if (p >= end)
            return false;

        switch (*p)
        {
            case '{':
            {
                if (depth > kMaxDepth)
                    return false;
                ++p;
                skipWs();
                if (consume ('}'))
                    return true;
                for (;;)
                {
                    bool truncated = false;
                    skipWs();
                    if (! parseString (nullptr, 0, truncated))
                        return false;
                    skipWs();
                    if (! consume (':'))
                        return false;
                    skipWs();
                    if (! skipValue (depth + 1))
                        return false;
                    skipWs();
                    if (consume (','))
                        continue;
                    return consume ('}');
                }
            }
            case '[':
            {
                if (depth > kMaxDepth)
                    return false;
                ++p;
                skipWs();
                if (consume (']'))
                    return true;
                for (;;)
                {
                    skipWs();
                    if (! skipValue (depth + 1))
                        return false;
                    skipWs();
                    if (consume (','))
                        continue;
                    return consume (']');
                }
            }
            case '"':
            {
                bool truncated = false;
                return parseString (nullptr, 0, truncated);
            }
            case 't': return skipLiteral ("true");
            case 'f': return skipLiteral ("false");
            case 'n': return skipLiteral ("null");
            default:
            {
                double ignored = 0.0;
                return parseNumber (ignored);
            }
        }
    }

    // ---- the content section (typed reading; allocates, so only when the caller asked for the content) --------------------------
    // A value of the wrong type or outside the caps is skipped and marks the section bad (contentBad): the section is then dropped
    // as a whole but the document stays valid. Only malformed JSON invalidates the document. depth is the nesting level of the
    // value at p (the document's top level members are at 1, kMaxDepth bounds the recursion).

    bool readNumber (double& v, int depth)
    {
        if (p < end && (*p == '-' || (*p >= '0' && *p <= '9')))
        {
            if (! parseNumber (v))
                return false;
            if (! std::isfinite (v))
            {
                contentBad = true;
                v = 0.0;
            }
            return true;
        }
        contentBad = true;
        return skipValue (depth);
    }

    bool readInt (int& out, int depth)
    {
        double v = 0.0;
        if (! readNumber (v, depth))
            return false;
        if (v != std::floor (v) || v < -2147483648.0 || v > 2147483647.0)
        {
            contentBad = true;
            return true;
        }
        out = static_cast<int> (v);
        return true;
    }

    bool readFloat (float& out, int depth)
    {
        double v = 0.0;
        if (! readNumber (v, depth))
            return false;
        const float f = static_cast<float> (v);
        if (! std::isfinite (f))
        {
            contentBad = true;
            return true;
        }
        out = f;
        return true;
    }

    bool readBool (bool& out, int depth)
    {
        if (p < end && *p == 't')
        {
            out = true;
            return skipLiteral ("true");
        }
        if (p < end && *p == 'f')
        {
            out = false;
            return skipLiteral ("false");
        }
        contentBad = true;
        return skipValue (depth);
    }

    bool readText (std::string& out, size_t maxBytes, int depth)
    {
        if (p < end && *p == '"')
        {
            bool tooLong = false;
            if (! parseStringInto (out, maxBytes, tooLong))
                return false;
            if (tooLong)
                contentBad = true;
            return true;
        }
        contentBad = true;
        return skipValue (depth);
    }

    /** onMember (key, valueDepth, handled): reads the value of a key it knows (and sets handled), or leaves it to be skipped. */
    template <typename F>
    bool readObject (int depth, F&& onMember)
    {
        if (depth > kMaxDepth)
            return false;
        if (p >= end || *p != '{')
        {
            contentBad = true;
            return skipValue (depth);
        }
        ++p;
        skipWs();
        if (consume ('}'))
            return true;
        for (;;)
        {
            char key[kMaxKeyChars + 1];
            bool truncated = false;
            skipWs();
            if (! parseString (key, sizeof key, truncated))
                return false;
            skipWs();
            if (! consume (':'))
                return false;
            skipWs();

            bool handled = false;
            if (! truncated && ! onMember (static_cast<const char*> (key), depth + 1, handled))
                return false;
            if (! handled && ! skipValue (depth + 1))
                return false;

            skipWs();
            if (consume (','))
                continue;
            return consume ('}');
        }
    }

    /** onElement (index, elementDepth) must read the element. At most maxElements are read; further ones are skipped and mark the section bad. */
    template <typename F>
    bool readArray (int depth, size_t maxElements, F&& onElement)
    {
        if (depth > kMaxDepth)
            return false;
        if (p >= end || *p != '[')
        {
            contentBad = true;
            return skipValue (depth);
        }
        ++p;
        skipWs();
        if (consume (']'))
            return true;
        for (size_t i = 0;; ++i)
        {
            skipWs();
            if (i >= maxElements)
            {
                contentBad = true;
                if (! skipValue (depth + 1))
                    return false;
            }
            else if (! onElement (i, depth + 1))
            {
                return false;
            }
            skipWs();
            if (consume (','))
                continue;
            return consume (']');
        }
    }

    bool readFileRefMember (ContentFileRef& r, const char* key, int depth, bool& handled)
    {
        std::string* field = std::strcmp (key, "pack") == 0 ? &r.pack : std::strcmp (key, "file") == 0 ? &r.file
                           : std::strcmp (key, "sha256") == 0 ? &r.sha256 : std::strcmp (key, "name") == 0 ? &r.name : nullptr;
        if (field == nullptr)
            return true;
        handled = true;
        return readText (*field, kMaxContentStringBytes, depth);
    }

    bool readFileRef (ContentFileRef& r, int depth)
    {
        return readObject (depth, [&] (const char* key, int d, bool& handled) { return readFileRefMember (r, key, d, handled); });
    }

    bool readMod (ContentModRef& m, int depth)
    {
        m.present = true;
        return readObject (depth, [&] (const char* key, int d, bool& handled)
        {
            handled = true;
            if (std::strcmp (key, "source") == 0)
                return readText (m.source, kMaxContentStringBytes, d);
            if (std::strcmp (key, "amount") == 0)
                return readFloat (m.amount, d);
            handled = false;
            return true;
        });
    }

    bool readPoint (ContentPoint& pt, int depth, bool withMod)
    {
        return readObject (depth, [&] (const char* key, int d, bool& handled)
        {
            handled = true;
            if (std::strcmp (key, "x") == 0)
                return readFloat (pt.x, d);
            if (std::strcmp (key, "y") == 0)
                return readFloat (pt.y, d);
            if (std::strcmp (key, "power") == 0)
                return readFloat (pt.power, d);
            if (withMod && std::strcmp (key, "mod_x") == 0)
                return readMod (pt.modX, d);
            if (withMod && std::strcmp (key, "mod_y") == 0)
                return readMod (pt.modY, d);
            if (withMod && std::strcmp (key, "mod_curve") == 0)
                return readMod (pt.modCurve, d);
            handled = false;
            return true;
        });
    }

    bool readPoints (std::vector<ContentPoint>& points, size_t maxPoints, int depth, bool withMod)
    {
        return readArray (depth, maxPoints, [&] (size_t, int d)
        {
            points.emplace_back();
            return readPoint (points.back(), d, withMod);
        });
    }

    /** {"points":[...]} of a velocity / note curve. */
    bool readCurve (std::vector<ContentPoint>& points, int depth)
    {
        return readObject (depth, [&] (const char* key, int d, bool& handled)
        {
            if (std::strcmp (key, "points") != 0)
                return true;
            handled = true;
            return readPoints (points, static_cast<size_t> (kMaxCurvePoints), d, false);
        });
    }

    bool readContent (StateContent& c)
    {
        return readObject (1, [&] (const char* key, int d, bool& handled)
        {
            handled = true;
            if (std::strcmp (key, "wavetables") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentWavetables), [&] (size_t, int ed)
                {
                    c.wavetables.emplace_back();
                    auto& w = c.wavetables.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        if (std::strcmp (k, "osc") == 0) { h = true; return readInt (w.osc, vd); }
                        if (std::strcmp (k, "author") == 0) { h = true; return readText (w.author, kMaxContentStringBytes, vd); }
                        if (std::strcmp (k, "frames") == 0) { h = true; return readInt (w.frames, vd); }
                        return readFileRefMember (w.ref, k, vd, h);
                    });
                });
            if (std::strcmp (key, "samples") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentSamples), [&] (size_t, int ed)
                {
                    c.samples.emplace_back();
                    auto& s = c.samples.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        if (std::strcmp (k, "osc") == 0) { h = true; return readInt (s.osc, vd); }
                        if (std::strcmp (k, "sample_rate") == 0) { h = true; return readInt (s.sampleRate, vd); }
                        if (std::strcmp (k, "frames") == 0) { h = true; return readInt (s.frames, vd); }
                        if (std::strcmp (k, "channels") == 0) { h = true; return readInt (s.channels, vd); }
                        if (std::strcmp (k, "slices") == 0)
                        {
                            h = true;
                            return readArray (vd, static_cast<size_t> (kMaxSampleSlices), [&] (size_t, int sd)
                            {
                                float v = 0.0f;
                                if (! readFloat (v, sd))
                                    return false;
                                s.slices.push_back (v);
                                return true;
                            });
                        }
                        return readFileRefMember (s.ref, k, vd, h);
                    });
                });
            if (std::strcmp (key, "lfo_shapes") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentLfoShapes), [&] (size_t, int ed)
                {
                    c.lfoShapes.emplace_back();
                    auto& l = c.lfoShapes.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        h = true;
                        if (std::strcmp (k, "lfo") == 0) return readInt (l.lfo, vd);
                        if (std::strcmp (k, "name") == 0) return readText (l.name, kMaxContentStringBytes, vd);
                        if (std::strcmp (k, "smooth") == 0) return readBool (l.smooth, vd);
                        if (std::strcmp (k, "link_cycle_ends") == 0) return readBool (l.linkCycleEnds, vd);
                        if (std::strcmp (k, "link_loop_ends") == 0) return readBool (l.linkLoopEnds, vd);
                        if (std::strcmp (k, "loop_point") == 0) return readInt (l.loopPoint, vd);
                        if (std::strcmp (k, "grid_x") == 0 || std::strcmp (k, "grid_y") == 0)
                        {
                            int g = 0;
                            if (! readInt (g, vd))
                                return false;
                            if (g < kMinLfoGrid || g > kMaxLfoGrid)
                                g = 0;   // not a grid the editor has: as if it was not stored (the section stays valid)
                            (k[5] == 'x' ? l.gridX : l.gridY) = g;
                            return true;
                        }
                        if (std::strcmp (k, "points") == 0) return readPoints (l.points, static_cast<size_t> (kMaxLfoShapePoints), vd, true);
                        h = false;
                        return true;
                    });
                });
            if (std::strcmp (key, "curves") == 0)
                return readObject (d, [&] (const char* k, int vd, bool& h)
                {
                    h = true;
                    if (std::strcmp (k, "velocity") == 0) return readCurve (c.velocityCurve, vd);
                    if (std::strcmp (k, "note") == 0) return readCurve (c.noteCurve, vd);
                    if (std::strcmp (k, "shaper_a") == 0) return readCurve (c.shaperA, vd);
                    if (std::strcmp (k, "shaper_b") == 0) return readCurve (c.shaperB, vd);
                    h = false;
                    return true;
                });
            if (std::strcmp (key, "tuning") == 0)
            {
                c.tuning.present = true;
                return readObject (d, [&] (const char* k, int vd, bool& h)
                {
                    h = true;
                    if (std::strcmp (k, "scl") == 0) return readText (c.tuning.scl, kMaxTuningSclBytes, vd);
                    if (std::strcmp (k, "kbm") == 0)
                    {
                        if (p < end && *p == 'n') // null: no keyboard mapping
                            return skipLiteral ("null");
                        c.tuning.hasKbm = true;
                        return readText (c.tuning.kbm, kMaxTuningKbmBytes, vd);
                    }
                    h = false;
                    return true;
                });
            }
            if (std::strcmp (key, "impulses") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentImpulses), [&] (size_t, int ed)
                {
                    c.impulses.emplace_back();
                    return readFileRef (c.impulses.back(), ed);
                });
            if (std::strcmp (key, "filter_curves") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentFilterCurves), [&] (size_t, int ed)
                {
                    c.filterCurves.emplace_back();
                    auto& f = c.filterCurves.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        h = true;
                        if (std::strcmp (k, "filter") == 0) return readText (f.filter, kMaxContentStringBytes, vd);
                        if (std::strcmp (k, "points") == 0)
                            return readArray (vd, static_cast<size_t> (kMaxFilterCurvePoints), [&] (size_t, int pd)
                            {
                                f.points.emplace_back();
                                auto& pt = f.points.back();
                                return readObject (pd, [&] (const char* pk, int xd, bool& ph)
                                {
                                    ph = true;
                                    if (std::strcmp (pk, "x") == 0) return readFloat (pt.x, xd);
                                    if (std::strcmp (pk, "y") == 0) return readFloat (pt.y, xd);
                                    ph = false;
                                    return true;
                                });
                            });
                        h = false;
                        return true;
                    });
                });
            if (std::strcmp (key, "remaps") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentRemaps), [&] (size_t, int ed)
                {
                    c.remaps.emplace_back();
                    auto& r = c.remaps.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        h = true;
                        if (std::strcmp (k, "osc") == 0) return readInt (r.osc, vd);
                        if (std::strcmp (k, "slot") == 0) return readInt (r.slot, vd);
                        if (std::strcmp (k, "name") == 0) return readText (r.name, kMaxContentStringBytes, vd);
                        if (std::strcmp (k, "points") == 0) return readPoints (r.points, static_cast<size_t> (kMaxRemapPoints), vd, false);
                        h = false;
                        return true;
                    });
                });
            if (std::strcmp (key, "spectral_filters") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentSpectralFilters), [&] (size_t, int ed)
                {
                    c.spectralFilters.emplace_back();
                    auto& r = c.spectralFilters.back();
                    r.slot = 1;
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        h = true;
                        if (std::strcmp (k, "osc") == 0) return readInt (r.osc, vd);
                        if (std::strcmp (k, "name") == 0) return readText (r.name, kMaxContentStringBytes, vd);
                        if (std::strcmp (k, "points") == 0) return readPoints (r.points, static_cast<size_t> (kMaxRemapPoints), vd, false);
                        h = false;
                        return true;
                    });
                });
            if (std::strcmp (key, "instruments") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentInstruments), [&] (size_t, int ed)
                {
                    c.instruments.emplace_back();
                    auto& in = c.instruments.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        if (std::strcmp (k, "osc") == 0) { h = true; return readInt (in.osc, vd); }
                        if (std::strcmp (k, "zones") == 0) { h = true; return readInt (in.zones, vd); }
                        return readFileRefMember (in.ref, k, vd, h);
                    });
                });
            if (std::strcmp (key, "mod_curves") == 0)
                return readArray (d, static_cast<size_t> (kMaxContentModCurves), [&] (size_t, int ed)
                {
                    c.modCurves.emplace_back();
                    auto& mc = c.modCurves.back();
                    return readObject (ed, [&] (const char* k, int vd, bool& h)
                    {
                        h = true;
                        if (std::strcmp (k, "slot") == 0) return readInt (mc.slot, vd);
                        if (std::strcmp (k, "points") == 0) return readPoints (mc.points, static_cast<size_t> (kMaxModCurvePoints), vd, false);
                        if (std::strcmp (k, "rise") == 0) return readFloat (mc.riseMs, vd);   // GROUPB WP-08
                        if (std::strcmp (k, "fall") == 0) return readFloat (mc.fallMs, vd);
                        h = false;
                        return true;
                    });
                });
            if (std::strcmp (key, "macro_names") == 0)
                return readMacroNames (c, d);
            handled = false;
            return true;
        });
    }

    /** "macro_names": an array of up to eight strings (entry i = macro i + 1). Never marks the section bad: a name is cleaned and cut (sanitizeMacroName), an entry that is not a string is the default
        name, entries beyond the eighth are ignored, a value that is not an array is ignored, so a hand-edited name can never cost the rest of the content. */
    bool readMacroNames (StateContent& c, int depth)
    {
        if (depth > kMaxDepth)
            return false;
        if (p >= end || *p != '[')
            return skipValue (depth);
        ++p;
        skipWs();
        if (consume (']'))
            return true;
        for (int i = 0;; ++i)
        {
            skipWs();
            if (p < end && *p == '"')
            {
                std::string raw;
                bool tooLong = false;
                if (! parseStringInto (raw, 4 * kMaxMacroNameBytes, tooLong))   // a longer text is cut here, then cleaned and cut again
                    return false;
                if (i < kNumMacros)
                    c.macroNames[i] = sanitizeMacroName (raw, i);
            }
            else if (! skipValue (depth + 1))
            {
                return false;
            }
            skipWs();
            if (consume (','))
                continue;
            return consume (']');
        }
    }

    bool parseContentSection (Parsed& out)
    {
        if (! wantContent)
        {
            out.contentStatus = ContentStatus::ignored;
            return skipValue (1);
        }

        contentBad = false;
        StateContent c;
        if (! readContent (c))
            return false; // malformed JSON
        if (contentBad || ! validateContent (c))
        {
            out.contentStatus = ContentStatus::rejected;
            out.content.clear();
            return true; // readContent() has already consumed the full JSON value
        }
        out.contentStatus = ContentStatus::ok;
        out.content = std::move (c);
        return true;
    }

    /** p is at the '{' of the "params" object. Numbers for known keys are collected, everything else is skipped. */
    bool parseParams (Parsed& out) noexcept
    {
        consume ('{');
        skipWs();
        if (consume ('}'))
            return true;

        for (;;)
        {
            char key[kMaxKeyChars + 1];
            bool truncated = false;
            skipWs();
            if (! parseString (key, sizeof key, truncated))
                return false;
            skipWs();
            if (! consume (':'))
                return false;
            skipWs();

            int index = -1;
            int legacy = -1;
            if (! truncated)
            {
                if (const auto* info = findParamByKey (key))
                    index = static_cast<int> (info - paramTable());
                else
                    legacy = legacyIndex (key);
            }

            if ((index >= 0 || legacy >= 0) && p < end && (*p == '-' || (*p >= '0' && *p <= '9')))
            {
                double v = 0.0;
                if (! parseNumber (v))
                    return false;
                if (index >= 0)
                {
                    out.value[index] = v; // duplicate keys: the last one wins
                    out.has[index] = true;
                }
                else
                {
                    out.legacyValue[legacy] = v;
                    out.legacyHas[legacy] = true;
                }
            }
            else if (! skipValue (2))
            {
                return false;
            }

            skipWs();
            if (consume (','))
                continue;
            return consume ('}');
        }
    }
};
} // namespace

ParamValues ParamValues::defaults() noexcept
{
    ParamValues v;
    const auto* table = paramTable();
    for (size_t i = 0; i < paramCount(); ++i)
        v.plain[i] = table[i].def;
    return v;
}

namespace
{
void putJsonString (std::string& s, const std::string& text)
{
    s += '"';
    for (const char ch : text)
    {
        const auto u = static_cast<unsigned char> (ch);
        switch (ch)
        {
            case '"': s += "\\\""; break;
            case '\\': s += "\\\\"; break;
            case '\n': s += "\\n"; break;
            case '\r': s += "\\r"; break;
            case '\t': s += "\\t"; break;
            default:
                if (u < 0x20)
                {
                    char esc[8];
                    std::snprintf (esc, sizeof esc, "\\u%04x", static_cast<unsigned> (u));
                    s += esc;
                }
                else
                {
                    s += ch; // UTF-8 bytes pass through
                }
        }
    }
    s += '"';
}

void putJsonFloat (std::string& s, float v)
{
    char buf[32];
    number::formatG9 (v, buf, sizeof buf);
    s += buf;
}

void putJsonInt (std::string& s, int v)
{
    s += std::to_string (v);
}

void putKey (std::string& s, const char* key)
{
    s += '"';
    s += key;
    s += "\":";
}

void putFileRefFields (std::string& s, const ContentFileRef& r)
{
    putKey (s, "pack");
    putJsonString (s, r.pack);
    s += ',';
    putKey (s, "file");
    putJsonString (s, r.file);
    s += ',';
    putKey (s, "sha256");
    putJsonString (s, r.sha256);
    s += ',';
    putKey (s, "name");
    putJsonString (s, r.name);
}

void putMod (std::string& s, const char* key, const ContentModRef& m)
{
    if (! m.present)
        return;
    s += ',';
    putKey (s, key);
    s += '{';
    putKey (s, "source");
    putJsonString (s, m.source);
    s += ',';
    putKey (s, "amount");
    putJsonFloat (s, m.amount);
    s += '}';
}

void putPoints (std::string& s, const std::vector<ContentPoint>& points)
{
    s += '[';
    for (size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[i];
        if (i > 0)
            s += ',';
        s += '{';
        putKey (s, "x");
        putJsonFloat (s, p.x);
        s += ',';
        putKey (s, "y");
        putJsonFloat (s, p.y);
        s += ',';
        putKey (s, "power");
        putJsonFloat (s, p.power);
        putMod (s, "mod_x", p.modX);
        putMod (s, "mod_y", p.modY);
        putMod (s, "mod_curve", p.modCurve);
        s += '}';
    }
    s += ']';
}

/** The content section in its fixed order; only the non-empty parts. */
void putContent (std::string& s, const StateContent& c)
{
    s += ",\"content\":{";
    bool first = true;
    const auto section = [&] (const char* name)
    {
        if (! first)
            s += ',';
        first = false;
        putKey (s, name);
    };

    if (! c.wavetables.empty())
    {
        section ("wavetables");
        s += '[';
        for (size_t i = 0; i < c.wavetables.size(); ++i)
        {
            const auto& w = c.wavetables[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "osc");
            putJsonInt (s, w.osc);
            s += ',';
            putFileRefFields (s, w.ref);
            s += ',';
            putKey (s, "author");
            putJsonString (s, w.author);
            s += ',';
            putKey (s, "frames");
            putJsonInt (s, w.frames);
            s += '}';
        }
        s += ']';
    }
    if (! c.samples.empty())
    {
        section ("samples");
        s += '[';
        for (size_t i = 0; i < c.samples.size(); ++i)
        {
            const auto& m = c.samples[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "osc");
            putJsonInt (s, m.osc);
            s += ',';
            putFileRefFields (s, m.ref);
            s += ',';
            putKey (s, "sample_rate");
            putJsonInt (s, m.sampleRate);
            s += ',';
            putKey (s, "frames");
            putJsonInt (s, m.frames);
            s += ',';
            putKey (s, "channels");
            putJsonInt (s, m.channels);
            s += ',';
            putKey (s, "slices");
            s += '[';
            for (size_t k = 0; k < m.slices.size(); ++k)
            {
                if (k > 0)
                    s += ',';
                putJsonFloat (s, m.slices[k]);
            }
            s += "]}";
        }
        s += ']';
    }
    if (! c.lfoShapes.empty())
    {
        section ("lfo_shapes");
        s += '[';
        for (size_t i = 0; i < c.lfoShapes.size(); ++i)
        {
            const auto& l = c.lfoShapes[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "lfo");
            putJsonInt (s, l.lfo);
            s += ',';
            putKey (s, "name");
            putJsonString (s, l.name);
            s += ',';
            putKey (s, "smooth");
            s += l.smooth ? "true" : "false";
            if (l.linkCycleEnds)
                s += ",\"link_cycle_ends\":true";
            if (l.linkLoopEnds)
                s += ",\"link_loop_ends\":true";
            if (l.loopPoint >= 0)
            {
                s += ',';
                putKey (s, "loop_point");
                putJsonInt (s, l.loopPoint);
            }
            if (l.gridX >= kMinLfoGrid && l.gridX <= kMaxLfoGrid)
            {
                s += ',';
                putKey (s, "grid_x");
                putJsonInt (s, l.gridX);
            }
            if (l.gridY >= kMinLfoGrid && l.gridY <= kMaxLfoGrid)
            {
                s += ',';
                putKey (s, "grid_y");
                putJsonInt (s, l.gridY);
            }
            s += ',';
            putKey (s, "points");
            putPoints (s, l.points);
            s += '}';
        }
        s += ']';
    }
    if (! c.velocityCurve.empty() || ! c.noteCurve.empty() || ! c.shaperA.empty() || ! c.shaperB.empty())
    {
        section ("curves");
        s += '{';
        bool inner = false;
        const auto curve = [&] (const char* name, const std::vector<ContentPoint>& pts)
        {
            if (pts.empty())
                return;
            if (inner)
                s += ',';
            inner = true;
            putKey (s, name);
            s += "{\"points\":";
            putPoints (s, pts);
            s += '}';
        };
        curve ("velocity", c.velocityCurve);
        curve ("note", c.noteCurve);
        curve ("shaper_a", c.shaperA);
        curve ("shaper_b", c.shaperB);
        s += '}';
    }
    if (c.tuning.present)
    {
        section ("tuning");
        s += '{';
        putKey (s, "scl");
        putJsonString (s, c.tuning.scl);
        s += ',';
        putKey (s, "kbm");
        if (c.tuning.hasKbm)
            putJsonString (s, c.tuning.kbm);
        else
            s += "null";
        s += '}';
    }
    if (! c.impulses.empty())
    {
        section ("impulses");
        s += '[';
        for (size_t i = 0; i < c.impulses.size(); ++i)
        {
            s += i > 0 ? ",{" : "{";
            putFileRefFields (s, c.impulses[i]);
            s += '}';
        }
        s += ']';
    }
    if (! c.filterCurves.empty())
    {
        section ("filter_curves");
        s += '[';
        for (size_t i = 0; i < c.filterCurves.size(); ++i)
        {
            const auto& f = c.filterCurves[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "filter");
            putJsonString (s, f.filter);
            s += ',';
            putKey (s, "points");
            s += '[';
            for (size_t k = 0; k < f.points.size(); ++k)
            {
                if (k > 0)
                    s += ',';
                s += '{';
                putKey (s, "x");
                putJsonFloat (s, f.points[k].x);
                s += ',';
                putKey (s, "y");
                putJsonFloat (s, f.points[k].y);
                s += '}';
            }
            s += "]}";
        }
        s += ']';
    }
    if (! c.remaps.empty())
    {
        section ("remaps");
        s += '[';
        for (size_t i = 0; i < c.remaps.size(); ++i)
        {
            const auto& r = c.remaps[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "osc");
            putJsonInt (s, r.osc);
            s += ',';
            putKey (s, "slot");
            putJsonInt (s, r.slot);
            s += ',';
            putKey (s, "name");
            putJsonString (s, r.name);
            s += ',';
            putKey (s, "points");
            putPoints (s, r.points);
            s += '}';
        }
        s += ']';
    }
    if (! c.spectralFilters.empty())
    {
        section ("spectral_filters");
        s += '[';
        for (size_t i = 0; i < c.spectralFilters.size(); ++i)
        {
            const auto& r = c.spectralFilters[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "osc");
            putJsonInt (s, r.osc);
            s += ',';
            putKey (s, "name");
            putJsonString (s, r.name);
            s += ',';
            putKey (s, "points");
            putPoints (s, r.points);
            s += '}';
        }
        s += ']';
    }
    if (! c.instruments.empty())
    {
        section ("instruments");
        s += '[';
        for (size_t i = 0; i < c.instruments.size(); ++i)
        {
            const auto& in = c.instruments[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "osc");
            putJsonInt (s, in.osc);
            s += ',';
            putFileRefFields (s, in.ref);
            s += ',';
            putKey (s, "zones");
            putJsonInt (s, in.zones);
            s += '}';
        }
        s += ']';
    }
    if (! c.modCurves.empty())
    {
        section ("mod_curves");
        s += '[';
        for (size_t i = 0; i < c.modCurves.size(); ++i)
        {
            const auto& mc = c.modCurves[i];
            s += i > 0 ? ",{" : "{";
            putKey (s, "slot");
            putJsonInt (s, mc.slot);
            s += ',';
            putKey (s, "points");
            putPoints (s, mc.points);
            s += '}';
        }
        s += ']';
    }
    if (! c.noMacroNames())
    {
        section ("macro_names");
        s += '[';
        for (int i = 0; i < kNumMacros; ++i)
        {
            if (i > 0)
                s += ',';
            putJsonString (s, sanitizeMacroName (c.macroNames[i], i));
        }
        s += ']';
    }
    s += '}';
}
} // namespace

std::string saveState (const ParamValues& values, const StateContent& content)
{
    std::string s;
    s.reserve (64 + paramCount() * 34);
    s += "{\"format\":\"";
    s += kFormatName;
    s += "\",\"version\":";
    s += std::to_string (kStateVersion);
    s += ",\"params\":{";

    const auto* table = paramTable();
    for (size_t i = 0; i < paramCount(); ++i)
    {
        if (i > 0)
            s += ',';
        s += '"';
        s += table[i].key;
        s += "\":";

        char buf[32];
        number::formatG9 (constrainValue (table[i], values.plain[i]), buf, sizeof buf);
        s += buf;
    }
    s += '}';
    if (! content.empty() && validateContent (content))
    {
        // the names are written in their clean form whatever the caller put there (they are the only part of the content that may hold free text from a keyboard)
        bool clean = true;
        for (int i = 0; i < kNumMacros; ++i)
            clean = clean && sanitizeMacroName (content.macroNames[i], i) == content.macroNames[i];
        if (clean)
            putContent (s, content);
        else
        {
            StateContent cleaned = content;
            for (int i = 0; i < kNumMacros; ++i)
                cleaned.macroNames[i] = sanitizeMacroName (content.macroNames[i], i);
            if (! cleaned.empty())
                putContent (s, cleaned);
        }
    }
    s += '}';
    return s;
}

std::string saveState (const ParamValues& values)
{
    return saveState (values, StateContent {});
}

namespace
{
int applyParsed (const Parsed& parsed, ParamValues& inOut) noexcept
{
    int applied = 0;
    const auto* table = paramTable();
    for (size_t i = 0; i < paramCount(); ++i)
    {
        if (! parsed.has[i])
            continue;
        const auto& info = table[i];
        const double lo = static_cast<double> (info.min);
        const double hi = static_cast<double> (info.max);
        const double v = parsed.value[i];
        inOut.plain[i] = constrainValue (info, static_cast<float> (v < lo ? lo : (v > hi ? hi : v)));
        if (! parsed.derived[i])
            ++applied;
    }
    return applied;
}

// Link the end of the legacy playback interval to its restart value. Keep an
// interpolated restart point fixed if editing the closing segment would move it.
void migrateLfoSeam (ContentLfoShape& shape, const ParamValues& values)
{
    if (shape.lfo < 1 || shape.lfo > kMaxContentLfoShapes || shape.points.size() < 2)
        return;
    const auto& ix = own::paramIndex().lfo[shape.lfo - 1];
    if (values.plain[ix.shape] != kLfoShapeCustom)
        return;
    const int mode = static_cast<int> (values.plain[ix.syncType]);
    if (mode == 2 || mode == 3) // envelope and sustain envelope have no repeating segment
        return;
    const float phase = values.plain[ix.phase] / 360.0f;
    if ((mode == 4 && phase >= 1.0f) || (mode == 5 && phase <= 1.0e-4f))
        return; // zero loop length, or the engine's non-wrapping loop-and-hold setting
    const float start = mode == 4 ? phase : 0.0f;
    const float end = mode == 5 ? phase : 1.0f;
    if (start == 0.0f && end == 1.0f)
        shape.linkCycleEnds = true;
    else
        shape.linkLoopEnds = true;

    const int dir = static_cast<int> (values.plain[ix.direction]);
    const float swing = values.plain[ix.swing] * 0.01f;
    const float from = own::lfoShapePhase (start, swing, dir);
    const float to = own::lfoShapePhase (end, swing, dir);
    if (from == to)
        return; // e.g. ping-pong already returns to its starting ordinate

    auto& pts = shape.points;
    own::CompiledShape compiled;
    own::ContentHub::compileLfoShape (shape, compiled);
    // Where several nodes represent a vertical step, the restart takes the
    // outgoing side. Approaching from the left reads the first duplicate.
    const auto lower = [&] (float x) { return std::lower_bound (pts.begin(), pts.end(), x,
        [] (const ContentPoint& p, float pos) { return p.x < pos; }); };
    const auto upper = [&] (float x) { return std::upper_bound (pts.begin(), pts.end(), x,
        [] (float pos, const ContentPoint& p) { return pos < p.x; }); };
    // The compiler pins the outer x coordinates to 0 and 1. Consult those
    // effective coordinates for legacy documents whose endpoints were inset.
    const auto& fixed = compiled.fixed;
    float y = fixed.evaluate (from);
    // At a vertical step the restarted traversal reads its outgoing side.
    if (dir == 1 || (dir == 2 && own::lfoSwing (start, swing) >= 0.5f))
        for (size_t i = 0; i < fixed.numPoints; ++i)
            if (fixed.points[i].x == from)
            {
                y = fixed.points[i].y;
                break;
            }
    bool alreadyJoined = fixed.evaluate (to) == y;
    for (size_t i = 0; alreadyJoined && i < fixed.numPoints; ++i)
        if (fixed.points[i].x == to && fixed.points[i].y != y)
            alreadyJoined = false;
    if (alreadyJoined)
        return;
    pts.front().x = 0.0f;
    pts.back().x = 1.0f;
    const auto source = lower (from);
    auto first = lower (to);
    auto last = upper (to);
    if (first != last)
    {
        // If the source lies inside the adjacent segment, changing this endpoint
        // changes that source by interpolation too. Anchor it to the old value.
        if (source != pts.begin() && source != pts.end() && source->x != from &&
            (source == first || source - 1 == first))
        {
            if (pts.size() < kMaxLfoShapePoints)
            {
                if (shape.loopPoint >= 0 && shape.loopPoint >= source - pts.begin())
                    ++shape.loopPoint;
                pts.insert (source, ContentPoint (from, y));
                first = lower (to);
                last = upper (to);
            }
            else
            {
                // Both seam positions are in the final/initial segment and no
                // spare slot remains. Match its other endpoint to close the seam.
                (source == first ? source - 1 : source)->y = y;
            }
        }
        for (auto it = first; it != last; ++it)
            it->y = y;
        return;
    }
    if (pts.size() < kMaxLfoShapePoints)
    {
        if (shape.loopPoint >= 0 && shape.loopPoint >= first - pts.begin())
            ++shape.loopPoint;
        pts.insert (first, ContentPoint (to, y));
    }
    else
    {
        // No room for a point at the interior closing phase. Flatten only its
        // containing segment; all nodes and modulation records stay in place.
        if (first != pts.end()) first->y = y;
        if (first != pts.begin()) (first - 1)->y = y;
    }
}

/** The loader behind loadState () (contentOut == nullptr: nothing is allocated, a content section is validated as JSON and skipped)
    and loadStateWithContent (). */
LoadResult loadImpl (const void* data, size_t size, ParamValues& inOut, StateContent* contentOut) noexcept
{
    LoadResult result;
    if (size == 0)
    {
        result.status = LoadStatus::empty;
        return result;
    }
    if (data == nullptr || size > kMaxStateBytes)
        return result;

    const char* begin = static_cast<const char*> (data);
    try
    {
        Parsed parsed;
        bool formatOk = false;
        bool versionSeen = false;
        Parser parser (begin, begin + size, contentOut != nullptr);
        if (! parser.parseDocument (parsed, formatOk, versionSeen) || ! formatOk || ! versionSeen)
            return result;

        result.version = parsed.version;
        migrate (parsed);
        if (contentOut != nullptr && parsed.version >= 3 && parsed.contentStatus == ContentStatus::ok)
            migrateSlewRecords (parsed);
        result.applied = applyParsed (parsed, inOut);
        result.status = parsed.version > kStateVersion ? LoadStatus::newer_version : LoadStatus::ok;

        // a content section belongs to version 3 and later; an older document has none (whatever a stray key says)
        result.content = parsed.version >= 3 ? parsed.contentStatus : ContentStatus::absent;
        if (contentOut != nullptr)
        {
            if (result.content == ContentStatus::ok)
            {
                if (parsed.version < 6)
                    for (auto& shape : parsed.content.lfoShapes)
                        migrateLfoSeam (shape, inOut);
                *contentOut = std::move (parsed.content);
            }
            else
                contentOut->clear();
        }
        return result;
    }
    catch (...) // std::bad_alloc while the content is read: nothing was applied yet
    {
        return LoadResult {};
    }
}
} // namespace

LoadResult loadState (const void* data, size_t size, ParamValues& inOut) noexcept
{
    return loadImpl (data, size, inOut, nullptr);
}

LoadResult loadStateWithContent (const void* data, size_t size, ParamValues& inOut, StateContent& contentInOut) noexcept
{
    return loadImpl (data, size, inOut, &contentInOut);
}

int migrateLegacyParam (const char* key, double value, ParamValues& inOut) noexcept
{
    if (key == nullptr || std::isnan (value))
        return 0;
    const int li = legacyIndex (key);
    if (li < 0)
        return 0;

    Parsed parsed;
    parsed.legacyValue[li] = value;
    parsed.legacyHas[li] = true;
    migrateV1ToV2 (parsed);
    return applyParsed (parsed, inOut);
}
} // namespace synthyboy
