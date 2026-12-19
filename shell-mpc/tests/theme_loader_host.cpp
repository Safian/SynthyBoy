// SynthyBoy - shell-mpc host test: minimal JSON parser and runtime theme token loader (theme_json.h, theme_loader.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <atomic>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <unistd.h>

#define SYNTHYBOY_THEME_NO_AUTOINIT
#include "../ui/tests/theme_test_helper.h"

namespace fs = std::filesystem;
namespace theme = synthyboy_mpc::ui::theme;
namespace json = synthyboy_mpc::ui::theme::json;

namespace
{

int g_fails = 0;

void check (bool ok, const std::string& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (! ok)
        ++g_fails;
}

bool nearF (float a, float b) { return std::fabs (a - b) <= 1.0e-6f; }

std::string readFileText (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
}

void writeFileText (const fs::path& p, const std::string& s)
{
    std::ofstream out (p, std::ios::binary | std::ios::trunc);
    out.write (s.data(), static_cast<std::streamsize> (s.size()));
}

void testJsonParser()
{
    {
        const char* sample = "\xEF\xBB\xBF{ \"a\": -12.5e1, \"b\": [true, false, null, \"hi\\n\\u0041\"], \"c\": {\"x\": 0} }";
        json::Doc doc;
        std::string err;
        const bool ok = json::parse (sample, std::strlen (sample), doc, err);
        check (ok && err.empty(), "json: parses BOM, object, array, escapes, bool, null, scientific number");
        const int aIdx = doc.find (0, "a");
        check (aIdx >= 0 && doc.nodes[static_cast<size_t> (aIdx)].type == json::Type::Number
                   && std::fabs (doc.nodes[static_cast<size_t> (aIdx)].number - (-125.0)) < 1e-9,
               "json: numeric value -12.5e1 == -125.0");
        const int bIdx = doc.find (0, "b");
        check (bIdx >= 0 && doc.nodes[static_cast<size_t> (bIdx)].type == json::Type::Array
                   && doc.nodes[static_cast<size_t> (bIdx)].count == 4,
               "json: array count is 4");
        int elem = bIdx >= 0 ? doc.nodes[static_cast<size_t> (bIdx)].first : -1;
        for (int i = 0; i < 3 && elem >= 0; ++i)
            elem = doc.nodes[static_cast<size_t> (elem)].next;
        check (elem >= 0 && doc.nodes[static_cast<size_t> (elem)].type == json::Type::String
                   && doc.text (doc.nodes[static_cast<size_t> (elem)].str) == "hi\nA",
               "json: string escapes \\n and \\u0041");
    }

    {
        const char* oldLocale = std::setlocale (LC_NUMERIC, nullptr);
        const std::string savedLocale = oldLocale ? oldLocale : "C";
        if (std::setlocale (LC_NUMERIC, "de_DE.UTF-8") != nullptr || std::setlocale (LC_NUMERIC, "C.UTF-8") != nullptr)
        {
            const char* numJson = "{\"x\": 1.25}";
            json::Doc doc;
            std::string err;
            const bool ok = json::parse (numJson, std::strlen (numJson), doc, err);
            const int xIdx = doc.find (0, "x");
            check (ok && xIdx >= 0 && std::fabs (doc.nodes[static_cast<size_t> (xIdx)].number - 1.25) < 1e-9,
                   "json: decimal point parsing is locale-independent");
            std::setlocale (LC_NUMERIC, savedLocale.c_str());
        }
    }

    for (const char* bad : { "", "{", "{\"a\":}", "{\"a\":01}", "{\"a\":1} trailing", "{\"a\":\"unterminated", "[1,]" })
    {
        json::Doc doc;
        std::string err;
        check (! json::parse (bad, std::strlen (bad), doc, err) && ! err.empty(),
               std::string ("json: rejects malformed input: ") + bad);
    }

    {
        std::string deep (70, '[');
        deep += std::string (70, ']');
        json::Doc doc;
        std::string err;
        check (! json::parse (deep.data(), deep.size(), doc, err) && ! err.empty(),
               "json: rejects nesting deeper than limit");
    }
}

void testPreloadZeroAndEnsureLoaded()
{
    check (theme::kNativeCanvas == 0u && nearF (theme::kPageTitleSize, 0.0f)
               && theme::kLook1.bg0 == 0u && theme::kLook2.bg0 == 0u && theme::kLook3.bg0 == 0u,
           "pre-load theme globals start zero-initialised before ensureLoaded");

    const fs::path repoDir = theme::findRepoComponentsDir();
    check (! repoDir.empty(), "ensureLoaded: repo components directory found");

    const fs::path tmp = fs::temp_directory_path() / ("sb-ensure-test-" + std::to_string (static_cast<long> (::getpid())));
    std::error_code ec;
    fs::remove_all (tmp, ec);
    fs::create_directories (tmp, ec);

    std::string failErr;
    check (! theme::ensureLoaded (tmp.string(), failErr) && ! failErr.empty() && theme::kNativeCanvas == 0u,
           "ensureLoaded fails cleanly before first load when files are missing");

    fs::copy_file (repoDir / "colors.json", tmp / "colors.json", fs::copy_options::overwrite_existing, ec);
    fs::copy_file (repoDir / "sizes.json", tmp / "sizes.json", fs::copy_options::overwrite_existing, ec);

    std::atomic<int> ready { 0 };
    bool ok1 = false, ok2 = false;
    std::string err1 = "stale1", err2 = "stale2";
    auto worker = [&] (bool& ok, std::string& err)
    {
        ready.fetch_add (1, std::memory_order_acq_rel);
        while (ready.load (std::memory_order_acquire) < 2)
            std::this_thread::yield();
        ok = theme::ensureLoaded (tmp.string(), err);
    };
    std::thread t1 (worker, std::ref (ok1), std::ref (err1));
    std::thread t2 (worker, std::ref (ok2), std::ref (err2));
    t1.join();
    t2.join();
    check (ok1 && ok2 && err1.empty() && err2.empty()
               && theme::kNativeCanvas == 0x090d19u && theme::kLook1.bg0 == 0x0b1026u,
           "two threads calling ensureLoaded concurrently both succeed and populate theme");

    fs::remove_all (tmp, ec);
    std::string errAfter = "stale";
    const bool cached1 = theme::ensureLoaded (tmp.string(), errAfter);
    const bool cached2 = theme::ensureLoaded ("/nonexistent/theme/dir", errAfter);
    check (cached1 && cached2 && errAfter.empty()
               && theme::kNativeCanvas == 0x090d19u && theme::kLook1.bg0 == 0x0b1026u,
           "subsequent ensureLoaded calls after success do not re-read files");
}

void testRepoTokensAndStability()
{
    const std::string repoComponents = theme::findRepoComponentsDir();
    check (! repoComponents.empty(), "repo components directory found");

    std::string err;
    check (theme::loadFromDir (repoComponents, err) && err.empty(), "loadFromDir succeeds on repository JSON");
    check (theme::kNativeCanvas == 0x090d19u, "kNativeCanvas == 0x090d19");
    check (nearF (theme::kPageTitleSize, 26.0f), "kPageTitleSize == 26.0f");
    check (nearF (theme::kStandardDialDiameter, 90.0f), "standard dial diameter loads from sizes.json");

    // Spot checks matching components/{colors,sizes}.json for all three looks.
    check (std::strcmp (theme::kLook1.name, "neon") == 0
               && theme::kLook1.bg0 == 0x0b1026u
               && theme::kLook1.q == 0xffc23du
               && theme::kLook1.flow[0] == 0x2ee6f0u
               && theme::kLook1.flow[3] == 0xff4fc3u
               && theme::kLook1.inst[4] == 0x5cff9du
               && theme::kLook1.src[7] == 0xff6f6fu
               && theme::kLook1.negative == 0xff5a7au
               && nearF (theme::kLook1.curve, 1.25f)
               && nearF (theme::kLook1.arcValue, 0.078f)
               && nearF (theme::kLook1.backGlow, 0.18f)
               && nearF (theme::kLook1.rBlock, 14.0f)
               && theme::kLook1.gap == 8 && theme::kLook1.pad == 12
               && theme::kLook1.waveViewSwitchMs == 220,
           "kLook1 (neon) spot checks match");
    {
        namespace sd = synthyboy_mpc::overlay::sdf;
        bool faces = true;
        for (const theme::Look* l : { &theme::kLook1, &theme::kLook2, &theme::kLook3 })
            faces = faces && l->faceTitle == sd::Face::bold && l->faceValue == sd::Face::bold && l->faceLabel == sd::Face::bold
                    && l->faceItem == sd::Face::bold && l->faceSmall == sd::Face::regular;
        check (faces, "type faces load from sizes.json for all three looks (bold, faceSmall regular)");
    }

    check (std::strcmp (theme::kLook2.name, "aurora") == 0
               && theme::kLook2.bg0 == 0x0a0f1eu
               && theme::kLook2.text == 0xe6ecf8u
               && theme::kLook2.flow[0] == 0x34d6c0u
               && theme::kLook2.src[3] == 0x6aa3ffu
               && theme::kLook2.env[1] == 0xf06a6au
               && nearF (theme::kLook2.curve, 1.0f)
               && nearF (theme::kLook2.hair, 0.8f)
               && nearF (theme::kLook2.arcValue, 0.062f)
               && nearF (theme::kLook2.backGlow, 0.0f)
               && nearF (theme::kLook2.rBlock, 12.0f)
               && nearF (theme::kLook2.rChip, 5.0f)
               && theme::kLook2.waveViewSwitchMs == 220,
           "kLook2 (aurora) spot checks match");

    check (std::strcmp (theme::kLook3.name, "plasma") == 0
               && theme::kLook3.bg0 == 0x120a1eu
               && theme::kLook3.keylineHi == 0x6a4cc0u
               && theme::kLook3.flow[2] == 0x2e8bffu
               && theme::kLook3.lfo[0] == 0x5cff9du
               && theme::kLook3.filter[0] == 0xff4fc3u
               && theme::kLook3.negative == 0xff4060u
               && nearF (theme::kLook3.curve, 1.5f)
               && nearF (theme::kLook3.curveHi, 2.4f)
               && nearF (theme::kLook3.arcMod, 0.052f)
               && nearF (theme::kLook3.frame, 1.5f)
               && nearF (theme::kLook3.backGlow, 0.3f)
               && nearF (theme::kLook3.rBlock, 16.0f)
               && nearF (theme::kLook3.rControl, 12.0f)
               && theme::kLook3.waveViewSwitchMs == 220,
           "kLook3 (plasma) spot checks match");

    theme::setLook (1);
    check (&theme::L() == &theme::kLook1, "address stability: &L() == &kLook1");
    theme::setLook (2);
    check (&theme::L() == &theme::kLook2, "address stability: &L() == &kLook2");
    theme::setLook (3);
    check (&theme::L() == &theme::kLook3, "address stability: &L() == &kLook3");
    theme::setLook (1);
}

void testFailureCases()
{
    const fs::path repoDir = theme::findRepoComponentsDir();
    const std::string validColors = readFileText (repoDir / "colors.json");
    const std::string validSizes = readFileText (repoDir / "sizes.json");

    const fs::path tmp = fs::temp_directory_path() / ("sb-theme-test-" + std::to_string (static_cast<long> (::getpid())));
    std::error_code ec;
    fs::remove_all (tmp, ec);
    fs::create_directories (tmp, ec);

    std::string err;

    // 1. Missing colors.json
    writeFileText (tmp / "sizes.json", validSizes);
    check (! theme::loadFromDir (tmp.string(), err) && err.find ("colors.json") != std::string::npos,
           "missing colors.json fails and names file: " + err);
    check (theme::kLook1.bg0 == 0x0b1026u && theme::kNativeCanvas == 0x090d19u,
           "failed load leaves already-loaded theme untouched");

    // 2. Missing sizes.json
    fs::remove (tmp / "sizes.json", ec);
    writeFileText (tmp / "colors.json", validColors);
    check (! theme::loadFromDir (tmp.string(), err) && err.find ("sizes.json") != std::string::npos,
           "missing sizes.json fails and names file: " + err);

    // 3. Broken colors.json
    writeFileText (tmp / "sizes.json", validSizes);
    writeFileText (tmp / "colors.json", "{ broken");
    check (! theme::loadFromDir (tmp.string(), err) && err.find ("colors.json") != std::string::npos,
           "broken colors.json fails and names file: " + err);

    // 4. Broken sizes.json
    writeFileText (tmp / "colors.json", validColors);
    writeFileText (tmp / "sizes.json", "{ broken");
    check (! theme::loadFromDir (tmp.string(), err) && err.find ("sizes.json") != std::string::npos,
           "broken sizes.json fails and names file: " + err);

    // 5. Missing single color token
    {
        std::string modded = validColors;
        const size_t pos = modded.find ("\"theme.aurora.q\"");
        if (pos != std::string::npos)
            modded.replace (pos, 16, "\"theme.aurora.x\"");
        writeFileText (tmp / "colors.json", modded);
        writeFileText (tmp / "sizes.json", validSizes);
        check (! theme::loadFromDir (tmp.string(), err)
                   && err.find ("colors.json") != std::string::npos
                   && err.find ("theme.aurora.q") != std::string::npos,
               "missing color token fails and names file + token: " + err);
    }

    // 6. Missing single size token
    {
        std::string modded = validSizes;
        const size_t pos = modded.find ("\"rBlock\": 16.0");
        if (pos != std::string::npos)
            modded.replace (pos, 8, "\"rOther\"");
        writeFileText (tmp / "colors.json", validColors);
        writeFileText (tmp / "sizes.json", modded);
        check (! theme::loadFromDir (tmp.string(), err)
                   && err.find ("sizes.json") != std::string::npos
                   && err.find ("theme.plasma.rBlock") != std::string::npos,
               "missing size token fails and names file + token: " + err);
    }

    // 7. Missing wave view integer token (last look: plasma)
    {
        std::string modded = validSizes;
        const size_t pos = modded.rfind ("\"waveViewSwitchMs\"");
        if (pos != std::string::npos)
            modded.replace (pos, 18, "\"waveViewSwitchOther\"");
        writeFileText (tmp / "colors.json", validColors);
        writeFileText (tmp / "sizes.json", modded);
        check (! theme::loadFromDir (tmp.string(), err)
                   && err.find ("sizes.json") != std::string::npos
                   && err.find ("theme.plasma.waveViewSwitchMs") != std::string::npos,
               "missing wave view int token fails and names file + token: " + err);
    }

    // 8. The list container token: required, "panel" or "popup", selected on success
    {
        namespace lc = synthyboy_mpc::listcontainer;
        const std::string token = "\"list.container\": \"popup\"";   // the committed default
        const size_t pos = validSizes.find (token);
        check (pos != std::string::npos, "the shipped sizes.json carries the token list.container (popup)");
        if (pos != std::string::npos)
        {
            writeFileText (tmp / "colors.json", validColors);
            for (const char* bad : { "\"list.container\": \"drawer\"", "\"list.container\": 1", "\"list.other\": \"popup\"" })
            {
                std::string modded = validSizes;
                modded.replace (pos, token.size(), bad);
                writeFileText (tmp / "sizes.json", modded);
                check (! theme::loadFromDir (tmp.string(), err) && err.find ("list.container") != std::string::npos,
                       std::string ("a missing or unknown list.container fails and names the token: ") + bad + " / " + err);
            }
            std::string panel = validSizes;
            panel.replace (pos, token.size(), "\"list.container\": \"panel\"");
            writeFileText (tmp / "sizes.json", panel);
            check (theme::loadFromDir (tmp.string(), err) && lc::kind() == lc::Kind::panel, "list.container panel selects the panel container: " + err);
            writeFileText (tmp / "sizes.json", validSizes);
            check (theme::loadFromDir (tmp.string(), err) && lc::kind() == lc::Kind::popup, "the shipped list.container (popup) selects the popup container: " + err);
        }
    }

    fs::remove_all (tmp, ec);
}

} // namespace

int main()
{
    testPreloadZeroAndEnsureLoaded();
    testJsonParser();
    testRepoTokensAndStability();
    testFailureCases();
    std::printf (g_fails == 0 ? "OK\n" : "%d FAILED\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
