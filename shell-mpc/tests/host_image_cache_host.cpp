// The sweep of the host's picture cache (shell-mpc/host_image_cache.h): only the files noted by an ended run go; the files of the running host, and everything that is no picture of the host, stay.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "host_image_cache.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

int main()
{
    namespace fs = std::filesystem;
    int fails = 0;
    const auto check = [&] (bool ok, const char* what) { if (! ok) { std::printf ("FAIL %s\n", what); ++fails; } };
    const fs::path root = fs::temp_directory_path() / ("synthyboy-picture-cache-" + std::to_string (::getpid())), cache = root / "filmstrips", list = root / "list.txt";
    fs::create_directories (cache);
    const auto put = [&] (const char* name) { std::ofstream (cache / name) << "x"; };
    const auto has = [&] (const char* name) { return fs::exists (cache / name); };
    std::string running;
    const auto alive = [&] (long) { return running; };
    const auto sweep = [&] (const char* self) { return synthyboy_mpc::imagecache::sweep (cache.c_str(), list.c_str(), self, alive); };

    put ("temp_0a1.img"); put ("temp_0a2.img"); put ("notes.img"); put ("temp_zz.img"); put ("temp_.img");
    check (sweep ("10 100") == 0 && has ("temp_0a1.img"), "the first run only notes what it finds");
    put ("temp_0b1.img");   // written by run 1 after the note
    check (sweep ("10 100") == -1 && has ("temp_0a1.img"), "the same run removes nothing");
    running = "10 100";
    check (sweep ("11 200") == -1 && has ("temp_0a1.img"), "a second process beside the running host removes nothing");
    running.clear();
    put ("temp_0c1.img");   // written by run 2 before the plugin is loaded
    check (sweep ("12 300") == 2 && ! has ("temp_0a1.img") && ! has ("temp_0a2.img") && has ("temp_0b1.img") && has ("temp_0c1.img"), "the next run removes the noted files and no other");
    check (sweep ("13 400") == 2 && ! has ("temp_0b1.img") && ! has ("temp_0c1.img"), "the run after it removes the rest");
    check (has ("notes.img") && has ("temp_zz.img") && has ("temp_.img"), "a file with another name stays");
    std::ofstream (list) << "14 500\n../list.txt\n/etc/hosts\ntemp_../x.img\n";
    check (sweep ("15 600") == 0 && fs::exists (list), "a name with a path is not followed");
    check (synthyboy_mpc::imagecache::sweep ((root / "none").c_str(), list.c_str(), "16 700", alive) == -1, "no folder: nothing happens");
    fs::remove_all (root);
    std::printf ("host picture cache: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
