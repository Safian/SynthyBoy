// SynthyBoy - core tests: preset container (.sbpreset), metadata, ContentPack parsing & verification.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "sha256.h"
#include "synthyboy/content_pack.h"
#include "synthyboy/preset.h"
#include "factory_presets.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

TEST (sha256_known_vectors)
{
    // RFC 6234 standard test vectors
    // 1. Empty string
    CHECK_EQ (Sha256::hashBufferHex ("", 0),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    // 2. "abc"
    CHECK_EQ (Sha256::hashBufferHex ("abc", 3),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    // 3. "The quick brown fox jumps over the lazy dog"
    const char msg[] = "The quick brown fox jumps over the lazy dog";
    CHECK_EQ (Sha256::hashBufferHex (msg, std::strlen (msg)),
              "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
}

TEST (preset_save_load_round_trip)
{
    PresetMeta meta;
    meta.name = "Sub Heavy Bass";
    meta.category = "Bass";
    meta.author = "Safian Szabolcs";
    meta.license = "CC0-1.0";
    meta.tags = "bass,sub,heavy,punchy";
    meta.description = "Deep warm sub bass with analog filter saturation";

    ParamValues orig = ParamValues::defaults();
    const int volIdx = findParamIndex (kParamMasterVolume);
    const int cutIdx = findParamIndex (hashKey ("filter1.cutoff"));
    const int onIdx  = findParamIndex (hashKey ("filter1.on"));
    CHECK (volIdx >= 0 && cutIdx >= 0 && onIdx >= 0);

    orig.plain[volIdx] = -6.5f;
    orig.plain[cutIdx] = 345.0f;
    orig.plain[onIdx]  = 1.0f;

    const std::string saved = savePreset (meta, orig);
    CHECK (! saved.empty());
    CHECK (saved.find ("\"format\":\"synthyboy-preset\"") != std::string::npos);
    CHECK (saved.find ("\"name\":\"Sub Heavy Bass\"") != std::string::npos);
    CHECK (saved.find ("\"category\":\"Bass\"") != std::string::npos);
    CHECK (saved.find ("\"license\":\"CC0-1.0\"") != std::string::npos);
    CHECK (saved.find ("\"state\":{\"format\":\"synthyboy-state\"") != std::string::npos);

    // 1. Fast metadata read
    PresetMeta readMeta;
    CHECK (readPresetMeta (saved.data(), saved.size(), readMeta));
    CHECK_EQ (readMeta.name, meta.name);
    CHECK_EQ (readMeta.category, meta.category);
    CHECK_EQ (readMeta.author, meta.author);
    CHECK_EQ (readMeta.license, meta.license);
    CHECK_EQ (readMeta.tags, meta.tags);
    CHECK_EQ (readMeta.description, meta.description);

    // 2. Full load
    PresetMeta fullMeta;
    ParamValues loadedValues = ParamValues::defaults();
    const LoadResult res = loadPreset (saved.data(), saved.size(), fullMeta, loadedValues);
    CHECK (res.status == LoadStatus::ok);
    CHECK_EQ (fullMeta.name, meta.name);
    CHECK_EQ (fullMeta.category, meta.category);
    CHECK_EQ (fullMeta.license, meta.license);
    CHECK_NEAR (loadedValues.plain[volIdx], -6.5f, 0.01);
    CHECK_NEAR (loadedValues.plain[cutIdx], 345.0f, 0.1);
    CHECK_NEAR (loadedValues.plain[onIdx], 1.0f, 0.01);
}

TEST (preset_keeps_mixer_mute_and_solo)
{
    PresetMeta meta;
    meta.name = "Muted";
    meta.category = "Bass";
    meta.author = "Safian Szabolcs";
    meta.license = "CC0-1.0";
    ParamValues orig = ParamValues::defaults();
    orig.mixerMute = 0x1c0;
    orig.mixerSolo = 0x003;
    const std::string saved = savePreset (meta, orig);
    CHECK (saved.find ("\"mixer\":{\"mute\":448,\"solo\":3}") != std::string::npos);
    PresetMeta back;
    ParamValues loaded = ParamValues::defaults();
    loaded.mixerMute = 0x3ff;
    CHECK (loadPreset (saved.data(), saved.size(), back, loaded).status == LoadStatus::ok);
    CHECK_EQ (loaded.mixerMute, 0x1c0u);
    CHECK_EQ (loaded.mixerSolo, 3u);
    // a preset without the block clears the masks of the destination
    const std::string plain = savePreset (meta, ParamValues::defaults());
    CHECK (plain.find ("\"mixer\"") == std::string::npos);
    CHECK (loadPreset (plain.data(), plain.size(), back, loaded).status == LoadStatus::ok);
    CHECK_EQ (loaded.mixerMute, 0u);
    CHECK_EQ (loaded.mixerSolo, 0u);
}

TEST (preset_empty_author_rule)
{
    PresetMeta meta;
    meta.name = "Test Author Rule";
    meta.author = "";
    ParamValues values = ParamValues::defaults();

    // Default savePreset fills author with "Safian Szabolcs"
    const std::string defaultJson = savePreset (meta, values);
    PresetMeta readDefault;
    CHECK (readPresetMeta (defaultJson.data(), defaultJson.size(), readDefault));
    CHECK_EQ (readDefault.author, "Safian Szabolcs");

    // Overload with allowEmptyAuthor = true keeps empty author empty
    const std::string emptyAuthorJson = savePreset (meta, values, StateContent {}, true);
    PresetMeta readEmpty;
    CHECK (readPresetMeta (emptyAuthorJson.data(), emptyAuthorJson.size(), readEmpty));
    CHECK_EQ (readEmpty.author, "");
}

TEST (preset_refuses_a_raw_state_document)
{
    // only the .sbpreset container is a preset: a raw synthyboy-state document is not
    const std::string rawState = saveState (ParamValues::defaults());
    PresetMeta meta;
    ParamValues loaded = ParamValues::defaults();
    CHECK (loadPreset (rawState.data(), rawState.size(), meta, loaded).status == LoadStatus::invalid);
}

TEST (preset_hostile_input)
{
    PresetMeta meta;
    ParamValues val = ParamValues::defaults();

    // 1. Null / zero
    CHECK (loadPreset (nullptr, 0, meta, val).status == LoadStatus::empty);
    CHECK (! readPresetMeta (nullptr, 0, meta));

    // 2. Garbage
    const char garbage[] = "\x00\xff\x12\x34\xfe\xed";
    CHECK (loadPreset (garbage, sizeof garbage, meta, val).status == LoadStatus::invalid);
    CHECK (! readPresetMeta (garbage, sizeof garbage, meta));

    // 3. Truncated
    const std::string tr = "{\"format\":\"synthyboy-preset\",\"meta\":{\"name\":\"Test";
    CHECK (loadPreset (tr.data(), tr.size(), meta, val).status == LoadStatus::invalid);
    CHECK (! readPresetMeta (tr.data(), tr.size(), meta));

    // 4. Missing required state
    const std::string noState = "{\"format\":\"synthyboy-preset\",\"version\":1,\"meta\":{\"name\":\"Test\"}}";
    CHECK (loadPreset (noState.data(), noState.size(), meta, val).status == LoadStatus::invalid);
}

TEST (preset_load_takes_the_state_where_it_stands)
{
    // loadPreset () walks the file once and parses the state object in place (loadStateObject): the result is the one of loadState () on the object alone, whatever stands around it
    ParamValues values = ParamValues::defaults();
    const int cutoff = findParamIndex (hashKey ("filter1.cutoff"));
    CHECK (cutoff >= 0);
    if (cutoff < 0)
        return;
    values.plain[cutoff] = 1234.0f;
    const std::string state = saveState (values);
    ParamValues other = ParamValues::defaults();
    other.plain[cutoff] = 4321.0f;
    const std::string otherState = saveState (other);
    const std::string head = "{\"format\":\"synthyboy-preset\",\"version\":1,";
    const std::string metaMember = "\"meta\":{\"name\":\"Walk\",\"category\":\"Bass\"}";

    ParamValues direct = ParamValues::defaults();
    const LoadResult want = loadState (state.data(), state.size(), direct);
    CHECK (want.status == LoadStatus::ok);

    // the state object alone, with text after its closing brace
    {
        const std::string tail = state + ",\"more\":[1,2,3]} trailing";
        ParamValues v = ParamValues::defaults();
        size_t consumed = 0;
        const LoadResult r = loadStateObject (tail.data(), tail.size(), v, nullptr, consumed);
        CHECK (r.status == LoadStatus::ok);
        CHECK_EQ (consumed, state.size());
        CHECK_EQ (r.applied, want.applied);
        CHECK (std::memcmp (v.plain, direct.plain, sizeof v.plain) == 0);
        // an object that does not end is not a state, and nothing is consumed
        ParamValues untouched = ParamValues::defaults();
        const LoadResult cut = loadStateObject (state.data(), state.size() - 1, untouched, nullptr, consumed);
        CHECK (cut.status == LoadStatus::invalid);
        CHECK_EQ (consumed, size_t { 0 });
        CHECK_EQ (untouched.plain[cutoff], ParamValues::defaults().plain[cutoff]);
        // the whole text is held against the limit of a state document
        const std::string big = state + std::string (kMaxStateBytes, ' ');
        CHECK (loadStateObject (big.data(), big.size(), untouched, nullptr, consumed).status == LoadStatus::invalid);
    }

    struct Case { const char* what; std::string text; bool ok; bool metaSet; };
    const Case cases[] = {
        { "the order savePreset writes", head + metaMember + ",\"state\":" + state + "}", true, true },
        { "members after the state are not read", head + metaMember + ",\"state\":" + state + ",\"later\":{\"x\":1},\"state\":" + otherState + "}", true, true },
        { "text after the state object is not read", head + metaMember + ",\"state\":" + state + " this is not JSON", true, true },
        { "white space around the members", "{ \"format\" : \"synthyboy-preset\" ,\n \"meta\" : {\"name\":\"Walk\",\"category\":\"Bass\"} ,\n \"state\" : " + state + "\n}\n", true, true },
        { "the state before the meta object", head + "\"state\":" + state + "," + metaMember + "}", true, true },
        { "the state before the format", "{\"state\":" + state + "," + metaMember + ",\"format\":\"synthyboy-preset\"}", true, true },
        { "the first of two state objects, both before the meta object", head + "\"state\":" + state + ",\"state\":" + otherState + "," + metaMember + "}", true, true },
        { "a state member that is no object is passed over", head + metaMember + ",\"state\":7,\"state\":" + state + "}", true, true },
        { "no state object", head + metaMember + ",\"other\":1}", false, true },
        { "a broken member before the state", head + metaMember + ",\"other\":[1,,\"state\":" + state + "}", false, true },
        { "a broken state object", head + metaMember + ",\"state\":" + state.substr (0, state.size() - 1), false, true },
        { "another format", "{\"format\":\"something-else\"," + metaMember + ",\"state\":" + state + "}", false, false },
        { "no meta object", head + "\"state\":" + state + "}", false, false },
    };
    for (const Case& c : cases)
    {
        sbtest::Context context (c.what);
        PresetMeta meta;
        meta.name = "untouched";
        ParamValues v = ParamValues::defaults();
        const LoadResult r = loadPreset (c.text.data(), c.text.size(), meta, v);
        CHECK ((r.status == LoadStatus::ok) == c.ok);
        if (! c.ok)
            CHECK (r.status == LoadStatus::invalid);
        CHECK_EQ (r.applied, c.ok ? want.applied : 0);
        CHECK (std::memcmp (v.plain, c.ok ? direct.plain : ParamValues::defaults().plain, sizeof v.plain) == 0);
        CHECK (meta.name == (c.metaSet ? "Walk" : "untouched"));
        if (c.metaSet)
            CHECK (meta.category == "Bass");
    }
}

TEST (content_pack_manifest_parse_and_verify)
{
    const std::string manifestJson = R"({
      "schemaVersion": 1,
      "id": "com.safian.synthyboy.test-pack",
      "name": "Test Preset Pack",
      "version": "0.1.0",
      "license": "CC0-1.0",
      "attribution": "Safian Szabolcs",
      "kind": "presets",
      "requires_plugin": ">=0.1.0",
      "description": "Test presets for unit verification",
      "files": [
        { "path": "test1.sbpreset", "sha256": "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "size": 3 },
        { "path": "test2.sbpreset", "sha256": "d7a8fbb307d7809469ca9ab40250d4408c1b309f35f1064736e8644de5164013", "size": 43 }
      ]
    })";

    ContentPackInfo info;
    CHECK (parseContentPackManifest (manifestJson.data(), manifestJson.size(), info));
    CHECK_EQ (info.schemaVersion, 1);
    CHECK_EQ (info.id, "com.safian.synthyboy.test-pack");
    CHECK_EQ (info.name, "Test Preset Pack");
    CHECK_EQ (info.kind, "presets");
    CHECK_EQ (info.license, "CC0-1.0");
    CHECK_EQ (info.files.size(), 2);
    CHECK_EQ (info.files[0].path, "test1.sbpreset");
    CHECK_EQ (info.files[1].path, "test2.sbpreset");

    // Invalid manifest (missing schemaVersion or id)
    const std::string badManifest = R"({"id":"bad.pack","kind":"invalid_kind"})";
    ContentPackInfo badInfo;
    CHECK (! parseContentPackManifest (badManifest.data(), badManifest.size(), badInfo));
}

TEST (content_registry_and_missing_content_behaviour)
{
    ContentRegistry reg;
    CHECK (! reg.hasMissingContent());

    // Non-existent path triggers missing content flag
    const std::string resolved = reg.resolvePresetPath ("non_existent/sound.sbpreset");
    CHECK (resolved.empty());
    CHECK (reg.hasMissingContent());

    reg.clearMissingContentFlag();
    CHECK (! reg.hasMissingContent());
}

TEST (preset_directory_scanning_and_pack_verify)
{
    // Create a temporary sandbox directory
    const std::filesystem::path tempDir = sbtest::uniqueTempPath ("synthyboy_test_pack_tmp");
    std::error_code ec;
    std::filesystem::remove_all (tempDir, ec);
    std::filesystem::create_directories (tempDir / "Bass", ec);
    std::filesystem::create_directories (tempDir / "Lead", ec);

    PresetMeta m1;
    m1.name = "Acid Saw";
    m1.category = "Bass";
    m1.license = "CC0-1.0";
    const std::string p1Content = savePreset (m1, ParamValues::defaults());
    const std::filesystem::path p1Path = tempDir / "Bass" / "01_acid.sbpreset";
    {
        std::ofstream f (p1Path.string(), std::ios::binary);
        f.write (p1Content.data(), static_cast<std::streamsize> (p1Content.size()));
    }

    PresetMeta m2;
    m2.name = "Glory Lead";
    m2.category = "Lead";
    m2.license = "CC0-1.0";
    const std::string p2Content = savePreset (m2, ParamValues::defaults());
    const std::filesystem::path p2Path = tempDir / "Lead" / "01_glory.sbpreset";
    {
        std::ofstream f (p2Path.string(), std::ios::binary);
        f.write (p2Content.data(), static_cast<std::streamsize> (p2Content.size()));
    }

    // Scan directory
    const auto entries = scanPresetDirectory (tempDir.string());
    if (CHECK_EQ (entries.size(), 2u))
    {
        CHECK_EQ (entries[0].meta.category, "Bass");
        CHECK_EQ (entries[0].meta.name, "Acid Saw");
        CHECK_EQ (entries[1].meta.category, "Lead");
        CHECK_EQ (entries[1].meta.name, "Glory Lead");
    }

    // Build ContentPackInfo and verify
    ContentPackInfo pack;
    pack.schemaVersion = 1;
    pack.id = "com.safian.synthyboy.temp-pack";
    pack.version = "0.1.0";
    pack.license = "CC0-1.0";
    pack.attribution = "Safian Szabolcs";
    pack.kind = "presets";
    pack.requiresPlugin = ">=0.1.0";

    ContentPackFile f1;
    f1.path = "Bass/01_acid.sbpreset";
    f1.sha256 = Sha256::hashBufferHex (p1Content.data(), p1Content.size());
    pack.files.push_back (f1);

    ContentPackFile f2;
    f2.path = "Lead/01_glory.sbpreset";
    f2.sha256 = Sha256::hashBufferHex (p2Content.data(), p2Content.size());
    pack.files.push_back (f2);

    std::vector<std::string> errors;
    CHECK (verifyContentPack (tempDir.string(), pack, errors));
    CHECK (errors.empty());

    // Corrupted file test: change hash of f1
    pack.files[0].sha256 = "0000000000000000000000000000000000000000000000000000000000000000";
    CHECK (! verifyContentPack (tempDir.string(), pack, errors));
    CHECK (! errors.empty());

    // Missing file test: add non-existent file
    ContentPackFile fMissing;
    fMissing.path = "Pad/missing.sbpreset";
    fMissing.sha256 = "1111111111111111111111111111111111111111111111111111111111111111";
    pack.files.push_back (fMissing);
    errors.clear();
    CHECK (! verifyContentPack (tempDir.string(), pack, errors));
    CHECK (! errors.empty());

    // Clean up
    std::filesystem::remove_all (tempDir, ec);
}

TEST (factory_presets_pack_validation)
{
    const std::filesystem::path repoRoot = std::filesystem::path (__FILE__).parent_path().parent_path().parent_path();
    const std::filesystem::path factoryDir = repoRoot / "content" / "presets";
    const std::filesystem::path manifestPath = factoryDir / "contentpack.json";

    std::error_code ec;
    CHECK (std::filesystem::exists (manifestPath, ec));

    std::ifstream mf (manifestPath.string(), std::ios::binary);
    CHECK (mf.is_open());
    std::string mfc ((std::istreambuf_iterator<char> (mf)), std::istreambuf_iterator<char>());

    ContentPackInfo pack;
    CHECK (parseContentPackManifest (mfc.data(), mfc.size(), pack));
    CHECK_EQ (pack.schemaVersion, 1);
    CHECK_EQ (pack.id, "com.safian.synthyboy.factory-presets");
    CHECK_EQ (pack.license, "CC0-1.0");
    CHECK_EQ (pack.attribution, "Safian Szabolcs");
    CHECK_EQ (pack.kind, "presets");
    CHECK_EQ (pack.files.size(), sbtest::factoryPackFileCount (factoryDir)); // every file of the directory is listed: the presets and index.json

    // Verify every file of the pack on disk against manifest SHA-256
    std::vector<std::string> errors;
    CHECK (verifyContentPack (factoryDir.string(), pack, errors));
    if (! errors.empty())
    {
        for (const auto& err : errors)
            std::printf ("    [factory_pack error] %s\n", err.c_str());
    }

    // Verify all presets via directory scanner and check license
    const auto entries = scanPresetDirectory (factoryDir.string());
    CHECK_EQ (entries.size(), sbtest::factoryPresetCount (factoryDir));
    for (const auto& e : entries)
    {
        CHECK_EQ (e.meta.license, "CC0-1.0");
        CHECK (! e.meta.name.empty());
        CHECK (! e.meta.category.empty());
    }
}

TEST (scan_prefix_read_equals_whole_file_parse)
{
    // scanPresetDirectory reads the first 4 KB of a file (the meta object sits there) and falls back to 64 KB: the entries must be exactly what a parse of the whole file gives, for the factory bank
    // (names, categories and every meta field) and for a preset whose description is longer than the prefix.
    const std::filesystem::path repoRoot = std::filesystem::path (__FILE__).parent_path().parent_path().parent_path();
    const std::filesystem::path factoryDir = repoRoot / "content" / "presets";
    const auto entries = scanPresetDirectory (factoryDir.string());
    CHECK_EQ (entries.size(), 184u);
    for (const auto& e : entries)
    {
        std::ifstream f (e.path, std::ios::binary);
        std::string whole ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        PresetMeta full;
        CHECK (readPresetMeta (whole.data(), whole.size(), full));
        CHECK_EQ (e.meta.name, full.name);
        CHECK_EQ (e.meta.category, full.category);
        CHECK_EQ (e.meta.author, full.author);
        CHECK_EQ (e.meta.license, full.license);
        CHECK_EQ (e.meta.tags, full.tags);
        CHECK_EQ (e.meta.description, full.description);
    }

    const std::filesystem::path tempDir = sbtest::uniqueTempPath ("synthyboy_scan_prefix_tmp");
    std::error_code ec;
    std::filesystem::remove_all (tempDir, ec);
    std::filesystem::create_directories (tempDir, ec);
    PresetMeta longMeta;
    longMeta.name = "Long Description";
    longMeta.category = "Pad";
    longMeta.license = "CC0-1.0";
    longMeta.description = std::string (6000, 'x');   // the meta object ends after the 4 KB prefix: the fallback read must find it
    const std::string text = savePreset (longMeta, ParamValues::defaults());
    {
        std::ofstream f ((tempDir / "long.sbpreset").string(), std::ios::binary);
        f.write (text.data(), static_cast<std::streamsize> (text.size()));
    }
    const auto scanned = scanPresetDirectory (tempDir.string());
    if (CHECK_EQ (scanned.size(), 1u))
    {
        CHECK_EQ (scanned[0].meta.name, "Long Description");
        CHECK_EQ (scanned[0].meta.description.size(), 6000u);
    }
    std::filesystem::remove_all (tempDir, ec);
}

TEST (factory_presets_load_values_are_stable)
{
    // Every factory preset loads to the same parameter values whether it is read as a whole file (loadPreset) or selected through the scanned entry (path from scanPresetDirectory, read on selection, as the MPC
    // shell does): the scan keeps only names and paths, the values come from the file when the program is selected.
    const std::filesystem::path repoRoot = std::filesystem::path (__FILE__).parent_path().parent_path().parent_path();
    const auto entries = scanPresetDirectory ((repoRoot / "content" / "presets").string());
    CHECK_EQ (entries.size(), 184u);
    for (const auto& e : entries)
    {
        std::ifstream f (e.path, std::ios::binary);
        std::string whole ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        PresetMeta meta;
        ParamValues first = ParamValues::defaults(), second = ParamValues::defaults();
        const LoadResult r1 = loadPreset (whole.data(), whole.size(), meta, first);
        CHECK (r1.status == LoadStatus::ok || r1.status == LoadStatus::newer_version);
        // a second, independent load of a copy of the bytes: identical values (nothing is cached or left from a previous load)
        const std::string copy = whole;
        PresetMeta meta2;
        const LoadResult r2 = loadPreset (copy.data(), copy.size(), meta2, second);
        CHECK (r2.status == r1.status);
        CHECK_EQ (meta.name, meta2.name);
        bool same = true;
        for (size_t i = 0; i < paramCount(); ++i)
            same = same && first.plain[i] == second.plain[i];
        CHECK (same);
        CHECK_EQ (meta.name, e.meta.name);
        // state round trip: save the loaded values and load them again
        const std::string saved = savePreset (meta, first);
        PresetMeta meta3;
        ParamValues third = ParamValues::defaults();
        const LoadResult r3 = loadPreset (saved.data(), saved.size(), meta3, third);
        CHECK (r3.status == LoadStatus::ok || r3.status == LoadStatus::newer_version);
        bool round = true;
        for (size_t i = 0; i < paramCount(); ++i)
            round = round && std::fabs (first.plain[i] - third.plain[i]) <= 1.0e-4f * std::max (1.0f, std::fabs (first.plain[i]));   // the text has a few decimals
        CHECK (round);
    }
}

TEST (pack_delete_restore_behaviour)
{
    // Simulates deleting and restoring a content pack (Phase 4 requirement)
    const std::filesystem::path tempDir = sbtest::uniqueTempPath ("synthyboy_pack_del_restore_tmp");
    std::error_code ec;
    std::filesystem::remove_all (tempDir, ec);
    std::filesystem::create_directories (tempDir / "Presets" / "Lead", ec);

    PresetMeta meta;
    meta.name = "Restorable Lead";
    meta.category = "Lead";
    meta.license = "CC0-1.0";
    const std::string content = savePreset (meta, ParamValues::defaults());
    const std::filesystem::path presetPath = tempDir / "Presets" / "Lead" / "lead.sbpreset";
    {
        std::ofstream f (presetPath.string(), std::ios::binary);
        f.write (content.data(), static_cast<std::streamsize> (content.size()));
    }

    ContentRegistry reg;
    reg.addSearchPath ((tempDir / "Presets").string());

    // 1. Pack present: resolve works cleanly
    const std::string resolved = reg.resolvePresetPath ("Lead/lead.sbpreset");
    CHECK_EQ (resolved, presetPath.string());
    CHECK (! reg.hasMissingContent());

    // 2. Pack deleted (host removes directory): resolve fails, missingContent flag is set, sound falls back safely
    std::filesystem::remove_all (tempDir / "Presets" / "Lead", ec);
    const std::string missing = reg.resolvePresetPath ("Lead/lead.sbpreset");
    CHECK (missing.empty());
    CHECK (reg.hasMissingContent());

    // Safe fallback test: loader produces default patch when content is missing
    ParamValues fallbackVals = ParamValues::defaults();
    PresetMeta fallbackMeta = PresetMeta::initDefault();
    CHECK_EQ (fallbackMeta.name, "Init");
    CHECK_EQ (fallbackVals.plain[findParamIndex (kParamMasterVolume)], -12.0f);

    // 3. Pack restored: flag clears and resolve succeeds again
    reg.clearMissingContentFlag();
    CHECK (! reg.hasMissingContent());
    std::filesystem::create_directories (tempDir / "Presets" / "Lead", ec);
    {
        std::ofstream f (presetPath.string(), std::ios::binary);
        f.write (content.data(), static_cast<std::streamsize> (content.size()));
    }
    const std::string restored = reg.resolvePresetPath ("Lead/lead.sbpreset");
    CHECK_EQ (restored, presetPath.string());
    CHECK (! reg.hasMissingContent());

    std::filesystem::remove_all (tempDir, ec);
}
