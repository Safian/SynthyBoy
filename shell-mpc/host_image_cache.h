// SynthyBoy - MPC shell: removes the picture files an earlier run of the MPC application left in its cache.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// The host writes every skin picture it scales to /var/tmp/filmstrips/temp_<time in hex>.img under a new name at every start, and never removes one. On the Key 61 the folder is on the storage and only a
// reboot empties it. When it is full the host writes empty files: the controls show, the page markers stay black, and the drawn layer finds no page (docs/dsp-knowledge/mpc-display.md "Host picture cache").
// The running host still reads its own files when a page is opened for the first time, so only files that surely belong to an ended run may go. Clocks cannot tell (the time of the box may jump after the
// start). The list does: the first instance of a run notes the names it finds, and the first instance of the NEXT run removes exactly those. At most the files of two runs stay.
#pragma once

#include "safe_file.h"

#include <dirent.h>
#include <string>

namespace synthyboy_mpc { namespace imagecache {

inline constexpr size_t kMaxListBytes = 2u * 1024u * 1024u;   // 65000 names

/** temp_<hex>.img, the only names this header ever touches. */
inline bool isPictureName (const std::string& name) noexcept
{
    constexpr size_t head = 5, tail = 4;
    if (name.size() <= head + tail || name.size() > 64 || name.compare (0, head, "temp_") != 0 || name.compare (name.size() - tail, tail, ".img") != 0)
        return false;
    return name.find_first_not_of ("0123456789abcdef", head) == name.size() - tail;
}

/** "<pid> <start time in ticks since boot>" of a process, "" when it does not run: the same pid and start time never come twice in one boot. */
inline std::string processIdentity (long pid)
{
    char path[64], text[1024];
    std::snprintf (path, sizeof path, "/proc/%ld/stat", pid);
    if (safefile::readSmall (path, text, sizeof text) <= 0)
        return {};
    const char* at = std::strrchr (text, ')');   // the name of the process may hold spaces
    for (int field = 2; at != nullptr && field < 22; ++field)
        at = std::strchr (at + 1, ' ');
    return at == nullptr ? std::string() : std::to_string (pid) + " " + std::to_string (std::strtoull (at + 1, nullptr, 10));
}

/** Removes the files of `folder` that `listPath` names when the run that wrote the list has ended, then notes the files of now for the next run. `self` is the identity of this process, `alive` answers the
    identity of a pid. Returns the number of files removed, -1 when nothing was done (no folder, no identity, the run of the list is this one or still goes on). */
template <class Alive>
int sweep (const char* folder, const char* listPath, const std::string& self, Alive&& alive)
{
    const int dir = self.empty() ? -1 : ::open (folder, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0)
        return -1;
    DIR* entries = ::fdopendir (dir);   // owns `dir` from here
    if (entries == nullptr)
    {
        ::close (dir);
        return -1;
    }
    int removed = 0;
    std::string list (kMaxListBytes, '\0');
    const long got = safefile::readSmall (listPath, &list[0], list.size());
    list.resize (got > 0 ? static_cast<size_t> (got) : 0);
    size_t at = list.find ('\n');
    if (at != std::string::npos)
    {
        const std::string owner = list.substr (0, at);
        if (owner == self || alive (std::strtol (owner.c_str(), nullptr, 10)) == owner)
        {
            ::closedir (entries);
            return -1;
        }
        for (size_t end; (end = list.find ('\n', at + 1)) != std::string::npos; at = end)
        {
            const std::string name = list.substr (at + 1, end - at - 1);
            if (isPictureName (name) && ::unlinkat (dir, name.c_str(), 0) == 0)
                ++removed;
        }
    }
    std::string now = self + "\n";
    while (const dirent* entry = ::readdir (entries))
        if (isPictureName (entry->d_name) && now.size() + 80 < kMaxListBytes)
            now.append (entry->d_name).push_back ('\n');
    ::closedir (entries);
    (void) safefile::writeReplacing (listPath, now.data(), now.size());
    return removed;
}

/** True in the MPC application itself. Another program that loads the plugin (a scanner, a test host) would note the files of the running host and end: the next instance would then remove them. */
inline bool inHostProcess() noexcept
{
    char path[256];
    const ssize_t n = ::readlink ("/proc/self/exe", path, sizeof path - 1);
    if (n <= 0)
        return false;
    path[n] = '\0';
    const char* name = std::strrchr (path, '/');
    return name != nullptr && std::strcmp (name + 1, "MPC") == 0;
}

/** Once per process, before the first instance loads its page. Best effort. */
inline void sweepOnce() noexcept
{
#if defined(__linux__)
    static std::atomic<bool> done { false };
    if (done.exchange (true, std::memory_order_relaxed) || ! inHostProcess())
        return;
    try
    {
        for (const char* folder : { "/var/volatile/tmp/filmstrips", "/var/tmp/filmstrips" })   // XL, Key 61
            if (sweep (folder, "/tmp/synthyboy-host-pictures.txt", processIdentity (static_cast<long> (::getpid())), processIdentity) >= 0)
                break;
    }
    catch (...) {}
#endif
}

}} // namespace synthyboy_mpc::imagecache
