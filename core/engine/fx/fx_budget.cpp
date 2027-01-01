// SynthyBoy - engine: the FX cost budget (fx_budget.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fx_budget.h"
#include "synthyboy/compressor_law.h"

#include <algorithm>

#include "fx_chain.h"

namespace synthyboy
{
namespace synth
{
namespace
{
/* The cost table, in hundredths of a percent of a 128 frame block at 44.1 kHz. Calibration: the MPC Key 61 (Cortex-A17, 1608 MHz, core 3), tier low, Acid Saw Reso with 8 notes, 16 identical instances in
   slots fxi01..16 of the Main rack, cost = (median of the load - median of the base) / 16, one run per config; the
   numbers of the summary of the final runs (compressor multiband Limit 9.4, FX filter model 13 6.5, model 18 4.9, chorus 6.0, compressor Compress 5.5, phaser 4.3, delay hq 4.1, distortion 06 with the pre filter
   3.6, EQ with the second mid band 3.0, utility mono bass 1.5) are used where they are higher than the screening run.
   What was not measured gets a conservative value from the nearest measured one (each is marked "not measured"):
     - chorus voices, delay times, drive and the like: only the default settings were measured; the one figure is used for every setting;
     - distortion filter order 2 (Post): the Pre figure (the same filter runs);
     - EQ without the second mid band, utility without mono bass: the figure with them (the nearest measured one);
     - Flanger: the Chorus figure (the same kind of modulated delay), not measured on the device;
     - Reverb (by type), Hyper / Dimension (by unison, Dimension on), Bode (Blur on), Convolve without an impulse: the cost of the effect alone (m-1331) and 0.72 % for its
       place in the rack (m-1332), plus 25 % reserve;
     - Convolve with an impulse: 20 %, twice its median, because it works in bursts: one block in a hundred takes 34 % (m-1331);
     - Splitters: 1.5 % (Low/High, Mid/Side) and 3 % (Low/Mid/High: two crossovers), the utility mono bass figure per crossover, not measured. */
constexpr int kChorus = 601, kPhaser = 428, kFlanger = kChorus, kBode = 1175, kUtility = 150;
constexpr int kReverb[5] = { 482, 391, 1155, 206, 482 };                  // Plate, Hall, Vintage, Space, Abyss
constexpr int kHyper[8] = { 276, 276, 326, 381, 432, 487, 532, 587 };     // unison 0 .. 7
constexpr int kConvolve[2] = { 83, 2000 };                                // no impulse, any impulse
constexpr int kCompressorBands = 420, kCompressorLimit = 372, kCompressorPeak = 258; // the highest paired Key 61 median cost in m-158 plus 25 % reserve
// delay: [style 0 Mono, 1 Stereo, 2 Ping pong, 3 Mid ping pong, 4 Tap->Delay][hq]
constexpr int kDelay[5][2] = { { 217, 405 }, { 222, 406 }, { 218, 406 }, { 214, 412 }, { 219, 407 } };
// distortion: [type 0 .. 18][filter order None, Pre (Post uses Pre)]; 14 .. 18 (Overdrive, Soft saturation, Stomp box, Sine shaper, Tape) are estimates from the measured rows,
// Soft saturation twice the dearest one (it runs at four times the rate)
constexpr int kDistortion[19][2] = { { 286, 339 }, { 91, 195 }, { 153, 245 }, { 198, 278 }, { 78, 196 }, { 122, 210 }, { 306, 360 }, { 246, 307 },
                                     { 283, 297 }, { 130, 225 }, { 228, 293 }, { 145, 245 }, { 117, 217 }, { 171, 256 },
                                     { 306, 360 }, { 612, 666 }, { 306, 360 }, { 306, 360 }, { 306, 360 } };
// EQ: [only row 1 is read][second mid band on]; the second mid band off was not measured: the figure with it
constexpr int kEq[2][2] = { { 298, 298 }, { 213, 213 } };
// FX filter model 0 .. 28 (the choices of fxfilter.model); 24, 27 and 28 are estimates (the figure of the dearest state variable pair)
constexpr int kFilterModel[29] = { 97, 276, 319, 84, 448, 125, 202, 406, 253, 358, 218, 160, 168, 650, 372, 273, 236, 293, 490, 263, 268, 237, 357, 250, 358, 369, 254, 358, 358 };
// utility: [mono bass on]; off was not measured: the figure with it
constexpr int kUtilityMono[2] = { kUtility, kUtility };

/** The schema rows of the values the cost depends on. */
struct Keys
{
    int reverbType, hyperUnison, convolveIr, multiband, ratio, delayStyle, delayHq, distType, distOrder, eqMid2, filterModel, monoBass;
    Keys()
    {
        reverbType = fxModuleKeyIndex ("reverb.type");
        hyperUnison = fxModuleKeyIndex ("hyperdim.unison");
        convolveIr = fxModuleKeyIndex ("convolve.ir");
        multiband = fxModuleKeyIndex ("compressor.multiband");
        ratio = fxModuleKeyIndex ("compressor.ratio");
        delayStyle = fxModuleKeyIndex ("delay.style");
        delayHq = fxModuleKeyIndex ("delay.hq");
        distType = fxModuleKeyIndex ("distortion.type");
        distOrder = fxModuleKeyIndex ("distortion.filter_order");
        eqMid2 = fxModuleKeyIndex ("eq.mid2.mode");
        filterModel = fxModuleKeyIndex ("fxfilter.model");
        monoBass = fxModuleKeyIndex ("utility.mono_bass");
    }
};

const Keys& keys()
{
    static const Keys k;
    return k;
}

int pick (float v, int hi) noexcept { return std::clamp (static_cast<int> (v + 0.5f), 0, hi); }

/** The cost of module `module`; `get (row)` gives the plain value of a schema row. */
template <class Get>
int costOf (int module, Get&& get) noexcept
{
    const Keys& k = keys();
    switch (module)
    {
        case 0: return kChorus;
        case 1:
        {
            return pick (get (k.multiband), 1) == 1 ? kCompressorBands : get (k.ratio) >= kCompressorLimitRatio * 0.9999f ? kCompressorLimit : kCompressorPeak;
        }
        case 2: return kDelay[pick (get (k.delayStyle), 4)][pick (get (k.delayHq), 1)];
        case 3: return kDistortion[pick (get (k.distType), 18)][pick (get (k.distOrder), 2) == 0 ? 0 : 1];
        case 4: return kEq[1][pick (get (k.eqMid2), 2) == 0 ? 0 : 1];
        case 5: return kFilterModel[pick (get (k.filterModel), 28)];
        case 6: return kFlanger;
        case 7: return kPhaser;
        case 8: return kReverb[pick (get (k.reverbType), 4)];
        case 9: return kHyper[pick (get (k.hyperUnison), 7)];
        case 10: return kUtilityMono[pick (get (k.monoBass), 1)];
        case 11: return kBode;
        case 12: return kConvolve[pick (get (k.convolveIr), 1)];
        case 13: case 15: return 150;
        case 14: return 300;
        default: return 0;
    }
}

struct Item
{
    int ownerRack, ownerKey, ownerPool, ownerIndex, band, key, pool, index, cost, module;
    bool operator< (const Item& o) const noexcept
    {
        if (ownerRack != o.ownerRack) return ownerRack < o.ownerRack;
        if (ownerKey != o.ownerKey) return ownerKey < o.ownerKey;
        if (ownerPool != o.ownerPool) return ownerPool < o.ownerPool;
        if (ownerIndex != o.ownerIndex) return ownerIndex < o.ownerIndex;
        if (band != o.band) return band < o.band;
        if (key != o.key) return key < o.key;
        return index < o.index;
    }
};
} // namespace

int fxModuleCostCenti (int module, const float* values) noexcept
{
    if (module < 0 || module > 15)
        return 0;
    return costOf (module, [values] (int row) { return row >= 0 ? values[row] : 0.0f; });
}

int fxSlotCostCenti (int slot, const float* base) noexcept
{
    const FxInstanceKeys& sk = fxInstanceKeys (slot);
    if (sk.type < 0)
        return 0;
    const int type = std::clamp (static_cast<int> (base[sk.type] + 0.5f), 0, kNumFxInstanceTypes - 1);
    if (type == 0)
        return 0;
    return costOf (type - 1, [&] (int row)
    {
        return row >= 0 && sk.p[row] >= 0 ? fxInstancePlain (type, row, std::clamp (base[sk.p[row]], 0.0f, 1.0f)) : 0.0f;
    });
}

FxBudgetResult FxBudget::evaluate (const float* base, uint32_t fxMask, int budgetPct, bool reverbForceOn) noexcept
{
    const FxIndex& f = fxIndex();
    FxBudgetResult out;
    Item items[kNumFxSplitters + FxPool::kSlots];
    int count = 0;
    bool on[kNumFxSplitters] = {};
    int rack[kNumFxSplitters] = {}, order[kNumFxSplitters] = {};
    for (int s = 0; s < kNumFxSplitters; ++s)
    {
        on[s] = base[f.on[s]] >= 0.5f && (fxMask & (1u << (kNumFxInstanceTypes - 1 + s))) != 0;
        const int r = static_cast<int> (base[f.rack[s]] + 0.5f);
        rack[s] = r >= 0 && r < kNumBusRacks ? r : 0;
        order[s] = std::clamp (static_cast<int> (base[f.order[s]] + 0.5f), 0, kFxOrderMax);
        if (on[s])
            items[count++] = Item { rack[s], order[s], 0, s, 0, order[s], 0, s, fxModuleCostCenti (13 + s, nullptr), 13 + s };
    }
    for (int s = 0; s < FxPool::kSlots; ++s)
    {
        const FxInstanceKeys& k = fxInstanceKeys (s);
        if (k.type < 0 || k.on < 0 || base[k.on] < 0.5f)
            continue;
        const int type = std::clamp (static_cast<int> (base[k.type] + 0.5f), 0, kNumFxInstanceTypes - 1);
        if (type == 0 || (fxMask & (1u << (type - 1))) == 0)
            continue;
        const int r = k.rack >= 0 ? std::clamp (static_cast<int> (base[k.rack] + 0.5f), 0, kNumFxRacks - 1) : 0;
        const int key = k.order >= 0 ? std::clamp (static_cast<int> (base[k.order] + 0.5f), 0, kFxOrderMax) : 0;
        Item it { r, key, 1, s, 0, key, 1, s, fxSlotCostCenti (s, base), type - 1 };
        // where a slot runs: at its own place in a bus, or at the place of the splitter in whose band it sits; the band of a splitter that is off runs nowhere
        if (r >= kNumBusRacks)
        {
            const int splitter = r <= 4 ? 0 : (r <= 7 ? 1 : 2);
            if (! on[splitter])
                continue;
            it.ownerRack = rack[splitter];
            it.ownerKey = order[splitter];
            it.ownerPool = 0;
            it.ownerIndex = splitter;
            it.band = r;
        }
        items[count++] = it;
    }
    for (int i = 1; i < count; ++i) // insertion sort (at most 27 items, no allocation)
    {
        const Item it = items[i];
        int j = i;
        for (; j > 0 && it < items[j - 1]; --j)
            items[j] = items[j - 1];
        items[j] = it;
    }
    const int budget = budgetPct > 0 ? budgetPct * 100 : 0;
    bool closed = false;
    for (int i = 0; i < count; ++i)
    {
        const Item& it = items[i];
        out.requestedCenti += it.cost;
        if (budget > 0 && !fxModuleExemptFromBudget (it.module, reverbForceOn) && (closed || out.admittedCenti + it.cost > budget))
        {
            closed = true;
            out.overSlots |= 1u << it.index; // (only slots: a splitter is exempt)
            continue;
        }
        out.admittedCenti += it.cost;
    }
    return out;
}
} // namespace synth
} // namespace synthyboy
