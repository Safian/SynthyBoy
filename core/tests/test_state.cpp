// SynthyBoy - core tests: state save / load (round trip, determinism, hostile input).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
bool sameValues (const ParamValues& a, const ParamValues& b)
{
    return std::memcmp (a.plain, b.plain, sizeof a.plain) == 0 && a.mixerMute == b.mixerMute && a.mixerSolo == b.mixerSolo;
}

LoadResult load (const std::string& s, ParamValues& v)
{
    return loadState (s.data(), s.size(), v);
}

ParamValues randomValues (sbtest::Rng& rng)
{
    ParamValues v;
    for (size_t i = 0; i < paramCount(); ++i)
    {
        const auto& info = paramTable()[i];
        v.plain[i] = constrainValue (info, info.min + static_cast<float> (rng.uniform()) * (info.max - info.min));
    }
    return v;
}

int indexOf (uint32_t id)
{
    return findParamIndex (id);
}

const size_t kVolume = static_cast<size_t> (indexOf (kParamMasterVolume));
const size_t kWavetable = static_cast<size_t> (indexOf (hashKey ("osc1.wavetable")));
const size_t kCutoff = static_cast<size_t> (indexOf (hashKey ("filter1.cutoff")));
const size_t kFilterOn = static_cast<size_t> (indexOf (hashKey ("filter1.on")));

/** Three parameters with values that differ from their defaults: a loader that touches nothing leaves them alone. */
ParamValues marker()
{
    ParamValues v = ParamValues::defaults();
    v.plain[kVolume] = -33.0f;
    v.plain[kWavetable] = 0.0f;
    v.plain[kCutoff] = 1234.5f;
    v.plain[kFilterOn] = 0.0f;
    return v;
}

static_assert (kStateVersion == 6, "the literal documents of this file carry the current version");
const char* kValid = "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-20,\"osc1.wavetable\":0,\"filter1.cutoff\":500}}";
} // namespace

TEST (state_save_format_is_exact_and_deterministic)
{
    // the defaults are the empty difference
    const auto v = ParamValues::defaults();
    const auto s = saveState (v);
    CHECK (s == "{\"format\":\"synthyboy-state\",\"version\":" + std::to_string (kStateVersion) + ",\"params\":{}}");
    CHECK (saveState (v) == s);

    // every parameter that is not at its default is written, in table order, as "%.9g", nothing else
    sbtest::Rng rng (7);
    const auto r = randomValues (rng);
    const auto t = saveState (r);
    CHECK (t.find (' ') == std::string::npos && t.find ('\n') == std::string::npos);
    size_t pos = 0;
    size_t written = 0;
    for (size_t i = 0; i < paramCount(); ++i)
    {
        const std::string needle = std::string ("\"") + paramTable()[i].key + "\":";
        const size_t at = t.find (needle, pos);
        if (r.plain[i] == paramTable()[i].def)
            continue; // a default has no key (the count below)
        ++written;
        if (! CHECK (at != std::string::npos && at >= pos))
        {
            std::printf ("    %s out of order\n", paramTable()[i].key);
            break;
        }
        pos = at;
    }
    const size_t open = t.find ("\"params\":{") + 10;
    size_t keys = 0;
    for (size_t at = t.find ("\":", open); at != std::string::npos; at = t.find ("\":", at + 2))
        ++keys;
    CHECK_EQ (keys, written); // nothing but the differing parameters is written (randomValues has no mixer block)
    std::printf ("    random state: %zu bytes, %zu of %zu parameters differ from the default\n", t.size(), written, paramCount());

    // out-of-range / NaN input is sanitised on save: a NaN is the default (no key), the cutoff is clamped
    ParamValues bad = v;
    bad.plain[kVolume] = std::nanf ("");
    bad.plain[kCutoff] = 1.0e30f;
    const auto sanitised = saveState (bad);
    CHECK (sanitised.find ("master.volume") == std::string::npos);
    CHECK (sanitised.find ("\"filter1.cutoff\":20000}") != std::string::npos);
}

