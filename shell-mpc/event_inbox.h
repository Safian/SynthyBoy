// SynthyBoy - MPC shell: the hand-over of the host's MIDI events to the audio thread (effProcessEvents -> processReplacing). A fixed ring: the producer side (whichever thread the host
// calls effProcessEvents from; several producers claim slots lock-free with a compare-exchange on the head, no producer ever waits for another) pushes, the audio thread pops at the start of its block. No lock and no
// allocation on the audio thread; an event is delivered exactly once and in the order it was pushed, with its sample offset (the offset counts from the start of the block that takes it over).
// Dedicated space is reserved for essential events. PlaybackInbox also fences off queued events on a stop or on an essential-event loss.
// Tested by shell-mpc/tests/event_inbox_host.cpp.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace synthyboy_mpc {

/** E must be trivially copyable and have `bool isEssential() const`-like classification through the predicate given to push (keeps this header free of the core's headers). */
template <class E, size_t N = 4096>
class EventInbox {
    static_assert ((N & (N - 1)) == 0, "N is a power of two");
    static_assert (std::atomic<size_t>::is_always_lock_free, "lock-free indices");
public:
    EventInbox() noexcept {
        for (size_t i = 0; i < N; ++i)
            slots[i].seq.store (i, std::memory_order_relaxed);
    }
    /** Any thread, lock-free (a bounded MPSC ring with a sequence word per slot: a producer stalled or preempted inside its push never blocks another producer or the audio thread).
        `essential`: a release or stop (still accepted when the ring is nearly full). False when the event was dropped. */
    bool push (const E& e, bool essential) noexcept {
        size_t h = head.load (std::memory_order_relaxed);
        for (;;) {
            Slot& s = slots[h & (N - 1)];
            const size_t seq = s.seq.load (std::memory_order_acquire);
            const std::ptrdiff_t diff = static_cast<std::ptrdiff_t> (seq - h);
            if (diff == 0) {
                if (! essential && (h - tail.load (std::memory_order_acquire)) >= N - kReserve) {
                    dropped.fetch_add (1u, std::memory_order_relaxed);
                    return false;
                }
                if (head.compare_exchange_weak (h, h + 1, std::memory_order_relaxed)) {
                    s.data = e;
                    s.seq.store (h + 1, std::memory_order_release);
                    return true;
                }
                // h was reloaded by the failed exchange
            } else if (diff < 0) {
                dropped.fetch_add (1u, std::memory_order_relaxed);   // the ring is full
                return false;
            } else
                h = head.load (std::memory_order_relaxed);
        }
    }
    /** The audio thread only: the next event, false when there is none. */
    bool pop (E& out) noexcept {
        const size_t t = tail.load (std::memory_order_relaxed);
        Slot& s = slots[t & (N - 1)];
        if (s.seq.load (std::memory_order_acquire) != t + 1)
            return false;
        out = s.data;
        tail.store (t + 1, std::memory_order_release);
        s.seq.store (t + N, std::memory_order_release);
        return true;
    }
    size_t size() const noexcept { return head.load (std::memory_order_acquire) - tail.load (std::memory_order_acquire); }
    unsigned droppedCount() const noexcept { return dropped.load (std::memory_order_relaxed); }

private:
    static constexpr size_t kReserve = 256;   // the last slots are for releases and stops
    struct Slot { std::atomic<size_t> seq { 0 }; E data {}; };
    Slot slots[N];
    std::atomic<size_t> head { 0 }, tail { 0 };
    std::atomic<unsigned> dropped { 0 };
};

/** Fences the old MIDI stream without needing a free ring slot. The consumer handles
    the discontinuity with All Sound Off before it renders any of the surviving events. */
template <class E, size_t N = 4096>
class PlaybackInbox
{
    static_assert (std::atomic<uint32_t>::is_always_lock_free, "lock-free playback epoch");
    struct Stamped { E event {}; uint32_t epoch = 0; };

public:
    bool push (const E& event, bool essential) noexcept
    {
        const Stamped stamped { event, producerEpoch.load (std::memory_order_acquire) };
        if (queue.push (stamped, essential))
            return true;
        if (essential)
        {
            // A delayed producer from before a stop cannot cancel the restarted stream.
            uint32_t epoch = stamped.epoch;
            producerEpoch.compare_exchange_strong (epoch, epoch + 1, std::memory_order_release, std::memory_order_relaxed);
        }
        return false;
    }

