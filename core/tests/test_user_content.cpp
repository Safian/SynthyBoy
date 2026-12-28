// SynthyBoy - tests of the user content library: the content store, references with SHA-256, the Missing Files logic, root notes, WAV helpers,
// the sample preview, the JSON item library and the library item formats.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "synthyboy/sampleosc/sample_data.h"
#include "synthyboy/state.h"
#include "synthyboy/user_content.h"
#include "test_runner.h"

using namespace synthyboy;
namespace fs = std::filesystem;

namespace
{
constexpr double kPi = 3.14159265358979323846;

/** A fresh temp directory per call. */
std::string tempDir (const char* name)
{
    const fs::path p = sbtest::uniqueTempPath (std::string ("sb_test_user_content_") + name);
    std::error_code ec;
    fs::remove_all (p, ec);
    fs::create_directories (p, ec);
    return p.string();
}

std::vector<float> sine (double freq, double seconds, int sr = 48000)
{
    std::vector<float> v (static_cast<size_t> (seconds * sr));
    for (size_t i = 0; i < v.size(); ++i)
        v[i] = 0.8f * static_cast<float> (std::sin (2.0 * kPi * freq * static_cast<double> (i) / sr));
    return v;
}

std::vector<uint8_t> wav16 (const std::vector<float>& v, int sr = 48000) { return encodeWav (v.data(), nullptr, v.size(), sr, 16); }

/** Clicks at the given positions (fractions) over silence: onsets for the Auto slices. */
std::vector<float> clicks (size_t n, std::initializer_list<double> at)
{
    std::vector<float> v (n, 0.0f);
    for (double a : at)
        for (size_t k = 0; k < 2400 && static_cast<size_t> (a * static_cast<double> (n)) + k < n; ++k)
            v[static_cast<size_t> (a * static_cast<double> (n)) + k] = 0.9f * static_cast<float> (std::sin (0.2 * static_cast<double> (k))) * (1.0f - static_cast<float> (k) / 2400.0f);
    return v;
}
} // namespace

TEST (content_store_writes_and_reads_with_sha_references)
{
    UserContentStore store (tempDir ("store"));
    const auto bytes = wav16 (sine (440.0, 0.1));
    ContentFileRef ref;
    CHECK (store.addFile (ContentKind::sample, "Pad C3.flac", bytes, ref));
    CHECK_EQ (ref.pack, std::string (kPackSamples));
    CHECK_EQ (ref.name, std::string ("Pad C3"));
    CHECK_EQ (ref.sha256.size(), static_cast<size_t> (64));
    CHECK (ref.file.size() > 12 && ref.file[12] == '/' && ref.file.find ("Pad C3.wav") != std::string::npos); // <sha12>/<stem>.wav keeps the note suffix

    std::vector<uint8_t> back;
    CHECK (store.readFile (ref, back));
    CHECK (back == bytes);

    // the same bytes share a directory but keep distinct file names
    ContentFileRef again;
    CHECK (store.addFile (ContentKind::sample, "Other name.wav", bytes, again));
    CHECK_EQ (again.file.substr (0, 12), ref.file.substr (0, 12));
    CHECK (again.file != ref.file);
    CHECK (store.readFile (again, back) && back == bytes);

    // the SHA-256 of the reference is verified: a flipped byte on disk is refused
    const fs::path onDisk = fs::path (store.rootDirectory()) / "samples" / ref.file;
    {
        std::fstream f (onDisk, std::ios::in | std::ios::out | std::ios::binary);
        f.seekp (60);
        f.put (static_cast<char> (0x55));
    }
    CHECK (! store.readFile (ref, back));
    ContentFileRef noHash = ref;
    noHash.sha256.clear();
    CHECK (store.readFile (noHash, back)); // without a hash the file is read as it is
    CHECK (back != bytes && back.size() == bytes.size());
    CHECK (store.addFile (ContentKind::sample, "Pad C3.flac", bytes, again));
    CHECK (again.tie() == ref.tie());
    CHECK (store.readFile (ref, back) && back == bytes);

    // references cannot leave the store
    ContentFileRef bad = ref;
    bad.file = "../../etc/passwd";
    CHECK (! store.readFile (bad, back));
    bad.pack = "..";
    bad.file = "x.wav";
    CHECK (! store.readFile (bad, back));

    // an embedded file is stored in its own pack
    ContentFileRef embedded;
    CHECK (store.addFile (ContentKind::wavetable, "Embedded", wav16 (sine (200.0, 0.05)), embedded, true));
    CHECK_EQ (embedded.pack, std::string (kPackEmbedded));
    CHECK (store.readFile (embedded, back));
}