TEST (state_defaults_round_trip_to_an_empty_difference_and_non_defaults_survive)
{
    // no parameter default is a value the writer would change (so a default never gets a key)
    for (size_t i = 0; i < paramCount(); ++i)
        CHECK (constrainValue (paramTable()[i], paramTable()[i].def) == paramTable()[i].def);

    // defaults -> text -> values: the defaults again, nothing applied
    ParamValues loaded = marker();
    const auto r = load (saveState (ParamValues::defaults()), loaded);
    CHECK (r.status == LoadStatus::ok && r.applied == 0 && sameValues (loaded, ParamValues::defaults()));

    // one parameter off its default: exactly that key is written and it survives, the others are the defaults
    ParamValues one = ParamValues::defaults();
    one.plain[kCutoff] = 1234.5f;
    const auto s = saveState (one);
    CHECK (s.find ("\"filter1.cutoff\":1234.5}") != std::string::npos);
    CHECK (s.find ("master.volume") == std::string::npos);
    ParamValues back = marker();
    CHECK (load (s, back).applied == 1 && sameValues (back, one));

    // a value that is set back to the default leaves the document again
    one.plain[kCutoff] = paramTable()[kCutoff].def;
    CHECK (saveState (one) == saveState (ParamValues::defaults()));
}

TEST (state_round_trip)
{
    sbtest::Rng rng (1);
    for (int i = 0; i < 2000; ++i)
    {
        const auto v = randomValues (rng);
        const auto s = saveState (v);

        ParamValues loaded = marker();
        const auto r = load (s, loaded);
        CHECK (r.status == LoadStatus::ok);
        int differing = 0;
        for (size_t p = 0; p < paramCount(); ++p)
            differing += v.plain[p] != paramTable()[p].def ? 1 : 0;
        CHECK_EQ (r.applied, differing); // only the keys that differ from the default are in the document
        CHECK_EQ (r.version, kStateVersion);
        if (! CHECK (sameValues (v, loaded)))
        {
            std::printf ("    %s\n", s.c_str());
            break;
        }
        // byte for byte: save (load (save (x))) == save (x)
        CHECK (saveState (loaded) == s);
    }
}

TEST (state_mixer_masks)
{
    // no masks: no block, so the document is the same bytes as before the masks existed
    const ParamValues clean = ParamValues::defaults();
    CHECK (saveState (clean).find ("\"mixer\"") == std::string::npos);

    ParamValues v = ParamValues::defaults();
    v.mixerMute = 0x201; // Osc 1 and Master
    v.mixerSolo = 0x008; // Osc 4
    const auto s = saveState (v);
    const std::string tail = "},\"mixer\":{\"mute\":513,\"solo\":8}}";
    CHECK (s.size() > tail.size() && s.compare (s.size() - tail.size(), tail.size(), tail) == 0);
    ParamValues loaded = marker();
    loaded.mixerMute = 0x3ff; // what the engine had: the load replaces it
    CHECK (load (s, loaded).status == LoadStatus::ok);
    CHECK_EQ (loaded.mixerMute, 513u);
    CHECK_EQ (loaded.mixerSolo, 8u);
    CHECK (saveState (loaded) == s);

    // a document without the block clears the masks of the destination
    ParamValues dirty = ParamValues::defaults();
    dirty.mixerMute = 5; dirty.mixerSolo = 6;
    CHECK (load (saveState (clean), dirty).status == LoadStatus::ok);
    CHECK_EQ (dirty.mixerMute, 0u);
    CHECK_EQ (dirty.mixerSolo, 0u);

    // bits above the ten strips are masked off on save and on load
    ParamValues wide = ParamValues::defaults();
    wide.mixerMute = 0xfffffc01u;
    wide.mixerSolo = 0x400u;   // only an out-of-range bit: nothing is soloed
    CHECK (saveState (wide).find ("\"mixer\":{\"mute\":1,\"solo\":0}") != std::string::npos);
    ParamValues w2 = ParamValues::defaults();
    const std::string hand = "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{},\"mixer\":{\"mute\":4294967295,\"solo\":1025,\"other\":[1,2]}}";
    CHECK (load (hand, w2).status == LoadStatus::ok);
    CHECK_EQ (w2.mixerMute, 0x3ffu);
    CHECK_EQ (w2.mixerSolo, 1u);
    // not a mask (fractional, huge, text, null): nothing muted, and the document still loads
    for (const char* bad : { "1.5", "1e30", "\"x\"", "null" })
    {
        ParamValues w3 = ParamValues::defaults();
        w3.mixerMute = 7;
        const std::string doc = std::string ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{},\"mixer\":{\"mute\":") + bad + ",\"solo\":2}}";
        CHECK (load (doc, w3).status == LoadStatus::ok);
        CHECK_EQ (w3.mixerMute, 0u);
        CHECK_EQ (w3.mixerSolo, 2u);
    }
    // a broken block makes the document invalid and leaves the values alone
    ParamValues w4 = marker();
    w4.mixerMute = 9;
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{},\"mixer\":{\"mute\":1,}}", w4).status == LoadStatus::invalid);
    CHECK_EQ (w4.mixerMute, 9u);
}

