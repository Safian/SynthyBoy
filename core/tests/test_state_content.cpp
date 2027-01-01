// SynthyBoy - core tests: the state text: round trips of all keys,
// the additive `content` section (round trip, rejection, fuzz), presets with content, the factory presets.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "synthyboy/fx_types.h"
#include "synthyboy/preset.h"
#include "synthyboy/sequencer.h"
#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
bool sameValues (const ParamValues& a, const ParamValues& b)
{
    return std::memcmp (a.plain, b.plain, sizeof a.plain) == 0;
}

int indexOfKey (const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    return p != nullptr ? findParamIndex (p->id) : -1;
}

/** Every parameter of the table at a random value of its own range (new keys included), plus the exact extremes now and then. */
ParamValues randomValues (sbtest::Rng& rng)
{
    ParamValues v;
    for (size_t i = 0; i < paramCount(); ++i)
    {
        const auto& info = paramTable()[i];
        const uint32_t pick = rng.u32() % 8;
        const float u = pick == 0 ? 0.0f : (pick == 1 ? 1.0f : static_cast<float> (rng.uniform()));
        v.plain[i] = fromNormalised (info, u);
    }
    return v;
}

ContentPoint point (float x, float y, float power = 0.0f)
{
    ContentPoint p;
    p.x = x;
    p.y = y;
    p.power = power;
    return p;
}

ContentFileRef ref (const std::string& pack, const std::string& file, const std::string& name)
{
    ContentFileRef r;
    r.pack = pack;
    r.file = file;
    r.sha256 = std::string (64, 'a');
    r.name = name;
    return r;
}

StateContent fullContent()
{
    StateContent c;
    ContentWavetable w;
    w.osc = 2;
    w.ref = ref ("factory.wavetables", "tables/Gl\xc3\xbc" "he.sbwt", "Gl\xc3\xbc" "he \"quoted\" \\ / slash");
    w.author = "Safian Szabolcs";
    w.frames = 256;
    c.wavetables.push_back (w);
    ContentSample s;
    s.osc = 3;
    s.ref = ref ("user", "samples/kick.wav", "Kick");
    s.sampleRate = 48000;
    s.frames = 24000;
    s.channels = 2;
    s.slices = { 0.0f, 0.25f, 0.5f, 0.75f };
    c.samples.push_back (s);

    ContentLfoShape l;
    l.lfo = 9;
    l.name = "Wobble";
    l.smooth = true;
    l.loopPoint = 1;
    l.envelopeEndPhase = 0.999f;
    for (int i = 0; i < 5; ++i)
        l.points.push_back (point (static_cast<float> (i) / 4.0f, (i % 2) != 0 ? 1.0f : 0.0f, 0.5f * static_cast<float> (i) - 1.0f));
    l.points[1].modX = { true, "lfo2", 0.25f, -0.125f, "macro1", 0.5f };
    l.points[2].modY = { true, "mod_wheel", -0.5f };
    c.lfoShapes.push_back (l);
    ContentLfoShape l2 = l;
    l2.lfo = 1;
    l2.name = "Second";
    l2.loopPoint = -1;
    l2.points.resize (3);
    l2.points[2].x = 1.0f;
    l2.path = { point (0.9f, 0.1f, 0.5f), point (0.2f, 0.8f, 0.75f), point (0.4f, 0.0f, 0.25f) };
    l2.path[1].modY = { true, "lfo2", 0.5f };
    l2.pathClosed = true;
    c.lfoShapes.push_back (l2);

    c.velocityCurve = { point (0.0f, 0.0f), point (0.5f, 0.8f, 2.0f), point (1.0f, 1.0f) };
    c.noteCurve = { point (0.0f, 0.1f), point (1.0f, 0.9f) };
    c.shaperA = { point (0.0f, 0.0f), point (0.4f, 0.7f, -1.5f), point (1.0f, 0.9f) }; // B17: the X-Shaper curves
    c.shaperB = { point (0.0f, 0.0f), point (1.0f, 1.0f) };
    c.tuning.present = true;
    c.tuning.scl = "! test.scl\n12 tone\n 12\n!\n 100.0\n 200.0\n 300.0\n 400.0\n 500.0\n 600.0\n 700.0\n 800.0\n 900.0\n 1000.0\n 1100.0\n 2/1\n";
    c.tuning.hasKbm = true;
    c.tuning.kbm = "! map\n12\n0\n127\n60\n69\n440.0\n12\n";
    c.impulses.push_back (ref ("factory.impulses", "ir/hall.wav", "Hall"));
    ContentFilterDrawing drawing;
    drawing.filter = "filter1";
    drawing.graphs[1].gain = 0.25f;
    drawing.graphs[3].sections[7] = { 7, 0.1f, 0.2f, 0.3f, 1.0f };
    c.filterDrawings.push_back (drawing);
    c.filterDrawings.push_back ({ "fxfilter", {} });
    ContentModCurve mc; // B20: the per-connection modulation curves
    mc.slot = 7;
    mc.points = { point (0.0f, 0.0f), point (0.3f, 0.9f, -2.5f), point (1.0f, 0.2f) };
    c.modCurves.push_back (mc);
    mc.auxPoints = mc.points;
    mc.slot = 64;
    mc.points = { point (0.0f, 1.0f), point (1.0f, 0.0f) };
    c.modCurves.push_back (mc);
    c.arpSteps = { { 0, kStepAllKeys, 0.8f, 1.0f, true }, { 2, 12, 0.6f, 2.5f, false }, { 2, kStepFixedKey + 64, 0.6f, 1.0f, true, 0.25f, 0.5f, 0.125f, -0.5f, 1.0f } };
    c.seqSteps = { { 0, -7, 0.8f, 1.0f, true }, { 127, 48, 1.0f, 0.5f, true } };
    c.clip.enabled = true;
    c.clip.playbackMode = static_cast<int> (ContentClipPlayback::pendulum);
    c.clip.spanMode = static_cast<int> (ContentClipSpan::poly);
    c.clip.root = 48;
    c.clip.transpose = 12;
    c.clip.beatSync = false;
    c.clip.rate = 0.25f;
    c.clip.noteGate = false;
    c.clip.regionEndBeats = 4.0f;
    c.clip.notes.push_back ({ 0.0f, 0.5f, 0.75f, 60 });
    return c;
}