TEST (reimport_restores_the_original_instrument_and_each_missing_or_damaged_sample)
{
    const std::string dir = tempDir ("instrument_repair");
    UserContentStore store (dir);
    const auto low = wav16 (sine (220.0, 0.02));
    const auto high = wav16 (sine (440.0, 0.02));
    const std::string sfz = "<region> sample=Low/tone.wav hikey=59\n<region> sample=High/tone.wav lokey=60\n";
    const std::vector<std::string> paths { "Low/tone.wav", "High/tone.wav" };
    const auto originalSources = [&] (const std::string& path, std::vector<uint8_t>& out)
    {
        out = path == paths.front() ? low : high;
        return true;
    };
    ContentFileRef ref;
    CHECK (store.addInstrument ("Piano.sfz", sfz, paths, originalSources, ref));
    const std::string folder = fs::path (ref.file).parent_path().generic_string() + "/";
    const fs::path instrumentDir = fs::path (store.rootDirectory()) / "instruments" / folder;
    CHECK (fs::remove (instrumentDir / paths[0]));
    {
        std::fstream f (instrumentDir / paths[1], std::ios::in | std::ios::out | std::ios::binary);
        f.seekp (60);
        const char original = static_cast<char> (high[60]);
        f.put (static_cast<char> (original ^ 1));
    }
    const auto partialSources = [&] (const std::string& path, std::vector<uint8_t>& out)
    {
        return path == paths.front() && originalSources (path, out);
    };
    ContentFileRef again = ref;
    CHECK (! store.addInstrument ("Piano.sfz", sfz, paths, partialSources, again));
    CHECK (again.tie() == ref.tie());
    CHECK (! fs::exists (instrumentDir / paths[0]));
    std::vector<uint8_t> back;
    CHECK (store.readFile (ref, back));
    CHECK_EQ (std::string (back.begin(), back.end()), sfz);

    CHECK (store.addInstrument ("Piano.sfz", sfz, paths, originalSources, again));
    CHECK (again.tie() == ref.tie());
    CHECK (store.readFile (ref, back));
    CHECK_EQ (std::string (back.begin(), back.end()), sfz);
    CHECK (store.readFile ({ ref.pack, folder + paths[0], {}, {} }, back) && back == low);
    CHECK (store.readFile ({ ref.pack, folder + paths[1], {}, {} }, back) && back == high);
    fs::remove_all (dir);
}

