// SynthyBoy - core tests: the flush-to-zero float mode of the test host, as the MPC shell sets it around the render: FZ (bit 24 of FPCR on AArch64 and of FPSCR on 32 bit ARM,
// which flushes the inputs too) or FTZ | DAZ of the x86 MXCSR (bits 15 and 6, the same effect).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

#if !defined(__aarch64__) && !defined(__arm__) && (defined(__SSE__) || defined(__x86_64__))
#include <xmmintrin.h>
#endif

namespace sbtest
{
#if defined(__aarch64__)
inline uint64_t readFpState() { uint64_t v; asm volatile ("mrs %0, fpcr" : "=r" (v)); return v; }
inline void writeFpState (uint64_t v) { asm volatile ("msr fpcr, %0" :: "r" (v) : "memory"); }   // (the memory clobber keeps the calls on the right side of it)
constexpr uint64_t kFlushBits = 0x01000000ull;
constexpr bool kFlushModeAvailable = true;
#elif defined(__arm__)
inline uint64_t readFpState() { uint32_t v; asm volatile ("vmrs %0, fpscr" : "=r" (v)); return v; }
inline void writeFpState (uint64_t v) { const uint32_t w = static_cast<uint32_t> (v); asm volatile ("vmsr fpscr, %0" :: "r" (w) : "memory"); }
constexpr uint64_t kFlushBits = 0x01000000ull;
constexpr bool kFlushModeAvailable = true;
#elif defined(__SSE__) || defined(__x86_64__)
inline uint64_t readFpState() { return _mm_getcsr(); }
inline void writeFpState (uint64_t v) { _mm_setcsr (static_cast<unsigned> (v)); }
constexpr uint64_t kFlushBits = 0x8040ull;
constexpr bool kFlushModeAvailable = true;
#else
inline uint64_t readFpState() { return 0; }
inline void writeFpState (uint64_t) {}
constexpr uint64_t kFlushBits = 0;
constexpr bool kFlushModeAvailable = false;
#endif

/** Sets (or clears) flush-to-zero for the scope; the previous state comes back at the end. */
struct FlushMode
{
    uint64_t saved;
    explicit FlushMode (bool fz) : saved (readFpState()) { writeFpState (fz ? (saved | kFlushBits) : (saved & ~kFlushBits)); }
    ~FlushMode() { writeFpState (saved); }
    FlushMode (const FlushMode&) = delete;
    FlushMode& operator= (const FlushMode&) = delete;
};
} // namespace sbtest