TEST (state_empty_input)
{
    ParamValues v = marker();
    const auto before = v;
    CHECK (loadState (nullptr, 0, v).status == LoadStatus::empty);
    CHECK (loadState ("x", 0, v).status == LoadStatus::empty);
    CHECK (loadState (nullptr, 5, v).status == LoadStatus::invalid);
    CHECK (load (" ", v).status == LoadStatus::invalid);
    CHECK (sameValues (v, before));
}

TEST (state_random_bytes_are_rejected)
{
    sbtest::Rng rng (99);
    for (int round = 0; round < 3; ++round)
    {
        std::vector<unsigned char> junk (kMaxStateBytes);
        for (auto& b : junk)
            b = static_cast<unsigned char> (rng.u32());
        ParamValues v = marker();
        const auto before = v;
        CHECK (loadState (junk.data(), junk.size(), v).status == LoadStatus::invalid);
        CHECK (sameValues (v, before));
    }
}

TEST (state_truncated_documents)
{
    const std::string docs[] = {
        kValid,
        saveState (ParamValues::defaults()),
        "  {\"extra\":{\"a\":[1,2,{\"b\":null}],\"c\":\"x\\u0041\\n\"},\"format\":\"synthyboy-state\",\"version\":6,"
        "\"params\":{\"master.volume\":-20.5,\"osc1.wavetable\":0,\"filter1.cutoff\":5e2,\"unknown\":true}}\n"
    };
    for (const auto& doc : docs)
    {
        // every length of the short documents, every 11th (and the last 80) of the large one
        const size_t stride = doc.size() > 4096 ? 11 : 1;
        for (size_t len = 0; len <= doc.size(); len += (doc.size() - len <= 80 ? 1 : stride))
        {
            ParamValues v = marker();
            const auto before = v;
            const auto r = loadState (doc.data(), len, v);
            // only the complete document (or one that is complete up to trailing white space) may load
            const bool complete = len == doc.size() || doc.find_first_not_of (" \n\r\t", len) == std::string::npos;
            if (len == 0)
            {
                CHECK (r.status == LoadStatus::empty && sameValues (v, before));
            }
            else if (complete)
            {
                CHECK (r.status == LoadStatus::ok);
            }
            else if (! CHECK (r.status == LoadStatus::invalid && sameValues (v, before)))
            {
                std::printf ("    len %zu of %zu\n", len, doc.size());
                break;
            }
        }
    }
}

TEST (state_trailing_content)
{
    ParamValues v = marker();
    CHECK (load (std::string (kValid) + "  \n", v).status == LoadStatus::ok);
    v = marker();
    CHECK (load (std::string (kValid) + "x", v).status == LoadStatus::invalid);
    CHECK (load (std::string (kValid) + "{}", v).status == LoadStatus::invalid);
    CHECK (load (std::string ("\xEF\xBB\xBF") + kValid, v).status == LoadStatus::ok);
}