TEST (state_keeps_the_references_and_the_missing_files_logic_resolves_them)
{
    UserContentStore store (tempDir ("missing"));
    ContentFileRef tableRef, sampleRef, irRef;
    const auto table = wav16 (std::vector<float> (2048 * 3, 0.25f));
    CHECK (store.addFile (ContentKind::wavetable, "Three", table, tableRef));
    CHECK (store.addFile (ContentKind::sample, "Hit F2.wav", wav16 (sine (220.0, 0.2)), sampleRef));
    CHECK (store.addFile (ContentKind::impulse, "Room", wav16 (sine (50.0, 0.2)), irRef));

    StateContent content;
    CHECK (attachStoredWavetable (content, 2, tableRef, store, "Me"));
    ParamValues values = ParamValues::defaults();
    CHECK (attachStoredSample (content, &values, 3, sampleRef, store));
    attachImpulse (content, irRef);
    CHECK_EQ (content.wavetables[0].frames, 3);
    CHECK_EQ (content.samples[0].frames, static_cast<int> (0.2 * 48000));
    const ParamInfo* root = findParamByKey ("osc3.sample.root");
    CHECK (root != nullptr);
    CHECK_EQ (values.plain[static_cast<size_t> (findParamIndex (root->id))], 53.0f); // F2 = 53 (C3 = 60)
    CHECK (validateContent (content));

    // save -> load keeps the references, nothing is missing
    const std::string text = saveState (values, content);
    ParamValues loaded = ParamValues::defaults();
    StateContent loadedContent;
    CHECK (loadStateWithContent (text.data(), text.size(), loaded, loadedContent).status == LoadStatus::ok);
    CHECK (loadedContent == content);
    CHECK (findMissingContent (loadedContent, store).empty());

    // the file of the sample disappears, the table changes on disk
    CHECK (fs::remove (fs::path (store.rootDirectory()) / "samples" / sampleRef.file));
    {
        std::fstream f (fs::path (store.rootDirectory()) / "wavetables" / tableRef.file, std::ios::in | std::ios::out | std::ios::binary);
        f.seekp (80);
        f.put (static_cast<char> (0x33));
    }
    const auto missing = findMissingContent (loadedContent, store);
    CHECK_EQ (missing.size(), static_cast<size_t> (2));
    for (const auto& m : missing)
    {
        if (m.kind == ContentKind::sample)
        {
            CHECK_EQ (m.reason, MissingReason::notFound);
            CHECK_EQ (m.osc, 3);
        }
        if (m.kind == ContentKind::wavetable)
            CHECK_EQ (m.reason, MissingReason::hashMismatch);
    }

    // locating the wrong file is refused (the preset has a hash), the right one relinks, "accept" takes another
    const auto sampleItem = std::find_if (missing.begin(), missing.end(), [] (const MissingContent& m) { return m.kind == ContentKind::sample; });
    CHECK (sampleItem != missing.end());
    CHECK (! relinkMissing (loadedContent, *sampleItem, wav16 (sine (330.0, 0.2)), "Wrong.wav", store, false));
    CHECK (relinkMissing (loadedContent, *sampleItem, wav16 (sine (220.0, 0.2)), "Hit F2.wav", store, false));
    CHECK (relinkMissing (loadedContent, *std::find_if (missing.begin(), missing.end(), [] (const MissingContent& m) { return m.kind == ContentKind::wavetable; }),
                          wav16 (std::vector<float> (2048, 0.1f)), "Other.wav", store, true));
    CHECK (findMissingContent (loadedContent, store).empty());

    // "remove" drops the reference
    CHECK (fs::remove (fs::path (store.rootDirectory()) / "impulses" / loadedContent.impulses[0].file));
    const auto gone = findMissingContent (loadedContent, store);
    CHECK_EQ (gone.size(), static_cast<size_t> (1));
    dropMissing (loadedContent, gone[0]);
    CHECK (loadedContent.impulses.empty());
    CHECK (findMissingContent (loadedContent, store).empty());

    // several impulses: the numbers (convolve.ir = Preset IR n) stay when one in front goes, also through the state text
    CHECK (store.addFile (ContentKind::impulse, "Room", wav16 (sine (50.0, 0.2)), irRef));
    attachImpulse (loadedContent, irRef, 0);
    attachImpulse (loadedContent, irRef, 2);
    CHECK_EQ (loadedContent.impulses.size(), static_cast<size_t> (3));
    detachImpulse (loadedContent, 0);
    const std::string gapText = saveState (values, loadedContent);
    StateContent gap;
    CHECK (loadStateWithContent (gapText.data(), gapText.size(), loaded, gap).status == LoadStatus::ok);
    CHECK (gap == loadedContent);
    CHECK (findMissingContent (gap, store).empty());
    CHECK (gap.impulses.size() == 3 && gap.impulses[0].file.empty() && gap.impulses[2].file == irRef.file);
    detachImpulse (gap, 2);
    CHECK (gap.impulses.empty());
}