std::string stateText (const StateContent& c, const ParamValues& v = ParamValues::defaults())
{
    return saveState (v, c);
}
} // namespace

TEST (all_keys_round_trip_with_exact_floats)
{
    sbtest::Rng rng (2024);
    for (int round = 0; round < 40; ++round)
    {
        const auto v = randomValues (rng);
        const auto text = saveState (v);
        CHECK (text.size() < kMaxStateBytes);
        auto loaded = ParamValues::defaults();
        const auto r = loadState (text.data(), text.size(), loaded);
        int differing = 0;
        for (size_t i = 0; i < paramCount(); ++i)
            differing += constrainValue (paramTable()[i], v.plain[i]) != paramTable()[i].def ? 1 : 0;
        CHECK (r.status == LoadStatus::ok && r.applied == differing && r.content == ContentStatus::absent);
        for (size_t i = 0; i < paramCount(); ++i)
            if (loaded.plain[i] != constrainValue (paramTable()[i], v.plain[i]) )
            {
                CHECK (false);
                std::printf ("    %s: %.9g -> %.9g\n", paramTable()[i].key, static_cast<double> (v.plain[i]), static_cast<double> (loaded.plain[i]));
                break;
            }
        CHECK (saveState (loaded) == text); // byte stable
    }
}

TEST (content_round_trip_is_exact_and_byte_stable)
{
    const auto content = fullContent();
    CHECK (validateContent (content));
    sbtest::Rng rng (5);
    const auto v = randomValues (rng);
    const auto text = stateText (content, v);
    CHECK (text.find ("\"content\":{\"wavetables\":[{\"osc\":2,") != std::string::npos);
    CHECK (text.find ("\"version\":" + std::to_string (kStateVersion)) != std::string::npos);
    CHECK (text.size() < kMaxStateBytes);

    auto loaded = ParamValues::defaults();
    StateContent got;
    got.tuning.present = true; // stale content must be replaced
    const auto r = loadStateWithContent (text.data(), text.size(), loaded, got);
    CHECK (r.status == LoadStatus::ok && r.content == ContentStatus::ok && r.version == kStateVersion);
    CHECK (got == content);
    CHECK (stateText (got, loaded) == text);

    // loadState () takes the parameters and skips the section
    auto plain = ParamValues::defaults();
    const auto r2 = loadState (text.data(), text.size(), plain);
    CHECK (r2.status == LoadStatus::ok && r2.content == ContentStatus::ignored && sameValues (plain, loaded));

    // no content: the section is absent from the text, and a loaded document replaces (clears) the old content
    const auto bare = saveState (v);
    CHECK (bare.find ("content") == std::string::npos);
    CHECK (saveState (v, StateContent {}) == bare);
    StateContent stale = fullContent();
    const auto r3 = loadStateWithContent (bare.data(), bare.size(), loaded, stale);
    CHECK (r3.status == LoadStatus::ok && r3.content == ContentStatus::absent && stale.empty());

    // an invalid document leaves everything alone
    StateContent keep = fullContent();
    auto before = loaded;
    CHECK (loadStateWithContent ("{nonsense", 9, loaded, keep).status == LoadStatus::invalid);
    CHECK (keep == fullContent() && sameValues (before, loaded));
    CHECK (loadStateWithContent (nullptr, 0, loaded, keep).status == LoadStatus::empty && keep == fullContent());

    // strings with control characters, quotes and non-ASCII text survive; \u escapes decode to UTF-8
    StateContent odd;
    odd.impulses.push_back (ref ("p", "f", "c\"\\/ \xe2\x82\xac \xf0\x9f\x8e\xb9"));
    odd.tuning.present = true;
    odd.tuning.scl = std::string ("line\n\r\ttab\"quote\\ \xe2\x82\xac");
    const auto oddText = stateText (odd);
    StateContent oddBack;
    auto tmp = ParamValues::defaults();
    CHECK (loadStateWithContent (oddText.data(), oddText.size(), tmp, oddBack).content == ContentStatus::ok && oddBack == odd);
    const std::string escaped = "{\"format\":\"synthyboy-state\",\"version\":1,\"content\":{\"impulses\":[{\"pack\":\"p\",\"file\":\"f\",\"name\":\"\\u20ac\\u00e9\\ud800x\"}]}}";
    CHECK (loadStateWithContent (escaped.data(), escaped.size(), tmp, oddBack).content == ContentStatus::ok);
    CHECK (oddBack.impulses.size() == 1 && oddBack.impulses[0].name == "\xe2\x82\xac\xc3\xa9\xef\xbf\xbd" "x");
}