TEST (state_future_version)
{
    ParamValues v = marker();
    const auto r = load ("{\"format\":\"synthyboy-state\",\"version\":7,\"newThing\":{\"x\":[1,2,3]},"
                         "\"params\":{\"master.volume\":-6,\"brandNew\":3,\"filter1.cutoff\":1000,\"gain\":4}}", v);
    CHECK (r.status == LoadStatus::newer_version);
    CHECK_EQ (r.version, 7);
    CHECK_EQ (r.applied, 2);
    CHECK (v.plain[kVolume] == constrainValue (paramTable()[kVolume], -6.0f)); // applied (the key "gain" is unknown)
    CHECK (v.plain[kWavetable] == paramTable()[kWavetable].def);               // missing key is the default
    CHECK (v.plain[kCutoff] == 1000.0f);

    // version number sanity
    const char* badVersions[] = { "0", "-1", "1.5", "\"1\"", "null", "1e999", "2e9", "true", "[1]" };
    for (const char* bv : badVersions)
    {
        ParamValues w = marker();
        const auto before = w;
        const std::string doc = std::string ("{\"format\":\"synthyboy-state\",\"version\":") + bv + ",\"params\":{\"master.volume\":-6}}";
        if (! CHECK (load (doc, w).status == LoadStatus::invalid && sameValues (w, before)))
            std::printf ("    version %s\n", bv);
    }
}

TEST (state_format_and_version_are_required)
{
    ParamValues v = marker();
    const auto before = v;
    const char* docs[] = {
        "{}",
        "{\"version\":6,\"params\":{\"master.volume\":-6}}",
        "{\"format\":\"synthyboy-state\",\"params\":{\"master.volume\":-6}}",
        "{\"format\":\"other\",\"version\":6,\"params\":{\"master.volume\":-6}}",
        "{\"format\":1,\"version\":6,\"params\":{\"master.volume\":-6}}",
        "{\"format\":\"synthyboy-statex\",\"version\":6}",
        "[]", "null", "\"synthyboy-state\"", "42",
    };
    for (const char* d : docs)
        if (! CHECK (load (d, v).status == LoadStatus::invalid && sameValues (v, before)))
            std::printf ("    %s\n", d);

    // no params object at all is fine
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6}", v).status == LoadStatus::ok);
    CHECK (sameValues (v, ParamValues::defaults()));
    // key order does not matter
    CHECK (load ("{\"params\":{\"master.volume\":-6},\"version\":6,\"format\":\"synthyboy-state\"}", v).status == LoadStatus::ok);
    CHECK (v.plain[kVolume] == constrainValue (paramTable()[kVolume], -6.0f));
}

TEST (state_nan_inf_and_huge_numbers)
{
    auto doc = [] (const std::string& value) { return "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":" + value + "}}"; };
    const auto& gain = paramTable()[kVolume];

    // not JSON numbers -> the document is invalid and nothing changes
    for (const char* bad : { "NaN", "nan", "Infinity", "-Infinity", "inf", "+1", ".5", "1.", "01", "0x10", "--1", "1e", "1e+" })
    {
        ParamValues v = marker();
        const auto before = v;
        if (! CHECK (load (doc (bad), v).status == LoadStatus::invalid && sameValues (v, before)))
            std::printf ("    %s\n", bad);
    }

    // valid but out of range / overflowing numbers are clamped
    struct Case { std::string text; float expected; };
    const Case cases[] = {
        { "1e999", gain.max }, { "-1e999", gain.min }, { "1e308", gain.max }, { "-1e308", gain.min },
        { "99999999999999999999999999999999999999999999", gain.max }, { "1" + std::string (400, '0'), gain.max },
        { "-1" + std::string (400, '0'), gain.min }, { "7", gain.max }, { "-61", gain.min }, { "6", 6.0f },
        { "-60", -60.0f }, { "0.0000" + std::string (400, '0') + "1", 0.0f }, { "1e-999", 0.0f },
    };
    for (const auto& c : cases)
    {
        ParamValues v = marker();
        const auto r = load (doc (c.text), v);
        const bool ok = CHECK (r.status == LoadStatus::ok) && CHECK_NEAR (v.plain[kVolume], c.expected, 1e-4);
        if (! ok)
            std::printf ("    value %.40s -> %.9g\n", c.text.c_str(), static_cast<double> (v.plain[kVolume]));
        CHECK (std::isfinite (v.plain[kVolume]));
    }

    // stepped values snap
    ParamValues v = marker();
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"osc1.wavetable\":0.4}}", v).status == LoadStatus::ok && v.plain[kWavetable] == 0.0f);
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"osc1.wavetable\":0.6}}", v).status == LoadStatus::ok && v.plain[kWavetable] == 1.0f);
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"osc1.wavetable\":5}}", v).status == LoadStatus::ok && v.plain[kWavetable] == 5.0f);
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"osc1.wavetable\":99}}", v).status == LoadStatus::ok && v.plain[kWavetable] == static_cast<float> (kNumWavetableChoices - 1));
    CHECK (load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"osc1.wavetable\":-5}}", v).status == LoadStatus::ok && v.plain[kWavetable] == 0.0f);
}