TEST (root_note_comes_from_the_file_name_or_the_wav_chunk)
{
    SampleFacts facts;
    const auto plain = wav16 (sine (220.0, 0.05));
    CHECK (probeSampleWav (plain, "Name F2.flac", facts));
    CHECK_EQ (facts.rootNote, 53);
    CHECK (facts.rootFromName);
    CHECK (probeSampleWav (plain, "Piano Eb3.wav", facts));
    CHECK_EQ (facts.rootNote, 63);
    CHECK (probeSampleWav (plain, "Kick_C#4.wav", facts));
    CHECK_EQ (facts.rootNote, 73);
    CHECK (probeSampleWav (plain, "no note here.wav", facts));
    CHECK_EQ (facts.rootNote, -1);

    // the 'smpl' chunk (unity note 57) and the 'inst' chunk (unshifted note 52); the file name wins when both exist
    const auto withChunk = [&] (const char* tag, const std::vector<uint8_t>& payload)
    {
        std::vector<uint8_t> b = plain;
        b.insert (b.end(), tag, tag + 4);
        const uint32_t size = static_cast<uint32_t> (payload.size());
        for (int i = 0; i < 4; ++i)
            b.push_back (static_cast<uint8_t> (size >> (8 * i)));
        b.insert (b.end(), payload.begin(), payload.end());
        const uint32_t riff = static_cast<uint32_t> (b.size() - 8);
        for (int i = 0; i < 4; ++i)
            b[4 + static_cast<size_t> (i)] = static_cast<uint8_t> (riff >> (8 * i));
        return b;
    };
    std::vector<uint8_t> smpl (36, 0);
    smpl[12] = 57;
    CHECK (probeSampleWav (withChunk ("smpl", smpl), "loop.wav", facts));
    CHECK_EQ (facts.rootNote, 57);
    CHECK (! facts.rootFromName);
    CHECK (probeSampleWav (withChunk ("smpl", smpl), "loop A3.wav", facts));
    CHECK_EQ (facts.rootNote, 69);
    std::vector<uint8_t> inst (8, 0);
    inst[0] = 52;
    CHECK (probeSampleWav (withChunk ("inst", inst), "x.wav", facts));
    CHECK_EQ (facts.rootNote, 52);
    inst[0] = 60;
    CHECK (probeSampleWav (withChunk ("inst", inst), "x.wav", facts));
    CHECK_EQ (facts.rootNote, 60);
    CHECK (! facts.rootFromName);
}

TEST (wav_helpers_encode_trim_and_table_round_trip)
{
    const auto v = sine (100.0, 1.0);
    for (int bits : { 16, 24, 32 })
    {
        const auto wav = encodeWav (v.data(), nullptr, v.size(), 48000, bits);
        std::vector<float> l, r;
        sampleosc::WavInfo info;
        CHECK (sampleosc::readWav (wav.data(), wav.size(), l, r, info));
        CHECK_EQ (l.size(), v.size());
        CHECK_NEAR (l[1000], v[1000], bits == 16 ? 1.0e-3 : 1.0e-5);
    }
    CHECK (encodeWav (v.data(), nullptr, 0, 48000, 16).empty());
    CHECK (encodeWav (v.data(), nullptr, v.size(), 48000, 12).empty());

    // trim keeps rate and channels and the part between START and END
    const auto stereo = encodeWav (v.data(), v.data(), v.size(), 48000, 24);
    const auto trimmed = trimSampleWav (stereo, 0.25f, 0.5f);
    SampleFacts facts;
    CHECK (probeSampleWav (trimmed, "t.wav", facts));
    CHECK_EQ (facts.channels, 2);
    CHECK_EQ (facts.sampleRate, 48000);
    CHECK_NEAR (static_cast<double> (facts.frames), 12000.0, 2.0);
    CHECK (trimSampleWav (stereo, 0.5f, 0.5f).empty());

    // a table written as a 16-bit WAV reads back as the same frames; a single cycle of another length is resampled to 2048
    wtedit::Wavetable table ("Round");
    table.clear();
    for (size_t f = 0; f < 4; ++f)
    {
        wtedit::Frame frame;
        for (size_t i = 0; i < wtedit::kWaveformSize; ++i)
            frame[i] = 0.5f * static_cast<float> (std::sin (2.0 * kPi * static_cast<double> ((f + 1) * i) / static_cast<double> (wtedit::kWaveformSize)));
        if (f == 0)
            table.setFrame (0, frame);
        else
            table.insertFrame (f, frame);
    }
    const auto bytes = wavetableToWav (table);
    CHECK (! bytes.empty());
    wtedit::Wavetable back;
    CHECK (wavetableFromWav (bytes, "Round", back));
    CHECK_EQ (back.numFrames(), static_cast<size_t> (4));
    CHECK_NEAR (back.getFrame (2)[100], table.getFrame (2)[100], 1.0e-3);
    wtedit::Wavetable cycle;
    CHECK (wavetableFromWav (wav16 (sine (48000.0 / 1000.0, 1000.0 / 48000.0)), "Cycle", cycle));
    CHECK_EQ (cycle.numFrames(), static_cast<size_t> (1));
}