TEST (content_section_of_a_newer_version_is_read_and_key_order_is_free)
{
    const auto base = stateText (fullContent());
    StateContent got;
    auto v = ParamValues::defaults();

    const std::string versionTag = "\"version\":" + std::to_string (kStateVersion);
    std::string asNewer = base;
    asNewer.replace (asNewer.find (versionTag), versionTag.size(), "\"version\":" + std::to_string (kStateVersion + 1));
    const auto r4 = loadStateWithContent (asNewer.data(), asNewer.size(), v, got);
    CHECK (r4.status == LoadStatus::newer_version && r4.content == ContentStatus::ok && got == fullContent());

    // the key order of the document is free: version after content
    const std::string reordered = "{\"content\":{\"impulses\":[{\"pack\":\"p\",\"file\":\"f\"}]},\"params\":{\"master.volume\":-5},\"version\":1,\"format\":\"synthyboy-state\"}";
    const auto rr = loadStateWithContent (reordered.data(), reordered.size(), v, got);
    CHECK (rr.status == LoadStatus::ok && rr.content == ContentStatus::ok && got.impulses.size() == 1 && rr.applied == 1);
}

namespace
{
/** A state document with exactly this content text. */
LoadResult loadWithContentText (const std::string& content, StateContent& out, ParamValues& v)
{
    const std::string doc = "{\"format\":\"synthyboy-state\",\"version\":1,\"params\":{\"master.volume\":-7},\"content\":" + content + "}";
    return loadStateWithContent (doc.data(), doc.size(), v, out);
}

std::string pointsText (int n, double x0 = 0.0, double step = 0.0, double y = 0.5)
{
    std::string s = "[";
    for (int i = 0; i < n; ++i)
        s += std::string (i > 0 ? "," : "") + "{\"x\":" + std::to_string (x0 + step * i) + ",\"y\":" + std::to_string (y) + ",\"power\":0}";
    return s + "]";
}
} // namespace