    void stop() noexcept { producerEpoch.fetch_add (1, std::memory_order_release); }

    /** The audio thread only. Stop takes a separate slot even for a full block. Scan
        at most one ring's worth of events, including any discarded old entries. */
    size_t drain (E* events, size_t capacity, bool& stopped) noexcept
    {
        size_t count = 0;
        stopped = false;
        const auto update = [&] (uint32_t epoch)
        {
            if (static_cast<int32_t> (epoch - consumerEpoch) > 0)
            {
                consumerEpoch = epoch;
                count = 0;
                stopped = true;
            }
        };
        for (size_t attempts = 0; attempts < N; ++attempts)
        {
            update (producerEpoch.load (std::memory_order_acquire));
            Stamped next;
            if (count == capacity || ! queue.pop (next))
                break;
            update (next.epoch);
            if (next.epoch == consumerEpoch)
                events[count++] = next.event;
        }
        update (producerEpoch.load (std::memory_order_acquire));
        return count;
    }

private:
    EventInbox<Stamped, N> queue;
    std::atomic<uint32_t> producerEpoch { 0 };
    uint32_t consumerEpoch = 0;
};

/** Audio-thread storage for one block. The extra slot is for the stop marker.
    The left side of any merge fits in half a block. No temporary allocation. */
template <class E, size_t Capacity = 1024>
class AudioEventBuffer
{
    static_assert (Capacity > 1 && (Capacity & (Capacity - 1)) == 0, "power-of-two event capacity");
public:
    static constexpr size_t kHostCapacity = Capacity;
    E slots[Capacity + 1];
    size_t count = 0;

    // Clamp before ordering: events that collapse onto the last frame retain arrival order.
    // The host gives a positive frame count. A stop precedes even frame-zero events.
    template <size_t N>
    void receive (PlaybackInbox<E, N>& inbox, int32_t frames, const E& stop) noexcept
    {
        bool stopped = false;
        count = inbox.drain (slots, Capacity, stopped);
        bool ordered = true;
        for (size_t i = 0; i < count; ++i)
        {
            slots[i].frame = std::clamp (slots[i].frame, int32_t { 0 }, frames - 1);
            if (i && slots[i].frame < slots[i - 1].frame)
                ordered = false;
        }
        if (! ordered)
            sortBlock();
        if (stopped)
        {
            std::move_backward (slots, slots + count, slots + count + 1);
            slots[0] = stop;
            ++count;
        }
    }

private:
    E scratch[Capacity / 2];

    // Keep insertion linear for almost ordered blocks. Once the shift budget
    // is spent, finish only short runs (the prefix is already ordered) and merge.
    // A tie takes the left event first. An untouched right suffix stays in place.
    void sortBlock() noexcept
    {
        constexpr size_t run = 16;
        size_t shifts = 0;
        for (size_t i = 1; i < count; ++i)
        {
            if (slots[i - 1].frame <= slots[i].frame)
                continue;
            const size_t begin = shifts < count ? 0 : (i / run) * run;
            const E key = slots[i];
            size_t j = i;
            while (j > begin && slots[j - 1].frame > key.frame)
            {
                slots[j] = slots[j - 1];
                --j;
            }
            slots[j] = key;
            shifts += i - j;
        }
        if (shifts < count)
            return;
        for (size_t width = run; width < count; width *= 2)
            for (size_t begin = 0; begin + width < count; begin += 2 * width)
            {
                const size_t middle = begin + width;
                if (slots[middle - 1].frame <= slots[middle].frame)
                    continue;
                const size_t end = std::min (middle + width, count);
                std::copy_n (slots + begin, width, scratch);
                size_t left = 0, right = middle, dest = begin;
                while (left < width && right < end)
                    slots[dest++] = slots[right].frame < scratch[left].frame ? slots[right++] : scratch[left++];
                std::copy (scratch + left, scratch + width, slots + dest);
            }
    }
};

} // namespace synthyboy_mpc