TEST (sample_preview_slices_follow_the_engine_rule_and_the_markers_snap)
{
    const auto audio = clicks (96000, { 0.0, 0.25, 0.5, 0.75 });
    const auto wav = encodeWav (audio.data(), nullptr, audio.size(), 48000, 24);
    const auto preview = SamplePreview::create (wav, "clicks.wav");
    CHECK (preview != nullptr);
    if (! preview)
        return;
    CHECK_EQ (preview->frames(), static_cast<int64_t> (audio.size()));
    CHECK_NEAR (preview->seconds(), 2.0, 1.0e-6);

    // the Auto slices are the ones SampleData::detectSlices would play (first = 0, the onsets above the threshold)
    sampleosc::SampleData data;
    CHECK (data.loadFromFrames (audio.data(), nullptr, static_cast<int64_t> (audio.size()), 48000));
    // note: 24-bit quantisation of the file does not move the onsets
    const auto engineSlices = data.detectSlices (0.5f);
    const auto previewSlices = preview->autoSlices (0.5f);
    CHECK_EQ (previewSlices.size(), engineSlices.size());
    if (previewSlices.size() == engineSlices.size())
        for (size_t i = 0; i < previewSlices.size(); ++i)
            CHECK_NEAR (previewSlices[i], engineSlices[i], 0.002);
    CHECK (previewSlices.size() >= 3);
    CHECK (preview->autoSlices (0.0f).size() <= preview->autoSlices (1.0f).size()); // a lower threshold keeps fewer slices

    // the waveform columns: min <= max, and the click shows
    std::vector<float> lo, hi;
    preview->peaks (0.0f, 1.0f, 64, lo, hi);
    CHECK_EQ (lo.size(), static_cast<size_t> (64));
    bool ordered = true;
    for (size_t i = 0; i < lo.size(); ++i)
        ordered = ordered && lo[i] <= hi[i];
    CHECK (ordered);
    CHECK (hi[16] > 0.3f); // the click at 25 %

    // snap: zero crossing, beat grid, loop points
    const auto tone = sine (100.0, 1.0);
    const auto tonePreview = SamplePreview::create (encodeWav (tone.data(), nullptr, tone.size(), 48000, 24), "tone.wav");
    const float snapped = snapMarker (SnapMode::zero, 0.2503f, tonePreview.get(), 0, 0, 1);
    CHECK (std::abs (tonePreview->valueAt (snapped)) < 0.1f);
    CHECK (std::abs (snapped - 0.2503f) < 0.01f);
    CHECK_NEAR (snapMarker (SnapMode::beats, 0.33f, nullptr, 0.125f, 0, 1), 0.375, 1.0e-6);
    CHECK_NEAR (snapMarker (SnapMode::loop, 0.49f, nullptr, 0, 0.5f, 0.9f), 0.5, 1.0e-6);
    CHECK_NEAR (snapMarker (SnapMode::loop, 0.2f, nullptr, 0, 0.5f, 0.9f), 0.2, 1.0e-6); // too far from a loop point: untouched
    CHECK_NEAR (snapMarker (SnapMode::off, 0.2f, nullptr, 0.125f, 0.5f, 0.9f), 0.2, 1.0e-6);
}