TEST (content_that_breaks_a_cap_is_rejected_but_the_parameters_apply)
{
    const std::string h64 (64, 'f');
    const std::vector<std::string> bad = {
        "{\"wavetables\":[{\"osc\":5,\"pack\":\"p\",\"file\":\"f\"}]}",                                        // osc out of range (four oscillators)
        "{\"wavetables\":[{\"osc\":1},{\"osc\":1}]}",                                                           // osc twice
        "{\"wavetables\":[{\"osc\":1},{\"osc\":2},{\"osc\":3},{\"osc\":4},{\"osc\":1}]}",                         // too many
        "{\"wavetables\":[{\"osc\":\"1\"}]}",                                                                   // wrong type
        "{\"wavetables\":{\"osc\":1}}",                                                                         // wrong container
        "{\"wavetables\":[{\"osc\":1,\"file\":\"../../etc/passwd\"}]}",                                         // path traversal
        "{\"wavetables\":[{\"osc\":1,\"file\":\"/abs/path\"}]}",
        "{\"wavetables\":[{\"osc\":1,\"file\":\"c:\\\\x\"}]}",
        "{\"wavetables\":[{\"osc\":1,\"pack\":\"a\\\\b\"}]}",
        "{\"wavetables\":[{\"osc\":1,\"sha256\":\"abc\"}]}",                                                    // hash length
        "{\"wavetables\":[{\"osc\":1,\"sha256\":\"" + std::string (63, 'f') + "G\"}]}",                           // hash digit
        "{\"wavetables\":[{\"osc\":1,\"sha256\":\"" + std::string (64, 'F') + "\"}]}",                          // upper case
        "{\"wavetables\":[{\"osc\":1,\"name\":\"" + std::string (256, 'n') + "\"}]}",                           // string too long
        "{\"wavetables\":[{\"osc\":1,\"frames\":5000}]}",
        "{\"wavetables\":[{\"osc\":1.5}]}",
        "{\"samples\":[{\"osc\":1,\"channels\":3}]}",
        "{\"samples\":[{\"osc\":1,\"sample_rate\":-1}]}",
        "{\"samples\":[{\"osc\":1,\"slices\":[0.5,0.25]}]}",                                                   // not ascending
        "{\"samples\":[{\"osc\":1,\"slices\":[1.5]}]}",
        "{\"lfo_shapes\":[{\"lfo\":11,\"points\":" + pointsText (3, 0.0, 0.5) + "}]}",
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":" + pointsText (1) + "}]}",                                     // one point
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":" + pointsText (129, 0.0, 0.0) + "}]}",                         // 129 points
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":" + pointsText (3, 0.9, -0.4) + "}]}",                          // x descending
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":" + pointsText (3, 0.0, 0.5, 2.0) + "}]}",                      // y > 1
        "{\"lfo_shapes\":[{\"lfo\":1,\"loop_point\":9,\"points\":" + pointsText (3, 0.0, 0.5) + "}]}",
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":[{\"x\":0,\"y\":0,\"mod_x\":{\"source\":\"nope\",\"amount\":0.5}},{\"x\":1,\"y\":1}]}]}",
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":[{\"x\":0,\"y\":0,\"mod_y\":{\"source\":\"lfo1\",\"amount\":7}},{\"x\":1,\"y\":1}]}]}",
        "{\"lfo_shapes\":[{\"lfo\":1,\"points\":[{\"x\":1e999,\"y\":0},{\"x\":1,\"y\":1}]}]}",                  // not finite
        "{\"curves\":{\"velocity\":{\"points\":" + pointsText (65, 0.0, 0.0) + "}}}",                            // 65 points
        "{\"curves\":{\"note\":{\"points\":" + pointsText (1) + "}}}",
        "{\"tuning\":{\"scl\":\"" + std::string (kMaxTuningSclBytes + 1, 'x') + "\"}}",                         // scl too big
        "{\"tuning\":{\"scl\":\"x\",\"kbm\":\"" + std::string (kMaxTuningKbmBytes + 1, 'x') + "\"}}",           // kbm too big
        "{\"tuning\":{\"scl\":\"a\\u0001b\"}}",                                                                // control character
        "{\"tuning\":{\"scl\":5}}",
        "{\"impulses\":[{\"file\":\"a\"},{\"file\":\"b\"},{\"file\":\"c\"},{\"file\":\"d\"},{\"file\":\"e\"}]}",                                                   // 5 impulses
        "{\"filter_drawings\":[{\"filter\":\"filter3\"}]}",
        "{\"filter_drawings\":[{\"filter\":\"filter1\",\"graphs\":[{\"gain\":2}]}]}",
        "{\"filter_drawings\":[{\"filter\":\"filter1\",\"graphs\":[{\"sections\":[[8,0.5,0.5,0.5,0.5]]}]}]}",
        "{\"filter_drawings\":[{\"filter\":\"filter1\"},{\"filter\":\"filter1\"}]}",
        "{\"mod_curves\":[{\"slot\":0,\"points\":" + pointsText (3, 0.0, 0.5) + "}]}",                           // slot out of range
        "{\"mod_curves\":[{\"slot\":65,\"points\":" + pointsText (3, 0.0, 0.5) + "}]}",
        "{\"mod_curves\":[{\"slot\":3,\"points\":" + pointsText (3, 0.0, 0.5) + "},{\"slot\":3,\"points\":" + pointsText (3, 0.0, 0.5) + "}]}", // slot twice
        "{\"mod_curves\":[{\"slot\":3,\"points\":" + pointsText (1) + "}]}",                                      // one point
        "{\"mod_curves\":[{\"slot\":3,\"points\":" + pointsText (101, 0.0, 0.0) + "}]}",                          // 101 points
        "{\"mod_curves\":[{\"slot\":3,\"points\":" + pointsText (3, 0.9, -0.4) + "}]}",                           // x descending
        "{\"mod_curves\":[{\"slot\":3,\"points\":" + pointsText (3, 0.0, 0.5, 2.0) + "}]}",                       // y > 1
        "{\"mod_curves\":{\"slot\":3}}",                                                                      // wrong container
        "{\"mod_curves\":[{\"slot\":3,\"points\":[]}]}",                                                        // no points
        "[1,2,3]",                                                                                              // the section is not an object
        "\"text\"",
        "7",
    };

    int index = 0;
    for (const auto& content : bad)
    {
        StateContent out = fullContent();
        auto v = ParamValues::defaults();
        const auto r = loadWithContentText (content, out, v);
        const bool ok = CHECK (r.status == LoadStatus::ok) && CHECK (r.content == ContentStatus::rejected) && CHECK (out.empty())
                     && CHECK_EQ (v.plain[indexOfKey ("master.volume")], -7.0f);
        if (! ok)
            std::printf ("    case %d: %.80s\n", index, content.c_str());
        ++index;
    }

    // the same shapes without the fault are accepted (the cases above fail for the one reason each)
    const std::vector<std::string> good = {
        "{}", "{\"wavetables\":[]}", "{\"unknown\":{\"deep\":[1,2,{\"x\":null}]},\"impulses\":[{\"pack\":\"p\",\"file\":\"dir/f.wav\",\"extra\":true}]}",
        "{\"lfo_shapes\":[{\"lfo\":10,\"points\":" + pointsText (128, 0.0, 0.0) + "}]}",
        "{\"curves\":{\"velocity\":{\"points\":" + pointsText (64, 0.0, 0.0) + "}}}",
        "{\"mod_curves\":[{\"slot\":64,\"points\":" + pointsText (100, 0.0, 0.0) + "}]}",
        "{\"tuning\":{\"scl\":\"" + std::string (kMaxTuningSclBytes, 'x') + "\",\"kbm\":null}}",
        "{\"tuning\":{\"scl\":\"x\",\"kbm\":\"" + std::string (kMaxTuningKbmBytes, 'x') + "\"}}",
        "{\"wavetables\":[{\"osc\":1,\"sha256\":\"" + std::string (64, '0') + "\",\"frames\":4096}]}",
    };
    for (const auto& content : good)
    {
        StateContent out;
        auto v = ParamValues::defaults();
        const auto r = loadWithContentText (content, out, v);
        if (! (CHECK (r.status == LoadStatus::ok) && CHECK (r.content == ContentStatus::ok)))
            std::printf("    good case: %.80s\n", content.c_str());
        CHECK (validateContent (out));
    }

    // malformed JSON inside the section invalidates the document (nothing applied)
    for (const char* content : { "{\"impulses\":[{\"file\":\"a\"]}", "{\"wavetables\":[{\"osc\":01}]}", "{\"tuning\":{\"scl\":\"abc}}", "{\"a\":1,}", "{\"samples\":[{\"slices\":[1,2,]}]}" })
    {
        StateContent out = fullContent();
        auto v = ParamValues::defaults();
        const auto before = v;
        CHECK (loadWithContentText (content, out, v).status == LoadStatus::invalid);
        CHECK (sameValues (v, before) && out == fullContent());
    }

    // nesting: the deepest legal point modulation (7 levels) is fine, 100 levels in an unknown member are not
    const std::string deep = std::string ("{\"x\":") + std::string (100, '[') + std::string (100, ']') + "}";
    StateContent out;
    auto v = ParamValues::defaults();
    CHECK (loadWithContentText (deep, out, v).status == LoadStatus::invalid);
}