TEST (state_duplicate_unknown_and_wrongly_typed_keys)
{
    ParamValues v = marker();
    auto r = load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-10,\"master.volume\":-20,\"filter1.cutoff\":300}}", v);
    CHECK (r.status == LoadStatus::ok && r.applied == 2);
    CHECK (v.plain[kVolume] == constrainValue (paramTable()[kVolume], -20.0f) && v.plain[kCutoff] == 300.0f);

    // duplicate top-level keys: the last wins; unknown keys of any shape are skipped
    v = marker();
    r = load ("{\"format\":\"x\",\"format\":\"synthyboy-state\",\"version\":6,\"version\":6,\"junk\":[{},[],\"s\",null,true,false,-1.5e3],"
              "\"params\":{\"master.volume\":-6},\"params\":{\"filter1.cutoff\":400,\"other\":{\"a\":{}}}}", v);
    CHECK (r.status == LoadStatus::ok && r.applied == 2);
    CHECK (v.plain[kVolume] == constrainValue (paramTable()[kVolume], -6.0f) && v.plain[kCutoff] == 400.0f);

    // known key with a non-number value: skipped (not applied, not counted: the parameter is at its default)
    v = marker();
    r = load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":\"loud\",\"osc1.wavetable\":null,\"filter1.cutoff\":[1]}}", v);
    CHECK (r.status == LoadStatus::ok && r.applied == 0 && sameValues (v, ParamValues::defaults()));

    // escaped key names still match
    v = marker();
    r = load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"\\u006daster.volume\":-6,\"filter1.cut\\u006ff\\u0066\":300}}", v);
    CHECK (r.status == LoadStatus::ok && r.applied == 2 && v.plain[kCutoff] == 300.0f);

    // over-long keys do not alias a known key
    v = marker();
    r = load ("{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"" + std::string (500, 'a') + "master.volume\":-6}}", v);
    CHECK (r.status == LoadStatus::ok && r.applied == 0);
}

TEST (state_syntax_errors_leave_values_untouched)
{
    const char* docs[] = {
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6,}}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6 \"filter1.cutoff\":3}}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{gain:-6}}",
        "{'format':'synthyboy-state','version':2}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6},}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.vol\x01ume\":-6}}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6,\"x\":\"\\q\"}}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6,\"x\":\"\\u12\"}}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6,\"x\":tru}}",
        "{\"format\":\"synthyboy-state\",\"version\":6,\"params\":{\"master.volume\":-6,\"x\":[1 2]}}",
    };
    for (const char* d : docs)
    {
        ParamValues v = marker();
        const auto before = v;
        if (! CHECK (load (d, v).status == LoadStatus::invalid && sameValues (v, before)))
            std::printf ("    %s\n", d);
    }
}

