// SynthyBoy - core: content store implementations.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/content_store.h"

#include <algorithm>
#include <cstdio>

#include "safe_path.h"
#include "sha256.h"

namespace synthyboy
{
namespace
{
bool shaMatches (const ContentFileRef& ref, const std::vector<uint8_t>& bytes)
{
    if (ref.sha256.empty())
        return true;
    return Sha256::hashBufferHex (bytes.data(), bytes.size()) == ref.sha256;
}

std::FILE* openPackFile (const std::string& root, const std::string& pack, const std::string& file)
{
    const std::string path = root + "/" + (pack.empty() ? std::string() : pack + "/") + file;
    return std::fopen (path.c_str(), "rb");
}

bool readFileStreamBounded (std::FILE* f, size_t limit, std::vector<uint8_t>& bytes, bool* tooLarge)
{
    bytes.clear();
    if (std::fseek (f, 0, SEEK_END) == 0)
    {
        const long endPos = std::ftell (f);
        if (endPos >= 0)
        {
            if (static_cast<uint64_t> (endPos) > static_cast<uint64_t> (limit))
            {
                std::fclose (f);
                if (tooLarge != nullptr)
                    *tooLarge = true;
                return false;
            }
            bytes.reserve (static_cast<size_t> (endPos));
        }
        std::fseek (f, 0, SEEK_SET);
    }
    uint8_t buffer[65536];
    size_t n;
    while ((n = std::fread (buffer, 1, sizeof buffer, f)) > 0)
    {
        if (n > limit - bytes.size())
        {
            std::fclose (f);
            bytes.clear();
            if (tooLarge != nullptr)
                *tooLarge = true;
            return false;
        }
        bytes.insert (bytes.end(), buffer, buffer + n);
    }
    const bool readErr = std::ferror (f) != 0;
    std::fclose (f);
    if (readErr)
    {
        bytes.clear();
        return false;
    }
    return true;
}
} // namespace

void MemoryContentStore::add (const std::string& pack, const std::string& file, std::vector<uint8_t> bytes)
{
    files_[pack + "/" + file] = std::move (bytes);
}

bool MemoryContentStore::readFile (const ContentFileRef& ref, std::vector<uint8_t>& bytes) const
{
    const auto it = files_.find (ref.pack + "/" + ref.file);
    if (it == files_.end() || it->second.size() > kMaxContentFileBytes || ! shaMatches (ref, it->second))
        return false;
    bytes = it->second;
    return true;
}

bool DirectoryContentStore::readFile (const ContentFileRef& ref, std::vector<uint8_t>& bytes) const
{
    return readFileBounded (ref, bytes, kMaxContentFileBytes, nullptr);
}

bool DirectoryContentStore::readFileBounded (const ContentFileRef& ref, std::vector<uint8_t>& bytes, size_t maxBytes, bool* tooLarge) const
{
    if (tooLarge != nullptr)
        *tooLarge = false;
    if (! isSafeRelativePath (ref.pack, true) || ! isSafeRelativePath (ref.file))
        return false;
    const size_t limit = std::min (maxBytes, kMaxContentFileBytes);
    std::FILE* f = openPackFile (root_, ref.pack, ref.file);
    if (f == nullptr || ! readFileStreamBounded (f, limit, bytes, tooLarge))
        return false;
    if (! shaMatches (ref, bytes))
    {
        bytes.clear();
        return false;
    }
    return true;
}
} // namespace synthyboy