TEST (the_largest_legal_state_stays_below_the_limit)
{
    StateContent c;
    for (int lfo = 1; lfo <= 10; ++lfo)
    {
        ContentLfoShape l;
        l.lfo = lfo;
        l.name = std::string (255, 'n');
        for (int i = 0; i < kMaxLfoShapePoints; ++i)
        {
            ContentPoint p = point (static_cast<float> (i) / 127.0f, 0.123456789f, -19.987654f);
            p.modX = { true, "poly_aftertouch", -0.987654321f };
            p.modY = { true, "poly_aftertouch", 0.987654321f };
            l.points.push_back (p);
        }
        c.lfoShapes.push_back (l);
    }
    for (int osc = 1; osc <= 3; ++osc)
    {
        ContentSample s;
        s.osc = osc;
        s.ref = ref (std::string (255, 'p').c_str(), std::string (255, 'f').c_str(), std::string (255, 'n').c_str());
        for (int i = 0; i < kMaxSampleSlices; ++i)
            s.slices.push_back (static_cast<float> (i) / 128.0f + 0.0012345f);
        c.samples.push_back (s);
    }
    for (int slot = 1; slot <= kMaxContentModCurves; ++slot) // B20: every slot with a curve of the most points
    {
        ContentModCurve mc;
        mc.slot = slot;
        for (int i = 0; i < kMaxModCurvePoints; ++i)
            mc.points.push_back (point (static_cast<float> (i) / 99.0f, 0.123456789f, -19.987654f));
        mc.auxPoints = mc.points;
        c.modCurves.push_back (mc);
    }
    for (int osc = 1; osc <= 3; ++osc) // B16: every remap slot with the most points
        for (int slot = 1; slot <= kNumRemapSlots; ++slot)
        {
            ContentRemap r;
            r.osc = osc;
            r.slot = slot;
            r.name = std::string (255, 'n');
            for (int i = 0; i < kMaxRemapPoints; ++i)
                r.points.push_back (point (static_cast<float> (i) / 63.0f, 0.123456789f, -19.987654f));
            c.remaps.push_back (r);
        }
    c.tuning.present = true;
    c.tuning.scl = std::string (kMaxTuningSclBytes, '\n');
    c.tuning.hasKbm = true;
    c.tuning.kbm = std::string (kMaxTuningKbmBytes, '\t');
    CHECK (validateContent (c));
    sbtest::Rng rng (3);
    const auto text = stateText (c, randomValues (rng));
    std::printf ("    largest legal state: %zu bytes (limit %zu)\n", text.size(), kMaxStateBytes);
    CHECK (text.size() < kMaxStateBytes * 4 / 5); // Includes maximum main and auxiliary slot curves.
    auto v = ParamValues::defaults();
    StateContent back;
    CHECK (loadStateWithContent (text.data(), text.size(), v, back).content == ContentStatus::ok && back == c);

    // the same inside a preset file
    const auto preset = savePreset (PresetMeta::initDefault(), v, c);
    CHECK (preset.size() < kMaxStateBytes);
    PresetMeta meta;
    StateContent loaded;
    CHECK (loadPreset (preset.data(), preset.size(), meta, v, loaded).status == LoadStatus::ok && loaded == c);
}

