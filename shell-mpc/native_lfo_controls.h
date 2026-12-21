// SynthyBoy - append-only native control contract for the standalone LFO tab.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace synthyboy_mpc::nativeui::lfo
{
enum Field
{
    kShape, kStyle, kSmooth, kSmoothTime, kLayout,
    kRate, kDivision, kRise, kSync, kMode, kRandomMode, kPhase, kDelay, kHost,
    kDirection, kSwing, kStereo, kMono, kRandomStereo, kTranspose, kTune, kTiming, kView, kCount
};
constexpr int kInstances = 14, kStandard = 10, kLayoutLast = 6;
constexpr int kShapeLast = 12;
/** kView is a two-way radio (PLAY 0, EDIT 1). Replayed gestures keep the requested view. */
/** kTiming is the five-row radio of the LFO tab: HZ, BPM, BPM dotted, BPM triplet, KEY (the sync values 0 .. 4; the normalised value is the sync over four). */
/** The native BPM LED has a single face; expose the actual timing in the division readout. */
inline const char* divisionVariantSuffix (float syncNorm, int division) noexcept
{
    const int sync = static_cast<int> (std::lround (syncNorm * 4.0f));
    return division == 0 ? "" : sync == 2 ? " D" : sync == 3 ? " T" : "";
}
constexpr const char* kNames[kCount] = {
    "LFO Waveform", "RND Style", "LFO Smooth", "LFO Smooth Time", "LFO Layout",
    "LFO Rate", "LFO Division", "LFO Rise", "LFO Sync", "LFO Mode", "RND Mode", "LFO Phase", "LFO Delay",
    "LFO Host", "LFO Direction", "LFO Swing", "LFO Stereo", "LFO Mono", "RND Stereo", "LFO Transpose", "LFO Tune", "LFO Timing", "LFO View"
};
// The host reads metadata from instance 1. The overlay binds the same suffix to its selected instance.
constexpr const char* kKeys[] = {
    "lfo1.shape", "rlfo1.style", "lfo1.smooth", "lfo1.smooth_time", nullptr,
    "lfo1.rate", "lfo1.division", "lfo1.fade_in", "lfo1.sync", "lfo1.sync_type", "rlfo1.sync_type",
    "lfo1.phase", "lfo1.delay", "lfo1.host", "lfo1.direction", "lfo1.swing", "lfo1.stereo",
    "lfo1.mono", "rlfo1.stereo", "lfo1.keytrack_transpose", "lfo1.keytrack_tune", nullptr, nullptr
};
static_assert (sizeof kKeys / sizeof *kKeys == kCount);

struct ViewState
{
    int selection = 0;   // 1..14, zero while hidden
    int layout = 0;      // hidden, standard Hz/BPM/key, then RND Hz/BPM/key
    uint64_t preset = 0;
    uint32_t fields = 0;
    std::array<float, kCount> values {};
    bool operator== (const ViewState& other) const noexcept
    {
        return selection == other.selection && layout == other.layout && preset == other.preset && fields == other.fields;
    }
};
static_assert (kCount <= 24, "the active field mask shares the low bits of a 64-bit publication");
constexpr uint32_t bit (int field) noexcept { return uint32_t { 1 } << field; }

/** Native writes belong to the exact view announced to the host. Leaving the tab,
    changing the instance or opening a panel invalidates pending host gestures. */
class Bank
{
public:
    // The overlay and cold presentation share the shell's presentation lock.
    // Read-only seeds never replace the overlay thread's gesture identity.
    void publish (const ViewState& next, bool interactive = true) noexcept
    {
        const bool changed = ! publication() || !(view_ == next);
        if (changed || ! interactive)
            retire();
        if (interactive)
            view_ = next;
        for (int field = 0; field < kCount; ++field)
            values_[field].store (next.values[field], std::memory_order_relaxed);
        if (changed)
        {
            if (++revision_ == 0)
                ++revision_;
            presentation_ = next.layout > 0 ? (static_cast<uint64_t> (revision_) << 32) | next.fields : 0;
            if (interactive)
                publication_.store (presentation_, std::memory_order_release);
        }
    }

    // Only the presentation lock's owner reads these. Host writers use publication().
    uint64_t presentation() const noexcept { return presentation_; }
    bool activeFor (uint64_t preset) const noexcept { return publication() && view_.preset == preset; }
    void retire() noexcept { publication_.store (0, std::memory_order_release); }

    float value (int field) const noexcept { return values_[field].load (std::memory_order_relaxed); }
    uint64_t publication() const noexcept { return publication_.load (std::memory_order_acquire); }
    void report (uint64_t active) noexcept { announced_.store (active, std::memory_order_release); }

    // The RND radio presents all tempo variants as BPM. Re-selecting BPM retains
    // the actual dotted/triplet sync, while entering BPM from Hz or Key picks straight.
    static float rndTiming (int layout) noexcept
    {
        return layout >= 4 && layout <= kLayoutLast ? (layout - 4) * 0.5f : 0.0f;
    }

    void postRndTiming (float value) noexcept
    {
        const uint64_t active = publication();
        if (! active || ! std::isfinite (value) || value < 0 || value > 1)
            return;
        const int layout = static_cast<int> (std::lround (this->value (kLayout) * kLayoutLast));
        const int next = static_cast<int> (std::lround (value * 2));
        if (layout < 4 || layout > kLayoutLast)
            return;
        // A quick return to the displayed family cancels an unconsumed edit of
        // this publication only. Replayed display values never arm a new write.
        if (next == layout - 4)
        {
            uint64_t pending = pending_[kSync].load (std::memory_order_acquire);
            if ((pending & kRevisionMask) == (active & kRevisionMask))
                pending_[kSync].compare_exchange_strong (pending, 0, std::memory_order_acq_rel);
            return;
        }
        post (kSync, next == 1 ? 0.25f : static_cast<float> (next) * 0.5f, active);
    }

    void post (int field, float value, uint64_t expected = 0) noexcept
    {
        if (! std::isfinite (value) || value < 0.0f || value > 1.0f || field < 0 || field >= kCount)
            return;
        const uint64_t active = publication();
        if ((expected && active != expected) || (active & bit (field)) == 0 || announced_.load (std::memory_order_acquire) != active
            || (field == kSmoothTime && this->value (kSmooth) < 0.5f))
            return;
        uint32_t bits;
        std::memcpy (&bits, &value, sizeof bits);
        const uint64_t next = (active & kRevisionMask) | bits;
        enqueue (pending_[field], active, next);
    }

    // TARGETS is a header gesture bound to the announced page, not a value field.
    void postTargets() noexcept
    {
        const auto active = publication();
        if (active && announced_.load (std::memory_order_acquire) == active)
            enqueue (targets_, active, active);
    }

    bool takeTargets (const ViewState& wanted) noexcept
    {
        const auto pending = targets_.exchange (0, std::memory_order_acq_rel);
        return pending && pending == publication() && wanted == view_;
    }

    bool take (const ViewState& wanted, int field, float& value) noexcept
    {
        if (field < 0 || field >= kCount)
            return false;
        const uint64_t pending = pending_[field].exchange (0, std::memory_order_acq_rel);
        if (pending == 0 || !(wanted == view_) || (wanted.fields & bit (field)) == 0
            || (pending & kRevisionMask) != (publication() & kRevisionMask))
            return false;
        const auto bits = static_cast<uint32_t> (pending);
        std::memcpy (&value, &bits, sizeof value);
        return true;
    }

private:
    void enqueue (std::atomic<uint64_t>& slot, uint64_t active, uint64_t next) noexcept
    {
        uint64_t pending = slot.load (std::memory_order_relaxed);
        // A writer for the previous view cannot overwrite a newer gesture.
        while (publication() == active
               && ! slot.compare_exchange_weak (pending, next, std::memory_order_release, std::memory_order_relaxed))
        {}
    }

    static constexpr uint64_t kRevisionMask = UINT64_C (0xffffffff00000000);
    ViewState view_;  // only the overlay thread writes this
    uint32_t revision_ = 0;
    std::atomic<uint64_t> publication_ { 0 }, announced_ { 0 }, targets_ { 0 }, pending_[kCount] {};
    uint64_t presentation_ = 0;
    std::atomic<float> values_[kCount] {};
};
}