TEST (wavetable_from_wav_accepts_flac_stream)
{
    // Minimal valid 16-bit mono CONSTANT FLAC stream of 1 frame (2048 samples of value 16384 = 0.5)
    std::vector<uint8_t> flac = {
        'f', 'L', 'a', 'C', 0x80, 0x00, 0x00, 34,
        0x08, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x0A, 0xC4, 0x40, 0xF0, 0x00, 0x00, 0x08, 0x00,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        // Frame 0: sync 0xFFF8, bs=11 (2048) rate=9 (44100) -> 0xB9, ch=0 bps=4 (16b) -> 0x08, frame=0 -> 0x00
        0xFF, 0xF8, 0xB9, 0x08, 0x00, 0x00,
        // Subframe: CONSTANT (0x00), value 16384 (0x4000)
        0x00, 0x40, 0x00,
        // CRC-16 placeholder (decoder skips CRCs)
        0x00, 0x00
    };
    // Patch exact CRC-8 at byte index 47 (over bytes 42..46)
    uint8_t c8 = 0;
    for (size_t i = 42; i < 47; ++i)
    {
        c8 ^= flac[i];
        for (int b = 0; b < 8; ++b) c8 = static_cast<uint8_t> ((c8 & 0x80u) ? ((c8 << 1) ^ 0x07u) : (c8 << 1));
    }
    flac[47] = c8;

    wtedit::Wavetable wt;
    CHECK (wavetableFromWav (flac, "Const", wt));
    CHECK_EQ (wt.numFrames(), static_cast<size_t> (1));
    CHECK_NEAR (wt.getFrame (0)[0], 0.5f, 1.0e-4f);
}

TEST (lfo_shape_file_round_trips_and_rejects_what_is_not_one)
{
    LfoShapeFile f;
    f.name = "Ramp \"A\"";
    f.smooth = true;
    f.points = { { 0.0f, 0.0f, 0.0f }, { 0.25f, 1.0f, -3.5f }, { 1.0f, 0.5f, 2.0f } };
    LfoShapeFile back;
    CHECK (parseLfoShapeFile (serializeLfoShapeFile (f), back));
    CHECK (back.name == f.name && back.smooth && back.points.size() == 3);
    CHECK_NEAR (back.points[1].x, 0.25f, 1.0e-7f);
    CHECK_NEAR (back.points[1].power, -3.5f, 1.0e-6f);

    // keys the core does not know (the shell's loop point and point modulation) are skipped; a point without "power" is taken
    const std::string extra = "{ \"format\": \"synthyboy-lfo-shape\", \"version\": 1, \"loop_point\": 1, \"point_mod\": [ { \"a\": [1, 2, { \"b\": null }] } ],\n"
                              "  \"points\": [ { \"x\": 0, \"y\": 1 }, { \"y\": 0.5, \"x\": 1e0 } ], \"name\": \"X\" }";
    CHECK (parseLfoShapeFile (extra, back));
    CHECK (back.name == "X" && ! back.smooth && back.points.size() == 2 && back.points[1].y == 0.5f && back.points[0].power == 0.0f);

    LfoShapeFile untouched;
    CHECK (! parseLfoShapeFile ("", untouched));
    CHECK (! parseLfoShapeFile ("{\"format\":\"other\",\"points\":[{\"x\":0,\"y\":0},{\"x\":1,\"y\":1}]}", untouched));
    CHECK (! parseLfoShapeFile ("{\"format\":\"synthyboy-lfo-shape\",\"points\":[{\"x\":0,\"y\":0}]}", untouched));                   // one point
    CHECK (! parseLfoShapeFile ("{\"format\":\"synthyboy-lfo-shape\",\"points\":[{\"x\":0.5,\"y\":0},{\"x\":0.1,\"y\":1}]}", untouched)); // x goes back
    CHECK (! parseLfoShapeFile ("{\"format\":\"synthyboy-lfo-shape\",\"points\":[{\"x\":0,\"y\":0},{\"x\":1,\"y\":1}]", untouched));    // not closed
    CHECK (untouched.points.empty());
}