TEST (content_fuzz_500_mutated_documents_never_crash)
{
    sbtest::Rng rng (0xf022);
    const std::string base = stateText (fullContent(), randomValues (rng));
    int invalid = 0, rejected = 0, accepted = 0;
    for (int n = 0; n < 500; ++n)
    {
        std::string doc = base;
        const int edits = 1 + static_cast<int>(rng.u32() % 6);
        for (int e = 0; e < edits && ! doc.empty(); ++e)
        {
            // the section is the interesting part: aim most edits at it
            const size_t contentAt = doc.find ("\"content\"");
            const size_t lo = (rng.u32() % 4 != 0 && contentAt != std::string::npos) ? contentAt : 0;
            const size_t pos = lo + rng.u32() % (doc.size() - lo);
            switch (rng.u32() % 8)
            {
                case 0: doc[pos] = static_cast<char> (rng.u32() & 0xff); break;
                case 1: doc.erase (pos, 1 + rng.u32() % 16); break;
                case 2: doc.insert (pos, 1, "{}[],:\"\\0-e.tfn"[rng.u32() % 15]); break;
                case 3: doc.resize (pos); break;
                case 4: doc.insert (pos, doc.substr (lo, 1 + rng.u32() % 64)); break;
                case 5: doc[pos] = static_cast<char> ('0' + rng.u32() % 10); break;
                case 6: doc.insert (pos, "\\u00"); break;
                default: doc.insert (pos, std::string (1 + rng.u32() % 12, "[{\""[rng.u32() % 3])); break;
            }
        }

        auto v = ParamValues::defaults();
        v.plain[indexOfKey ("master.volume")] = -33.0f;
        const auto before = v;
        StateContent sentinel = fullContent();
        StateContent content = sentinel;
        const auto r = loadStateWithContent (doc.data(), doc.size(), v, content);

        // the plain loader must reach the same verdict about the same bytes
        auto v2 = before;
        const auto r2 = loadState (doc.data(), doc.size(), v2);
        const bool same = CHECK (r.status == r2.status) && CHECK_EQ (r.applied, r2.applied) && CHECK (sameValues (v, v2));
        if (! same)
        {
            std::printf ("    mutant %d disagrees\n", n);
            continue;
        }

        if (r.status == LoadStatus::invalid || r.status == LoadStatus::empty)
        {
            CHECK (sameValues (v, before) && content == sentinel);
            ++invalid;
        }
        else
        {
            CHECK (validateContent (content));
            for (size_t i = 0; i < paramCount(); ++i)
                CHECK (v.plain[i] >= paramTable()[i].min && v.plain[i] <= paramTable()[i].max);
            if (r.content == ContentStatus::rejected || r.content == ContentStatus::absent)
                CHECK (content.empty());
            rejected += r.content == ContentStatus::rejected ? 1 : 0;
            ++accepted;
        }
    }
    std::printf ("    500 mutants: %d invalid, %d accepted (%d with rejected content)\n", invalid, accepted, rejected);
    CHECK (invalid > 0 && accepted > 0);

    // truncation at every length of a small document, and a long run of random bytes
    const std::string small = stateText (fullContent());
    for (size_t len = 0; len < small.size(); len += 7)
    {
        auto v = ParamValues::defaults();
        StateContent c;
        const auto r = loadStateWithContent (small.data(), len, v, c);
        CHECK (r.status == LoadStatus::invalid || r.status == LoadStatus::empty);
    }
    for (int n = 0; n < 50; ++n)
    {
        std::string junk (1 + rng.u32() % 4000, ' ');
        for (auto& ch : junk)
            ch = static_cast<char> (rng.u32());
        auto v = ParamValues::defaults();
        StateContent c;
        CHECK (loadStateWithContent (junk.data(), junk.size(), v, c).status == LoadStatus::invalid);
    }
}

