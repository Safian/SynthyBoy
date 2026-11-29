// SynthyBoy - own engine: process-wide shared wavetable registry and on-disk cache.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "wavetable_registry.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#if ! defined(_WIN32)
 #include <cerrno>
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

#include "sha256.h"

namespace synthyboy
{
namespace own
{
namespace
{
constexpr char kCacheMagic[4] = { 'S', 'B', 'W', 'C' };
constexpr size_t kCacheHeaderBytes = 144u;
constexpr size_t kMaxCacheFileBytes = 64u * 1024u * 1024u;
constexpr int kMaxCacheFrames = 4096;

void putU16LE (uint8_t* dst, uint16_t v) noexcept
{
    dst[0] = static_cast<uint8_t> (v & 0xFFu);
    dst[1] = static_cast<uint8_t> ((v >> 8) & 0xFFu);
}

void putU32LE (uint8_t* dst, uint32_t v) noexcept
{
    dst[0] = static_cast<uint8_t> (v & 0xFFu);
    dst[1] = static_cast<uint8_t> ((v >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t> ((v >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t> ((v >> 24) & 0xFFu);
}

void putU64LE (uint8_t* dst, uint64_t v) noexcept
{
    for (int i = 0; i < 8; ++i)
        dst[i] = static_cast<uint8_t> ((v >> (8 * i)) & 0xFFu);
}

uint16_t getU16LE (const uint8_t* src) noexcept
{
    return static_cast<uint16_t> (src[0]) | (static_cast<uint16_t> (src[1]) << 8);
}

uint32_t getU32LE (const uint8_t* src) noexcept
{
    return static_cast<uint32_t> (src[0])
         | (static_cast<uint32_t> (src[1]) << 8)
         | (static_cast<uint32_t> (src[2]) << 16)
         | (static_cast<uint32_t> (src[3]) << 24);
}

uint64_t getU64LE (const uint8_t* src) noexcept
{
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v |= static_cast<uint64_t> (src[i]) << (8 * i);
    return v;
}

uint32_t floatToBits (float v) noexcept
{
    uint32_t b = 0;
    std::memcpy (&b, &v, 4);
    return b;
}

float bitsToFloat (uint32_t b) noexcept
{
    float v = 0.0f;
    std::memcpy (&v, &b, 4);
    return v;
}

bool isValidHex64 (const std::string& s) noexcept
{
    if (s.size() != 64u)
        return false;
    for (unsigned char c : s)
    {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (! ok)
            return false;
    }
    return true;
}

std::string lowerHex64 (const std::string& s)
{
    std::string out = s;
    for (char& c : out)
        c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
    return out;
}

size_t expectedFrameStride() noexcept
{
    size_t off = 0;
    for (int m = 0; m < Wavetable::kNumLevels; ++m)
        off += static_cast<size_t> (Wavetable::size (m)) + 4u;
    return off;
}

bool endsWithSbwt (const std::string& name) noexcept
{
    return name.size() == 69u && name.compare (64u, 5u, ".sbwt") == 0 && isValidHex64 (name.substr (0, 64u));
}

bool readFileBoundedSafe (const std::string& path, std::vector<uint8_t>& out) noexcept
{
    out.clear();
#if ! defined(_WIN32)
    const int fd = ::open (path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return false;
    struct stat st {};
    if (::fstat (fd, &st) != 0 || ! S_ISREG (st.st_mode)
        || st.st_size < static_cast<off_t> (kCacheHeaderBytes)
        || static_cast<uint64_t> (st.st_size) > static_cast<uint64_t> (kMaxCacheFileBytes))
    {
        ::close (fd);
        return false;
    }
    const size_t total = static_cast<size_t> (st.st_size);
    try { out.resize (total); }
    catch (...) { ::close (fd); return false; }
    size_t got = 0;
    while (got < total)
    {
        const ssize_t n = ::read (fd, out.data() + got, total - got);
        if (n > 0)
            got += static_cast<size_t> (n);
        else if (n < 0 && errno == EINTR)
            continue;
        else
        {
            ::close (fd);
            out.clear();
            return false;
        }
    }
    ::close (fd);
    return got == total;
#else
    try
    {
        std::error_code ec;
        if (! std::filesystem::is_regular_file (path, ec))
            return false;
        const auto sz = std::filesystem::file_size (path, ec);
        if (ec || sz < kCacheHeaderBytes || sz > kMaxCacheFileBytes)
            return false;
        out.resize (static_cast<size_t> (sz));
        std::ifstream in (path, std::ios::binary);
        if (! in.read (reinterpret_cast<char*> (out.data()), static_cast<std::streamsize> (sz)))
        {
            out.clear();
            return false;
        }
        return true;
    }
    catch (...)
    {
        out.clear();
        return false;
    }
#endif
}

bool writeFileAtomicSafe (const std::string& path, const uint8_t* data, size_t size) noexcept
{
    static std::atomic<uint64_t> seq { 0 };
    const uint64_t id = seq.fetch_add (1u, std::memory_order_relaxed);
#if ! defined(_WIN32)
    char tmp[1024];
    const int n = std::snprintf (tmp, sizeof tmp, "%s.tmp.%ld.%llu",
                                 path.c_str(), static_cast<long> (::getpid()), static_cast<unsigned long long> (id));
    if (n <= 0 || static_cast<size_t> (n) >= sizeof tmp)
        return false;
    ::unlink (tmp);
    const int fd = ::open (tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0)
        return false;
    size_t done = 0;
    bool ok = true;
    while (done < size)
    {
        const ssize_t w = ::write (fd, data + done, size - done);
        if (w > 0)
            done += static_cast<size_t> (w);
        else if (w < 0 && errno == EINTR)
            continue;
        else
        {
            ok = false;
            break;
        }
    }
    if (::close (fd) != 0)
        ok = false;
    if (! ok || ::rename (tmp, path.c_str()) != 0)
    {
        ::unlink (tmp);
        return false;
    }
    return true;
#else
    try
    {
        const std::string tmp = path + ".tmp." + std::to_string (id);
        {
            std::ofstream out (tmp, std::ios::binary | std::ios::trunc);
            out.write (reinterpret_cast<const char*> (data), static_cast<std::streamsize> (size));
            out.flush();
            if (! out)
            {
                out.close();
                std::error_code ec;
                std::filesystem::remove (tmp, ec);
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename (tmp, path, ec);
        if (ec)
        {
            std::filesystem::remove (tmp, ec);
            return false;
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
#endif
}

void touchFileMtime (const std::string& path) noexcept
{
#if ! defined(_WIN32)
    ::utimensat (AT_FDCWD, path.c_str(), nullptr, AT_SYMLINK_NOFOLLOW);
#else
    std::error_code ec;
    std::filesystem::last_write_time (path, std::filesystem::file_time_type::clock::now(), ec);
#endif
}
} // namespace

struct WavetableRegistry::Impl
{
    struct Entry
    {
        std::weak_ptr<const Wavetable> table;
        bool building = false;
    };

    mutable std::mutex mutex;
    std::condition_variable cv;
    std::unordered_map<std::string, Entry> entries;

    mutable std::mutex cacheMutex;
    std::string cacheDir;
    std::atomic<uint64_t> maxCacheBytes { 0 };

    std::atomic<uint64_t> builds { 0 };
    std::atomic<uint64_t> cacheHits { 0 };
    std::atomic<uint64_t> cacheWrites { 0 };

    std::unique_ptr<Wavetable> tryReadCache (const std::string& keyHex) noexcept;
    void tryWriteCache (const std::string& keyHex, const Wavetable& wt) noexcept;
    void evictIfOverCapLocked (const std::string& dir, uint64_t cap, const std::string& keepPath) noexcept;
};

WavetableRegistry::WavetableRegistry()
    : impl_ (std::make_shared<Impl>())
{
}

WavetableRegistry::~WavetableRegistry() = default;

WavetableRegistry& WavetableRegistry::instance() noexcept
{
    static WavetableRegistry* const g_registry = new WavetableRegistry();
    return *g_registry;
}

std::string WavetableRegistry::keyForSamples (const float* samples, int numFrames)
{
    if (samples == nullptr || numFrames < 1)
        return {};
    Sha256 sha;
    static constexpr char kTag[12] = { 'S', 'B', 'W', 'T', '-', 'S', 'M', 'P', '-', 'V', '0', '1' };
    sha.update (kTag, sizeof kTag);
    uint8_t meta[8];
    putU32LE (meta, kFormatVersion);
    putU32LE (meta + 4, static_cast<uint32_t> (numFrames));
    sha.update (meta, sizeof meta);
    const size_t totalSamples = static_cast<size_t> (numFrames) * static_cast<size_t> (Wavetable::kCycle);
    for (size_t i = 0; i < totalSamples; ++i)
    {
        uint8_t b[4];
        putU32LE (b, floatToBits (samples[i]));
        sha.update (b, 4);
    }
    return sha.hexDigest();
}

std::string WavetableRegistry::keyForContentRef (const std::string& sha256Hex)
{
    if (! isValidHex64 (sha256Hex))
        return {};
    const std::string lower = lowerHex64 (sha256Hex);
    Sha256 sha;
    static constexpr char kTag[12] = { 'S', 'B', 'W', 'T', '-', 'R', 'E', 'F', '-', 'V', '0', '1' };
    sha.update (kTag, sizeof kTag);
    uint8_t ver[4];
    putU32LE (ver, kFormatVersion);
    sha.update (ver, sizeof ver);
    sha.update (lower.data(), lower.size());
    return sha.hexDigest();
}

void WavetableRegistry::setCacheDirectory (const std::string& dir)
{
    std::lock_guard<std::mutex> lock (impl_->cacheMutex);
    impl_->cacheDir = dir;
}

std::string WavetableRegistry::cacheDirectory() const
{
    std::lock_guard<std::mutex> lock (impl_->cacheMutex);
    return impl_->cacheDir;
}

void WavetableRegistry::setCacheMaxBytes (uint64_t maxBytes) noexcept
{
    impl_->maxCacheBytes.store (maxBytes, std::memory_order_relaxed);
}

uint64_t WavetableRegistry::cacheMaxBytes() const noexcept
{
    return impl_->maxCacheBytes.load (std::memory_order_relaxed);
}

std::unique_ptr<Wavetable> WavetableRegistry::Impl::tryReadCache (const std::string& keyHex) noexcept
{
    std::string dir;
    {
        std::lock_guard<std::mutex> lock (cacheMutex);
        dir = cacheDir;
    }
    if (dir.empty() || ! isValidHex64 (keyHex))
        return nullptr;

    const std::string path = (std::filesystem::path (dir) / (keyHex + ".sbwt")).string();
    std::vector<uint8_t> buf;
    if (! readFileBoundedSafe (path, buf))
    {
        std::error_code ec;
        if (std::filesystem::exists (path, ec))
            std::filesystem::remove (path, ec);
        return nullptr;
    }

    auto removeAndFail = [&]() noexcept -> std::unique_ptr<Wavetable>
    {
        std::error_code ec;
        std::filesystem::remove (path, ec);
        return nullptr;
    };

    const uint8_t* p = buf.data();
    if (buf.size() < kCacheHeaderBytes)
        return removeAndFail();
    if (std::memcmp (p, kCacheMagic, 4) != 0)
        return removeAndFail();
    const uint32_t ver = getU32LE (p + 4);
    if (ver != WavetableRegistry::kFormatVersion)
        return removeAndFail();
    if (std::memcmp (p + 8, keyHex.data(), 64) != 0)
        return removeAndFail();

    const uint32_t frames = getU32LE (p + 72);
    const uint32_t keys = getU32LE (p + 76);
    const uint32_t stride = getU32LE (p + 80);
    const float dataScale = bitsToFloat (getU32LE (p + 84));
    const uint32_t keyFramesCount = getU32LE (p + 88);
    const uint32_t segOfCount = getU32LE (p + 92);
    const uint32_t segInvSpanCount = getU32LE (p + 96);
    const uint32_t dataCount = getU32LE (p + 100);
    const uint64_t payloadBytes = getU64LE (p + 104);
    const uint8_t* expectedSha = p + 112;

    const size_t expStride = expectedFrameStride();
    if (frames < 1u || frames > static_cast<uint32_t> (kMaxCacheFrames)
        || keys < 1u || keys > frames
        || (frames >= 2u && keys < 2u)
        || stride != expStride
        || ! std::isfinite (dataScale) || dataScale < 0.0f)
        return removeAndFail();

    if (keyFramesCount != keys
        || segOfCount != (frames == 1u ? 1u : frames)
        || segInvSpanCount != (keys >= 2u ? keys - 1u : 0u))
        return removeAndFail();

    const uint64_t expectedDataCount = static_cast<uint64_t> (keys) * static_cast<uint64_t> (stride);
    if (expectedDataCount > 0xFFFFFFFFull || dataCount != static_cast<uint32_t> (expectedDataCount))
        return removeAndFail();

    const uint64_t computedPayloadBytes = static_cast<uint64_t> (keyFramesCount) * 4ull
                                        + static_cast<uint64_t> (segOfCount) * 2ull
                                        + static_cast<uint64_t> (segInvSpanCount) * 4ull
                                        + static_cast<uint64_t> (dataCount) * 2ull;
    if (payloadBytes != computedPayloadBytes
        || buf.size() - kCacheHeaderBytes != payloadBytes)
        return removeAndFail();

    const uint8_t* payload = p + kCacheHeaderBytes;
    uint8_t actualSha[32];
    {
        Sha256 sha;
        sha.update (payload, static_cast<size_t> (payloadBytes));
        sha.finalize (actualSha);
    }
    if (std::memcmp (actualSha, expectedSha, 32) != 0)
        return removeAndFail();

    try
    {
        auto wt = std::make_unique<Wavetable>();
        wt->frames = static_cast<int> (frames);
        wt->keys = static_cast<int> (keys);
        wt->frameStride = expStride;
        size_t off = 0;
        for (int m = 0; m < Wavetable::kNumLevels; ++m)
        {
            wt->levelOffset[m] = off;
            off += static_cast<size_t> (Wavetable::size (m)) + 4u;
        }
        wt->dataScale = dataScale;

        size_t cur = 0;
        wt->keyFrames.resize (keyFramesCount);
        for (uint32_t i = 0; i < keyFramesCount; ++i, cur += 4u)
            wt->keyFrames[i] = static_cast<int> (static_cast<int32_t> (getU32LE (payload + cur)));

        if (wt->keyFrames[0] != 0 || wt->keyFrames.back() != static_cast<int> (frames - 1u))
            return removeAndFail();
        for (uint32_t i = 1; i < keyFramesCount; ++i)
            if (wt->keyFrames[i] <= wt->keyFrames[i - 1u])
                return removeAndFail();

        wt->segOf.resize (segOfCount);
        for (uint32_t i = 0; i < segOfCount; ++i, cur += 2u)
        {
            const uint16_t s = getU16LE (payload + cur);
            if (keys < 2u ? (s != 0u) : (s >= keys - 1u))
                return removeAndFail();
            wt->segOf[i] = s;
        }

        wt->segInvSpan.resize (segInvSpanCount);
        for (uint32_t i = 0; i < segInvSpanCount; ++i, cur += 4u)
        {
            const float inv = bitsToFloat (getU32LE (payload + cur));
            if (! std::isfinite (inv) || inv <= 0.0f)
                return removeAndFail();
            wt->segInvSpan[i] = inv;
        }

        wt->data.resize (dataCount);
#if defined(__LITTLE_ENDIAN__) || (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
        std::memcpy (wt->data.data(), payload + cur, static_cast<size_t> (dataCount) * 2u);
#else
        for (uint32_t i = 0; i < dataCount; ++i, cur += 2u)
            wt->data[i] = static_cast<int16_t> (getU16LE (payload + cur));
#endif

        touchFileMtime (path);
        cacheHits.fetch_add (1u, std::memory_order_relaxed);
        return wt;
    }
    catch (...)
    {
        return nullptr;
    }
}

void WavetableRegistry::Impl::evictIfOverCapLocked (const std::string& dir, uint64_t cap, const std::string& keepPath) noexcept
{
    if (cap == 0u || dir.empty())
        return;
    try
    {
        struct FileEntry
        {
            std::filesystem::path path;
            uint64_t bytes = 0;
            std::filesystem::file_time_type mtime;
            bool protectedKeep = false;
        };
        std::vector<FileEntry> files;
        uint64_t total = 0;
        std::error_code ec;
        for (const auto& de : std::filesystem::directory_iterator (dir, ec))
        {
            if (ec)
                break;
            if (! de.is_regular_file (ec) || ec)
                continue;
            const std::string fname = de.path().filename().string();
            if (! endsWithSbwt (fname))
                continue;
            const uint64_t sz = de.file_size (ec);
            if (ec)
                continue;
            const auto mt = de.last_write_time (ec);
            if (ec)
                continue;
            total += sz;
            files.push_back ({ de.path(), sz, mt, de.path().string() == keepPath });
        }
        if (total <= cap)
            return;
        std::sort (files.begin(), files.end(), [] (const FileEntry& a, const FileEntry& b)
        {
            if (a.mtime != b.mtime)
                return a.mtime < b.mtime;
            return a.path.filename().string() < b.path.filename().string();
        });
        for (const FileEntry& f : files)
        {
            if (total <= cap)
                break;
            if (f.protectedKeep)
                continue;
            if (std::filesystem::remove (f.path, ec) && ! ec)
                total = total >= f.bytes ? total - f.bytes : 0u;
        }
    }
    catch (...)
    {
    }
}

void WavetableRegistry::Impl::tryWriteCache (const std::string& keyHex, const Wavetable& wt) noexcept
{
    if (! isValidHex64 (keyHex) || wt.frames < 1 || wt.keys < 1)
        return;
    try
    {
        std::lock_guard<std::mutex> lock (cacheMutex);
        if (cacheDir.empty())
            return;

        const uint64_t cap = maxCacheBytes.load (std::memory_order_relaxed);
        const uint32_t keyFramesCount = static_cast<uint32_t> (wt.keyFrames.size());
        const uint32_t segOfCount = static_cast<uint32_t> (wt.segOf.size());
        const uint32_t segInvSpanCount = static_cast<uint32_t> (wt.segInvSpan.size());
        const uint32_t dataCount = static_cast<uint32_t> (wt.data.size());
        const uint64_t payloadBytes = static_cast<uint64_t> (keyFramesCount) * 4ull
                                    + static_cast<uint64_t> (segOfCount) * 2ull
                                    + static_cast<uint64_t> (segInvSpanCount) * 4ull
                                    + static_cast<uint64_t> (dataCount) * 2ull;
        const uint64_t totalBytes = kCacheHeaderBytes + payloadBytes;
        if (totalBytes > kMaxCacheFileBytes || (cap > 0u && totalBytes > cap))
            return;

        std::error_code ec;
        std::filesystem::create_directories (cacheDir, ec);
        if (ec)
            return;

        std::vector<uint8_t> out (static_cast<size_t> (totalBytes));
        uint8_t* payload = out.data() + kCacheHeaderBytes;
        size_t cur = 0;
        for (int kf : wt.keyFrames)
        {
            putU32LE (payload + cur, static_cast<uint32_t> (static_cast<int32_t> (kf)));
            cur += 4u;
        }
        for (uint16_t s : wt.segOf)
        {
            putU16LE (payload + cur, s);
            cur += 2u;
        }
        for (float inv : wt.segInvSpan)
        {
            putU32LE (payload + cur, floatToBits (inv));
            cur += 4u;
        }
        for (int16_t sample : wt.data)
        {
            putU16LE (payload + cur, static_cast<uint16_t> (sample));
            cur += 2u;
        }

        uint8_t* hdr = out.data();
        std::memcpy (hdr, kCacheMagic, 4);
        putU32LE (hdr + 4, WavetableRegistry::kFormatVersion);
        std::memcpy (hdr + 8, keyHex.data(), 64);
        putU32LE (hdr + 72, static_cast<uint32_t> (wt.frames));
        putU32LE (hdr + 76, static_cast<uint32_t> (wt.keys));
        putU32LE (hdr + 80, static_cast<uint32_t> (wt.frameStride));
        putU32LE (hdr + 84, floatToBits (wt.dataScale));
        putU32LE (hdr + 88, keyFramesCount);
        putU32LE (hdr + 92, segOfCount);
        putU32LE (hdr + 96, segInvSpanCount);
        putU32LE (hdr + 100, dataCount);
        putU64LE (hdr + 104, payloadBytes);
        {
            Sha256 sha;
            sha.update (payload, static_cast<size_t> (payloadBytes));
            sha.finalize (hdr + 112);
        }

        const std::string path = (std::filesystem::path (cacheDir) / (keyHex + ".sbwt")).string();
        if (writeFileAtomicSafe (path, out.data(), out.size()))
        {
            cacheWrites.fetch_add (1u, std::memory_order_relaxed);
            evictIfOverCapLocked (cacheDir, cap, path);
        }
    }
    catch (...)
    {
    }
}

std::shared_ptr<const Wavetable> WavetableRegistry::getOrBuildWith (const std::string& keyHex,
                                                                    const std::function<std::unique_ptr<Wavetable>()>& buildFn,
                                                                    bool* createdNew,
                                                                    bool* loadedFromCache)
{
    if (createdNew != nullptr)
        *createdNew = false;
    if (loadedFromCache != nullptr)
        *loadedFromCache = false;

    if (! isValidHex64 (keyHex))
    {
        std::unique_ptr<Wavetable> built = buildFn ? buildFn() : nullptr;
        if (! built)
            return nullptr;
        impl_->builds.fetch_add (1u, std::memory_order_relaxed);
        if (createdNew != nullptr)
            *createdNew = true;
        return std::shared_ptr<const Wavetable> (built.release());
    }

    const std::string key = lowerHex64 (keyHex);

    {
        std::unique_lock<std::mutex> lock (impl_->mutex);
        for (;;)
        {
            auto it = impl_->entries.find (key);
            if (it != impl_->entries.end())
            {
                if (auto live = it->second.table.lock())
                    return live;
                if (it->second.building)
                {
                    impl_->cv.wait (lock);
                    continue;
                }
                it->second.building = true;
                it->second.table.reset();
                break;
            }
            Impl::Entry& entry = impl_->entries[key];
            entry.building = true;
            break;
        }
    }

    struct BuildGuard
    {
        Impl& impl;
        const std::string& key;
        bool done = false;
        ~BuildGuard()
        {
            if (! done)
            {
                std::lock_guard<std::mutex> lock (impl.mutex);
                auto it = impl.entries.find (key);
                if (it != impl.entries.end())
                {
                    it->second.building = false;
                    if (it->second.table.expired())
                        impl.entries.erase (it);
                }
                impl.cv.notify_all();
            }
        }
    } guard { *impl_, key };

    bool fromCache = false;
    std::shared_ptr<const Wavetable> result;
    std::unique_ptr<Wavetable> ownedWt;

    if (auto cached = impl_->tryReadCache (key))
    {
        fromCache = true;
        ownedWt = std::move (cached);
    }
    else
    {
        ownedWt = buildFn ? buildFn() : nullptr;
        if (ownedWt)
        {
            impl_->builds.fetch_add (1u, std::memory_order_relaxed);
            impl_->tryWriteCache (key, *ownedWt);
        }
    }

    if (ownedWt)
    {
        std::weak_ptr<Impl> weakImpl = impl_;
        std::string keyCopy = key;
        result = std::shared_ptr<const Wavetable> (ownedWt.release(), [weakImpl, keyCopy] (const Wavetable* p) noexcept
        {
            delete p;
            if (auto impl = weakImpl.lock())
            {
                std::lock_guard<std::mutex> lock (impl->mutex);
                auto it = impl->entries.find (keyCopy);
                if (it != impl->entries.end() && ! it->second.building && it->second.table.expired())
                    impl->entries.erase (it);
            }
        });
    }

    {
        std::lock_guard<std::mutex> lock (impl_->mutex);
        auto it = impl_->entries.find (key);
        if (it != impl_->entries.end())
        {
            it->second.building = false;
            if (result)
                it->second.table = result;
            else
                impl_->entries.erase (it);
        }
        guard.done = true;
        impl_->cv.notify_all();
    }

    if (result)
    {
        if (createdNew != nullptr)
            *createdNew = true;
        if (loadedFromCache != nullptr)
            *loadedFromCache = fromCache;
    }
    return result;
}

std::shared_ptr<const Wavetable> WavetableRegistry::getOrBuildFromSamples (const float* samples, int numFrames,
                                                                           bool* createdNew, bool* loadedFromCache)
{
    if (samples == nullptr || numFrames < 1)
    {
        if (createdNew != nullptr) *createdNew = false;
        if (loadedFromCache != nullptr) *loadedFromCache = false;
        return nullptr;
    }
    const std::string key = keyForSamples (samples, numFrames);
    return getOrBuildWith (key, [samples, numFrames] { return makeWavetableFromSamples (samples, numFrames); }, createdNew, loadedFromCache);
}

std::shared_ptr<const Wavetable> WavetableRegistry::find (const std::string& keyHex) const
{
    if (! isValidHex64 (keyHex))
        return nullptr;
    const std::string key = lowerHex64 (keyHex);
    std::lock_guard<std::mutex> lock (impl_->mutex);
    const auto it = impl_->entries.find (key);
    if (it == impl_->entries.end())
        return nullptr;
    return it->second.table.lock();
}

size_t WavetableRegistry::liveCount() const
{
    std::lock_guard<std::mutex> lock (impl_->mutex);
    size_t n = 0;
    for (const auto& kv : impl_->entries)
        if (! kv.second.table.expired())
            ++n;
    return n;
}

size_t WavetableRegistry::totalMemoryBytes() const
{
    std::vector<std::shared_ptr<const Wavetable>> alive;
    {
        std::lock_guard<std::mutex> lock (impl_->mutex);
        alive.reserve (impl_->entries.size());
        for (const auto& kv : impl_->entries)
            if (auto sp = kv.second.table.lock())
                alive.push_back (std::move (sp));
    }
    std::unordered_set<const Wavetable*> seen;
    size_t total = 0;
    for (const auto& sp : alive)
        if (seen.insert (sp.get()).second)
            total += sp->memoryBytes();
    return total;
}

uint64_t WavetableRegistry::buildCount() const noexcept
{
    return impl_->builds.load (std::memory_order_relaxed);
}

uint64_t WavetableRegistry::cacheHitCount() const noexcept
{
    return impl_->cacheHits.load (std::memory_order_relaxed);
}

uint64_t WavetableRegistry::cacheWriteCount() const noexcept
{
    return impl_->cacheWrites.load (std::memory_order_relaxed);
}

uint64_t WavetableRegistry::cacheBytesOnDisk() const
{
    std::string dir;
    {
        std::lock_guard<std::mutex> lock (impl_->cacheMutex);
        dir = impl_->cacheDir;
    }
    if (dir.empty())
        return 0;
    uint64_t total = 0;
    std::error_code ec;
    for (const auto& de : std::filesystem::directory_iterator (dir, ec))
    {
        if (ec)
            break;
        if (! de.is_regular_file (ec) || ec)
            continue;
        if (endsWithSbwt (de.path().filename().string()))
        {
            const uint64_t sz = de.file_size (ec);
            if (! ec)
                total += sz;
        }
    }
    return total;
}

void WavetableRegistry::clearForTests()
{
    {
        std::lock_guard<std::mutex> lock (impl_->mutex);
        impl_->entries.clear();
        impl_->cv.notify_all();
    }
    impl_->builds.store (0u, std::memory_order_relaxed);
    impl_->cacheHits.store (0u, std::memory_order_relaxed);
    impl_->cacheWrites.store (0u, std::memory_order_relaxed);
}
} // namespace own
} // namespace synthyboy
