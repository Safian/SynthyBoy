// SynthyBoy - MPC overlay: the content browser of the oscillator UI. The list of the sources a sample, granular or multisample oscillator can load: the roots the plugin offers (the SD card of the
// MPC, the plugin's own content folder, the USB drives), the folders below them, the audio files (WAV) and the SFZ instruments, browsed one folder at a time. Pure logic over the file system
// A folder with a content pack manifest (contentpack.json) carries the name of the pack, not its id; a pack without samples is left out.
// (POSIX directory reading, no threads): the oscillator UI shows it in the list popup, the tests give it a directory tree.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "../safe_file.h"
#include "synthyboy/content_pack.h"
#include "synthyboy/wavetable_catalogue.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>

namespace synthyboy_mpc { namespace overlay {

class ContentBrowser
{
public:
    struct Root { std::string label, path; std::vector<std::string> hidden; };   // internal directories excluded even through a broader root
    /** What a row is: 0 the first row (the title / the way up), 1 a folder, 2 a file that can be loaded. */
    struct Row { std::string text, path; int kind = 0; };

    static constexpr size_t kMaxRows = 4000;                       // a folder with more entries shows the first ones (sorted)
    // kind 2 (an instrument for the multisample oscillator): an SFZ file, or a WAV (one zone over the whole keyboard)

    void setRoots (std::vector<Root> roots) { roots_ = std::move (roots); }
    const std::vector<Root>& roots() const noexcept { return roots_; }

    /** Starts at the list of the roots (kind 1 sample, 2 instrument). */
    void open (int kind)
    {
        kind_ = kind;
        packs_.clear();
        folder_.clear();
        rootIdx_ = -1;
        refresh();
    }
    /** Starts in the folder of `file` when it lies below a root (the file that is loaded now), else at the roots. */
    void openAt (int kind, const std::string& file)
    {
        open (kind);
        // A plugin content root can itself be below the SD root. Exclude every
        // private store before selecting the most specific matching root.
        if (hidden (file) || file.find ("/../") != std::string::npos || file.find ("/./") != std::string::npos)
            return;
        int best = -1;
        size_t length = 0;
        for (size_t i = 0; i < roots_.size(); ++i)
        {
            const auto& r = roots_[i].path;
            if (r.size() > length && file.size() > r.size() && file.compare (0, r.size(), r) == 0 && file[r.size()] == '/')
            {
                best = static_cast<int> (i);
                length = r.size();
            }
        }
        if (best < 0)
            return;
        const std::string dir = file.substr (0, file.rfind ('/'));
        struct stat st;
        if (::stat (dir.c_str(), &st) != 0 || ! S_ISDIR (st.st_mode))
            return;
        rootIdx_ = best;
        folder_ = dir;
        refresh();
    }
    int kind() const noexcept { return kind_; }
    bool atRoots() const noexcept { return rootIdx_ < 0; }
    const std::string& folder() const noexcept { return folder_; }
    const std::vector<Row>& rows() const noexcept { return rows_; }
    /** The texts of the rows as the list popup wants them (a pointer array that stays valid until the next change). */
    const char* const* items() const noexcept { return ptrs_.data(); }
    int count() const noexcept { return static_cast<int> (rows_.size()); }

    enum class Action { None, Changed, Chosen };
    /** A tap on row `i`: the first row goes up one folder (nothing at the roots), a folder opens, a file is chosen (chosen () is its path). */
    Action tap (int i)
    {
        if (i < 0 || i >= count())
            return Action::None;
        const Row& r = rows_[static_cast<size_t> (i)];
        if (r.kind == 0)
        {
            if (rootIdx_ < 0)
                return Action::None;
            if (folder_ == roots_[static_cast<size_t> (rootIdx_)].path)
            {
                rootIdx_ = -1;
                folder_.clear();
            }
            else
                folder_ = folder_.substr (0, folder_.rfind ('/'));
            refresh();
            return Action::Changed;
        }
        if (r.kind == 1)
        {
            if (rootIdx_ < 0)
                for (size_t k = 0; k < roots_.size(); ++k)
                    if (roots_[k].path == r.path)
                        rootIdx_ = static_cast<int> (k);
            folder_ = r.path;
            refresh();
            return Action::Changed;
        }
        chosen_ = r.path;
        return Action::Chosen;
    }
    const std::string& chosen() const noexcept { return chosen_; }
    /** The header over the roots (default "SOURCES"): the one SOURCE list names this level after the type. */
    void setRootTitle (std::string title) { rootTitle_ = std::move (title); }
    /** The header of the list: the root title at the roots, else the path below the root's name: "SD CARD / Samples / Drums". */
    std::string title() const
    {
        if (rootIdx_ < 0)
            return rootTitle_;
        const Root& r = roots_[static_cast<size_t> (rootIdx_)];
        std::string t = r.label;
        if (folder_.size() > r.path.size())
        {
            std::string joined;
            size_t i = 0;
            const std::string sub = folder_.substr (r.path.size() + 1);
            for (size_t k = 0; k <= sub.size(); ++k)
                if (k == sub.size() || sub[k] == '/')
                {
                    joined += " / " + folderName (r.path + "/" + sub.substr (0, k), sub.substr (i, k - i));
                    i = k + 1;
                }
            t += joined;
        }
        return t;
    }
    /** The row of the file (or folder) with this path, -1 when it is not in the list. */
    int rowOf (const std::string& path) const noexcept
    {
        if (path.empty())
            return -1;
        for (size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].path == path)
                return static_cast<int> (i);
        return -1;
    }