TEST (state_nesting_and_size_limits)
{
    auto withExtra = [] (const std::string& extra) { return "{\"format\":\"synthyboy-state\",\"version\":6,\"x\":" + extra + "}"; };
    ParamValues v = marker();
    CHECK (load (withExtra (std::string (6, '[') + std::string (6, ']')), v).status == LoadStatus::ok);
    CHECK (load (withExtra (std::string (100, '[') + std::string (100, ']')), v).status == LoadStatus::invalid);
    CHECK (load (std::string (kMaxStateBytes, '['), v).status == LoadStatus::invalid);
    CHECK (load (std::string (kMaxStateBytes / 2, '{'), v).status == LoadStatus::invalid);

    // exactly the limit loads, one more byte does not
    std::string doc = kValid;
    doc.resize (kMaxStateBytes, ' ');
    CHECK (load (doc, v).status == LoadStatus::ok);
    doc.push_back (' ');
    v = marker();
    CHECK (load (doc, v).status == LoadStatus::invalid && sameValues (v, marker()));

    // long strings / many members are fine and bounded
    std::string many = "{\"format\":\"synthyboy-state\",\"version\":6,\"x\":[";
    for (int i = 0; i < 50000; ++i)
        many += i ? ",\"abc\"" : "\"abc\"";
    many += "]}";
    CHECK (load (many, v).status == LoadStatus::ok);
}

TEST (state_mutated_documents_never_crash)
{
    sbtest::Rng rng (2024);
    const std::string base = kValid;
    const std::string alphabet = "{}[]\",:-.e0123456789tfn\\u";
    for (int i = 0; i < 40000; ++i)
    {
        std::string doc = base;
        const int edits = 1 + static_cast<int> (rng.u32() % 4);
        for (int e = 0; e < edits; ++e)
        {
            const size_t pos = rng.u32() % doc.size();
            switch (rng.u32() % 3)
            {
                case 0: doc[pos] = static_cast<char> (rng.u32()); break;
                case 1: doc.erase (pos, 1 + rng.u32() % 4); break;
                default: doc.insert (pos, 1, alphabet[rng.u32() % alphabet.size()]); break;
            }
            if (doc.empty())
                doc = "{";
        }
        ParamValues v = marker();
        const auto before = v;
        const auto r = loadState (doc.data(), doc.size(), v);
        if (r.status == LoadStatus::ok || r.status == LoadStatus::newer_version)
        {
            for (size_t p = 0; p < paramCount(); ++p)
                CHECK (std::isfinite (v.plain[p]) && v.plain[p] >= paramTable()[p].min && v.plain[p] <= paramTable()[p].max);
        }
        else
        {
            CHECK (sameValues (v, before));
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// only the current version is read
// ---------------------------------------------------------------------------------------------------------------------

TEST (state_older_versions_are_refused)
{
    for (int ver = 1; ver < kStateVersion; ++ver)
    {
        ParamValues v = marker();
        const auto before = v;
        const std::string doc = "{\"format\":\"synthyboy-state\",\"version\":" + std::to_string (ver) + ",\"params\":{\"master.volume\":-6,\"gain\":-3,\"cutoff\":500}}";
        const auto r = load (doc, v);
        CHECK (r.status == LoadStatus::invalid && r.applied == 0 && sameValues (v, before));
    }
    // the three keys of the first format are plain unknown keys now
    ParamValues v = marker();
    const auto r = load ("{\"format\":\"synthyboy-state\",\"version\":" + std::to_string (kStateVersion) + ",\"params\":{\"gain\":-3,\"waveform\":1,\"cutoff\":500}}", v);
    CHECK (r.status == LoadStatus::ok && r.applied == 0 && sameValues (v, ParamValues::defaults()));
}

TEST (state_large_documents_are_bounded)
{
    // the whole table is about 20 KiB; many times that (all keys duplicated in unknown objects) is still parsed in bounded time
    const std::string base = saveState (ParamValues::defaults());
    std::string big = base.substr (0, base.size() - 1) + ",\"extra\":[";
    while (big.size() < kMaxStateBytes - 4096)
        big += "{\"a\":[1,2,3,\"" + std::string (200, 'x') + "\"]},";
    big += "0]}";
    ParamValues v = marker();
    CHECK (big.size() <= kMaxStateBytes);
    CHECK (load (big, v).status == LoadStatus::ok);
    CHECK_EQ (v.plain[kVolume], -12.0f);
    big.resize (kMaxStateBytes + 1, ' ');
    v = marker();
    CHECK (load (big, v).status == LoadStatus::invalid && sameValues (v, marker()));
}
