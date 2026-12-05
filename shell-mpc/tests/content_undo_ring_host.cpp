// Acceptance test of shell-mpc/content_undo_ring.h (the revision ring behind the MPC's UNDO / REDO of curve and shape edits, kContentUndoRev).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
// No CMake, no engine headers: built and run by run_content_undo_ring_test.sh, also under ThreadSanitizer. Exit 0 = all checks pass.
#include "content_undo_ring.h"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>

namespace
{
// Deliberately without operator==: the ring must not compare contents.
struct Doc
{
    int v = -1;
    std::string s;
};
Doc doc (int v) { return { v, "doc" + std::to_string (v) }; }

int failures = 0;
void check (bool ok, const char* what, int line)
{
    if (! ok)
    {
        std::printf ("FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define CHECK(x) check ((x), #x, __LINE__)

template <class Ring>
bool holds (const Ring& r, int rev, int v)
{
    const Doc* d = r.find (rev);
    return d != nullptr && d->v == v && d->s == "doc" + std::to_string (v);
}

using Ring = synthyboy_mpc::ContentUndoRing<Doc>;
using Ring4 = synthyboy_mpc::ContentUndoRing<Doc, 4>;

static_assert (noexcept (std::declval<const Ring&>().rev()), "rev() is noexcept");
static_assert (noexcept (std::declval<const Ring&>().find (0)), "find() is noexcept");
static_assert (std::is_same<decltype (std::declval<const Ring&>().find (0)), const Doc*>::value, "find() returns const Content*");
static_assert (std::is_same<decltype (std::declval<Ring&>().commit (Doc {})), int>::value, "commit() returns int");
static_assert (std::is_same<decltype (std::declval<Ring&>().moveTo (0, std::declval<Doc&>())), bool>::value, "moveTo() returns bool");
static_assert (Ring::kSlots == 64 && Ring4::kSlots == 4, "kSlots is the Slots template argument, 64 by default");

void testEmptyAndSeed()
{
    Ring r;
    CHECK (r.rev() == 0);
    CHECK (r.find (0) == nullptr);
    r.seed (doc (10));
    CHECK (r.rev() == 0);
    CHECK (holds (r, 0, 10));
    r.seed (doc (11));   // the revision already has a slot: nothing changes
    CHECK (holds (r, 0, 10));
    CHECK (r.commit (doc (12)) == 1);
    CHECK (r.rev() == 1);
    CHECK (holds (r, 0, 10));
    CHECK (holds (r, 1, 12));
}

void testResetCommitFind()
{
    Ring r;
    r.reset (doc (0));
    CHECK (r.rev() == 0);
    CHECK (holds (r, 0, 0));
    CHECK (r.find (1) == nullptr);
    CHECK (r.find (-1) == nullptr);
    CHECK (r.find (256) == nullptr);
    CHECK (r.commit (doc (1)) == 1);
    CHECK (r.commit (doc (2)) == 2);
    CHECK (r.commit (doc (3)) == 3);
    CHECK (r.rev() == 3);
    for (int i = 0; i <= 3; ++i)
        CHECK (holds (r, i, i));
    r.reset (doc (50));   // a loaded state: the history is gone
    CHECK (r.rev() == 0);
    CHECK (holds (r, 0, 50));
    for (int i = 1; i <= 3; ++i)
        CHECK (r.find (i) == nullptr);
}

void testMoveTo()
{
    Ring r;
    r.reset (doc (0));
    r.commit (doc (1));
    r.commit (doc (2));
    Doc out = doc (99);
    CHECK (! r.moveTo (2, out));    // already there
    CHECK (out.v == 99 && r.rev() == 2);
    CHECK (! r.moveTo (7, out));    // unknown revision
    CHECK (out.v == 99 && r.rev() == 2);
    CHECK (! r.moveTo (-1, out));
    CHECK (! r.moveTo (256, out));
    CHECK (out.v == 99 && r.rev() == 2);
    CHECK (r.moveTo (1, out));      // undo
    CHECK (out.v == 1 && out.s == "doc1" && r.rev() == 1);
    CHECK (r.moveTo (2, out));      // redo
    CHECK (out.v == 2 && r.rev() == 2);
    CHECK (r.moveTo (0, out));      // two steps back at once
    CHECK (out.v == 0 && r.rev() == 0);
    CHECK (holds (r, 0, 0) && holds (r, 1, 1) && holds (r, 2, 2));   // moving does not drop anything
}

// The bug of the embedded ring: after an undo, a new commit reuses the revision number of the abandoned redo step, and the lookup returned the old content.
void testRedoBranchIsDropped()
{
    Ring r;
    r.reset (doc (0));
    r.commit (doc (1));
    r.commit (doc (2));
    r.commit (doc (3));
    Doc out;
    CHECK (r.moveTo (1, out));
    CHECK (r.commit (doc (20)) == 2);
    CHECK (r.rev() == 2);
    CHECK (holds (r, 2, 20));          // not the abandoned doc (2)
    CHECK (r.find (3) == nullptr);     // the abandoned redo branch is gone
    CHECK (holds (r, 0, 0) && holds (r, 1, 1));
    CHECK (r.moveTo (1, out) && out.v == 1);
    CHECK (r.moveTo (2, out) && out.v == 20);
    CHECK (! r.moveTo (3, out));
    CHECK (out.v == 20 && r.rev() == 2);
    // undo to the very first revision, then commit: every later step is dropped
    CHECK (r.moveTo (0, out));
    CHECK (r.commit (doc (30)) == 1);
    CHECK (holds (r, 0, 0) && holds (r, 1, 30));
    CHECK (r.find (2) == nullptr);
}

void testCapacity()
{
    Ring4 r;
    r.reset (doc (0));
    for (int i = 1; i <= 3; ++i)
        r.commit (doc (i));
    for (int i = 0; i <= 3; ++i)
        CHECK (holds (r, i, i));       // four slots, four revisions
    r.commit (doc (4));                // the oldest (revision 0) is overwritten
    CHECK (r.find (0) == nullptr);
    for (int i = 1; i <= 4; ++i)
        CHECK (holds (r, i, i));
    Doc out;
    CHECK (! r.moveTo (0, out));
    CHECK (r.rev() == 4);

    // a commit after an undo fills the slots the dropped redo branch left empty: the older revisions stay
    Ring4 e;
    e.reset (doc (0));
    for (int i = 1; i <= 3; ++i)
        e.commit (doc (i));
    CHECK (e.moveTo (1, out));
    CHECK (e.commit (doc (20)) == 2);   // drops revisions 2 and 3, uses one of their slots
    CHECK (holds (e, 0, 0) && holds (e, 1, 1) && holds (e, 2, 20));
    CHECK (e.commit (doc (30)) == 3);   // the other empty slot
    CHECK (holds (e, 0, 0) && holds (e, 1, 1) && holds (e, 2, 20) && holds (e, 3, 30));
    CHECK (e.commit (doc (40)) == 4);   // full again: the one stored first (revision 0) goes
    CHECK (e.find (0) == nullptr && holds (e, 1, 1) && holds (e, 4, 40));

    Ring big;
    big.reset (doc (0));
    for (int i = 1; i <= 100; ++i)
        CHECK (big.commit (doc (i)) == i);
    CHECK (big.rev() == 100);
    for (int i = 37; i <= 100; ++i)
        CHECK (holds (big, i, i));     // the last 64
    CHECK (big.find (36) == nullptr);
    CHECK (big.find (0) == nullptr);
}

void testWrap()
{
    Ring r;
    r.reset (doc (0));
    for (int i = 1; i <= 300; ++i)
        CHECK (r.commit (doc (i)) == (i & 0xFF));
    CHECK (r.rev() == 44);             // 300 & 0xFF
    CHECK (holds (r, 44, 300));
    CHECK (holds (r, 0, 256));         // revision 0 after the wrap is commit 256
    CHECK (holds (r, 255, 255));
    CHECK (holds (r, 237, 237));       // the oldest kept: commit 300 - 63
    CHECK (r.find (236) == nullptr);
    Doc out;
    CHECK (r.moveTo (255, out) && out.v == 255 && r.rev() == 255);
    CHECK (r.commit (doc (1000)) == 0);
    CHECK (holds (r, 0, 1000));        // not commit 256 (dropped with the redo branch)
    CHECK (r.find (1) == nullptr);
}

// rev() is read by the host's getParameter thread without the lock the writers hold: ThreadSanitizer must stay silent.
void testReaderThread()
{
    Ring r;
    r.reset (doc (0));
    std::mutex m;
    std::atomic<bool> stop { false };
    std::atomic<int> bad { 0 };
    std::thread reader ([&] {
        while (! stop.load (std::memory_order_acquire))
        {
            const int v = r.rev();
            if (v < 0 || v > 255)
                bad.fetch_add (1, std::memory_order_relaxed);
        }
    });
    Doc out;
    for (int i = 1; i <= 2000; ++i)
    {
        std::lock_guard<std::mutex> g (m);
        r.commit (doc (i));
        if (i % 7 == 0)
            r.moveTo ((r.rev() + 255) & 0xFF, out);
    }
    stop.store (true, std::memory_order_release);
    reader.join();
    CHECK (bad.load() == 0);
}
} // namespace

int main()
{
    testEmptyAndSeed();
    testResetCommitFind();
    testMoveTo();
    testRedoBranchIsDropped();
    testCapacity();
    testWrap();
    testReaderThread();
    if (failures != 0)
    {
        std::printf ("content_undo_ring_host: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf ("content_undo_ring_host: PASS\n");
    return 0;
}