TEST (preset_with_content_round_trips_and_factory_presets_load)
{
    const auto content = fullContent();
    sbtest::Rng rng (11);
    const auto v = randomValues (rng);
    PresetMeta meta = PresetMeta::initDefault();
    meta.name = "With content";
    const auto text = savePreset (meta, v, content);
    CHECK (text.compare (0, 40, "{\"format\":\"synthyboy-preset\",\"version\":1") == 0);

    PresetMeta metaBack;
    auto back = ParamValues::defaults();
    StateContent contentBack;
    const auto r = loadPreset (text.data(), text.size(), metaBack, back, contentBack);
    CHECK (r.status == LoadStatus::ok && r.content == ContentStatus::ok && contentBack == content && metaBack.name == "With content");
    CHECK (savePreset (metaBack, back, contentBack) == text);

    // without content: the plain overloads are unchanged
    const auto plain = savePreset (meta, v);
    CHECK (plain.find ("\"content\"") == std::string::npos);
    CHECK (loadPreset (plain.data(), plain.size(), metaBack, back).status == LoadStatus::ok);
    CHECK (readPresetMeta (text.data(), text.size(), metaBack) && metaBack.name == "With content");

    // the factory presets (.sbpreset version 1 holding a state of the current version, only the keys that differ from the default) load completely
    const std::filesystem::path root = std::filesystem::path (__FILE__).parent_path().parent_path().parent_path();
    int count = 0;
    std::error_code ec;
    if (std::filesystem::exists (root / "content" / "presets", ec))
        for (const auto& entry : std::filesystem::recursive_directory_iterator (root / "content" / "presets", ec))
        {
            if (entry.path().extension() != ".sbpreset")
                continue;
            std::ifstream in (entry.path(), std::ios::binary);
            const std::string doc ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
            auto garbage = randomValues (rng);
            StateContent c = fullContent();
            PresetMeta m;
            const auto fr = loadPreset (doc.data(), doc.size(), m, garbage, c);
            const bool hasContent = doc.find ("\"content\":") != std::string::npos;
            const bool ok = CHECK (fr.status == LoadStatus::ok) && CHECK_EQ (fr.version, kStateVersion) && CHECK (fr.applied > 0 && fr.applied < static_cast<int> (paramCount()))
                         && CHECK (hasContent ? fr.content == ContentStatus::ok : (fr.content == ContentStatus::absent && c.empty())) && CHECK (! m.name.empty());
            if (! ok)
                std::printf ("    %s\n", entry.path().string().c_str());

            ++count;
        }
    CHECK (count > 0);
}