    /** Is a file with this name something the browser lists for kind 1 / 2? */
    static bool loadable (int kind, const std::string& name)
    {
        const size_t dot = name.rfind ('.');
        if (dot == std::string::npos)
            return false;
        std::string ext = name.substr (dot + 1);
        for (char& c : ext)
            c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
        return ext == "wav" || (kind == 2 && ext == "sfz");
    }

private:
    /** What the manifest of a folder says: `name` (empty: no pack, the folder keeps its own name) and whether it can hold samples or instruments. */
    struct Pack { std::string name; bool sounds = true; };
    const Pack& packOf (const std::string& path) const
    {
        const auto known = packs_.find (path);
        if (known != packs_.end())
            return known->second;
        Pack pack;
        std::vector<uint8_t> bytes;
        synthyboy::ContentPackInfo info;
        if (safefile::readWholeBounded ((path + "/contentpack.json").c_str(), bytes, synthyboy::kMaxManifestFileBytes)
            && synthyboy::parseContentPackManifest (bytes.data(), bytes.size(), info))
            pack = { info.name, info.kind != "wavetables" && info.kind != "presets" };
        return packs_.emplace (path, std::move (pack)).first->second;
    }
    std::string folderName (const std::string& path, const std::string& own) const
    {
        const Pack& pack = packOf (path);
        return pack.name.empty() ? own : pack.name;
    }
    bool hidden (const std::string& path) const noexcept
    {
        for (const auto& root : roots_)
            for (const auto& h : root.hidden)
                if (! h.empty() && path.compare (0, h.size(), h) == 0 && (path.size() == h.size() || path[h.size()] == '/'))
                    return true;
        return false;
    }

    static std::string lower (std::string s)
    {
        for (char& c : s)
            c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
        return s;
    }
    void refresh()
    {
        rows_.clear();
        std::string head;
        if (rootIdx_ < 0)
            head = "SOURCES";
        else
        {
            const size_t cut = folder_.rfind ('/');
            head = "\xe2\x86\x90 " + (folder_ == roots_[static_cast<size_t> (rootIdx_)].path ? roots_[static_cast<size_t> (rootIdx_)].label : folderName (folder_, cut == std::string::npos ? folder_ : folder_.substr (cut + 1)));
        }
        rows_.push_back ({ head, folder_, 0 });
        if (rootIdx_ < 0)
        {
            for (const Root& r : roots_)
                rows_.push_back ({ r.label + " \xe2\x96\xb6", r.path, 1 });
        }
        else
        {
            std::vector<Row> dirs, files;
            if (DIR* d = ::opendir (folder_.c_str()))
            {
                while (const dirent* e = ::readdir (d))
                {
                    const std::string name = e->d_name;
                    if (name.empty() || name[0] == '.' || name == "lost+found")
                        continue;
                    const std::string path = folder_ + "/" + name;
                    struct stat st;
                    if (::stat (path.c_str(), &st) != 0)
                        continue;
                    if (S_ISDIR (st.st_mode) && (hidden (path) || ! packOf (path).sounds))
                        continue;
                    if (S_ISDIR (st.st_mode))
                        dirs.push_back ({ folderName (path, name) + " \xe2\x96\xb6", path, 1 });
                    else if (S_ISREG (st.st_mode) && loadable (kind_, name))
                        files.push_back ({ name, path, 2 });
                    if (dirs.size() + files.size() >= kMaxRows * 2)
                        break;
                }
                ::closedir (d);
            }
            auto byName = [] (const Row& a, const Row& b) { return lower (a.text) < lower (b.text); };
            std::sort (dirs.begin(), dirs.end(), byName);
            std::sort (files.begin(), files.end(), byName);
            for (Row& r : dirs) { if (rows_.size() >= kMaxRows) break; rows_.push_back (std::move (r)); }
            for (Row& r : files) { if (rows_.size() >= kMaxRows) break; rows_.push_back (std::move (r)); }
        }
        ptrs_.clear();
        for (const Row& r : rows_)
            ptrs_.push_back (r.text.c_str());
    }

    std::vector<Root> roots_;
    std::vector<Row> rows_;
    std::vector<const char*> ptrs_;
    mutable std::map<std::string, Pack> packs_;   // the manifests read since open ()
    std::string folder_, chosen_, rootTitle_ = "SOURCES";
    int kind_ = 1, rootIdx_ = -1;
};

}} // namespace synthyboy_mpc::overlay