TEST(external_matrix_target_round_trip_and_validation)
{
    StateContent c; c.externalTargets.push_back({3,2,7,"plug","Target synth","Cutoff"});
    c.externalTargets.push_back({5,4,11,"A16","drum","Tuning"});
    c.externalTargets.push_back({7,129,1,"local","SynthyBoy #1 session-node-gen","Volume"});
    CHECK(validateContent(c)); CHECK(!c.empty());
    ParamValues v=ParamValues::defaults(); auto text=saveState(v,c); StateContent back;
    CHECK(loadStateWithContent(text.data(),text.size(),v,back).content==ContentStatus::ok);
    CHECK(back==c); CHECK(back.externalTarget(3)!=nullptr); CHECK(back.externalTarget(0)==nullptr);
    c.externalTargets.push_back(c.externalTargets[0]); CHECK(!validateContent(c));
    c.externalTargets.pop_back(); c.externalTargets[0].target="A17"; CHECK(!validateContent(c));
}

TEST (arpeggiator_settings_follow_their_modulation)
{
    const ParamValues v = ParamValues::defaults();
    const seq::Config still = seq::configOf (v.plain);
    const auto with = [&] (const char* key, float share)
    {
        float d[seq::kNumModulated] = {};
        const int index = findParamIndex (hashKey (key));
        for (int i = 0; i < seq::kNumModulated; ++i)
            if (seq::modulatedParams()[i] == index)
                d[i] = share;
        return seq::configOf (v.plain, d);
    };
    CHECK (still.gate == 100.0f && with ("seq.gate", 0.5f).gate == 150.0f && with ("seq.gate", 2.0f).gate == 200.0f);
    CHECK (with ("seq.rate_beat", 5.8f).note == still.note + 6);
    // RANGE 0 .. 8 has nine equal parts (measured): 20, 30, 60 and 100 % of the range
    CHECK (with ("seq.range", 1.6f).range == 1 && with ("seq.range", 2.4f).range == 2 && with ("seq.range", 4.8f).range == 5 && with ("seq.range", 8.0f).range == 8);
    // the rate knob: 8 Hz lies at 0.4167, 28.33 % of the range further is 0.7 = 36 ms
    CHECK (std::abs (1000.0f / with ("seq.rate", 0.28333f * std::log2 (250.0f)).rateHz - 36.0f) < 0.05f);
}

TEST (arp_launch_retrig_round_trips_and_adopts_seq_start)
{
    StateContent def;
    CHECK (def.arp.launchRetrig == true);
    def.arp.enabled = true;
    StateContent off = def;
    off.arp.launchRetrig = false;
    CHECK (! (def == off));

    const auto textDef = saveState (ParamValues::defaults(), def);
    const auto textOff = saveState (ParamValues::defaults(), off);
    CHECK (textDef.find ("\"launch_retrig\"") == std::string::npos);
    CHECK (textOff.find ("\"launch_retrig\":false") != std::string::npos);

    const int startIdx = indexOfKey ("seq.start");
    auto vDef = ParamValues::defaults();
    StateContent outDef;
    CHECK (loadStateWithContent (textDef.data(), textDef.size(), vDef, outDef).content == ContentStatus::ok);
    CHECK_EQ (static_cast<int> (std::lround (vDef.plain[startIdx])), static_cast<int> (seq::kStartGrid));

    auto vOff = ParamValues::defaults();
    StateContent outOff;
    CHECK (loadStateWithContent (textOff.data(), textOff.size(), vOff, outOff).content == ContentStatus::ok);
    CHECK_EQ (static_cast<int> (std::lround (vOff.plain[startIdx])), static_cast<int> (seq::kStartSong));

    std::string explicitTrue = textOff;
    const size_t pos = explicitTrue.find ("\"launch_retrig\":false");
    explicitTrue.replace (pos, 21, "\"launch_retrig\":true");
    auto vTrue = ParamValues::defaults();
    StateContent outTrue;
    CHECK (loadStateWithContent (explicitTrue.data(), explicitTrue.size(), vTrue, outTrue).content == ContentStatus::ok);
    CHECK_EQ (static_cast<int> (std::lround (vTrue.plain[startIdx])), static_cast<int> (seq::kStartGrid));
}
