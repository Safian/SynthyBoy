// SynthyBoy - own engine tests: the frozen reference of the reverb (docs/plans/reverb-convolve.md task T04).
// fxopt_reverb_ref_matches_live_at_pin proves, while nothing has changed yet, that the copy equals the live reverb bit for bit (gate V0 then pins the checksums into kGolden and deletes this case).
// fxopt_reverb_reference_is_original asserts the checksums against kGolden for ever after (while kGolden is empty it prints UNPINNED and passes).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>
#include <map>
#include <string>

#include "fx/fx_reverb.h"
#include "fxopt_reverb_util.h"
#include "ref/reverb_reference.h"
#include "test_runner.h"

using synthyboy::own::Reverb;
using RefReverb = synthyboy::own::ref::Reverb;

namespace
{
// "type=<t> room=<r> sr=<sr> set=<D|S>" -> the checksum of the reference render (pinned with -ffp-contract=off)
const std::map<std::string, uint64_t> kGolden = {
    { "type=0 room=2 sr=44100 set=D", 0x356a7d7e69940925ull },
    { "type=1 room=2 sr=44100 set=D", 0x7ec3ff3e9928c441ull },
    { "type=2 room=2 sr=44100 set=D", 0xd3cddd67db4ec71full },
    { "type=3 room=2 sr=44100 set=D", 0xc2a40ff2f1304cb6ull },
    { "type=4 room=0 sr=44100 set=D", 0x4f7d733707d3b4d0ull },
    { "type=4 room=1 sr=44100 set=D", 0x8dddcf868e9dc046ull },
    { "type=4 room=2 sr=44100 set=D", 0x24e0fb26e9a8d37cull },
    { "type=4 room=3 sr=44100 set=D", 0x9ecce950fe762e16ull },
    { "type=4 room=4 sr=44100 set=D", 0x0e2a202df8cafbd8ull },
    { "type=5 room=2 sr=44100 set=D", 0xf9505c75d01903fcull },
    { "type=0 room=2 sr=44100 set=S", 0xe2830811804fa6ecull },
    { "type=1 room=2 sr=44100 set=S", 0xe978e27b353d8ab9ull },
    { "type=2 room=2 sr=44100 set=S", 0x3448ada2071e1aa5ull },
    { "type=3 room=2 sr=44100 set=S", 0xdccb513dd7b3d69cull },
    { "type=4 room=0 sr=44100 set=S", 0x27c13ea17e92eed1ull },
    { "type=4 room=1 sr=44100 set=S", 0xf274b6d4df8e10e5ull },
    { "type=4 room=2 sr=44100 set=S", 0xcb43793dad2a3628ull },
    { "type=4 room=3 sr=44100 set=S", 0xebdbeac095a8d605ull },
    { "type=4 room=4 sr=44100 set=S", 0x826253cc9c591c45ull },
    { "type=5 room=2 sr=44100 set=S", 0x13525b72f9299265ull },
    { "type=0 room=2 sr=48000 set=D", 0x3669e3c2fe329022ull },
    { "type=1 room=2 sr=48000 set=D", 0xea3a937b99c7285dull },
    { "type=2 room=2 sr=48000 set=D", 0x302f6d0c1deb6f7bull },
    { "type=3 room=2 sr=48000 set=D", 0x6b995242c517d359ull },
    { "type=4 room=0 sr=48000 set=D", 0x9a03cf0369dec65eull },
    { "type=4 room=1 sr=48000 set=D", 0x2f68acd90902ea9bull },
    { "type=4 room=2 sr=48000 set=D", 0x5d8a6d501ffc5ee5ull },
    { "type=4 room=3 sr=48000 set=D", 0x027ccdaf0eb55348ull },
    { "type=4 room=4 sr=48000 set=D", 0x8710981e2ff2d3cfull },
    { "type=5 room=2 sr=48000 set=D", 0x3af0edddd6d1c657ull },
    { "type=0 room=2 sr=48000 set=S", 0xaad4ff0b63858fc0ull },
    { "type=1 room=2 sr=48000 set=S", 0xdefd1c9de6bedd7full },
    { "type=2 room=2 sr=48000 set=S", 0xfb627ae967fb9419ull },
    { "type=3 room=2 sr=48000 set=S", 0xbdde9fe643fbe3baull },
    { "type=4 room=0 sr=48000 set=S", 0x6c74a7073ff8a669ull },
    { "type=4 room=1 sr=48000 set=S", 0x3957ceb84a09aacbull },
    { "type=4 room=2 sr=48000 set=S", 0x9db36252cf45a820ull },
    { "type=4 room=3 sr=48000 set=S", 0x44d8f52527344016ull },
    { "type=4 room=4 sr=48000 set=S", 0xa62d414cebf349f5ull },
    { "type=5 room=2 sr=48000 set=S", 0xddf0fbe798ac7d81ull },
};

std::string keyOf (int type, int room, int sr, char set)
{
    char b[96];
    std::snprintf (b, sizeof b, "type=%d room=%d sr=%d set=%c", type, room, sr, set);
    return b;
}
} // namespace

TEST (fxopt_reverb_reference_is_original)
{
    if (kGolden.empty())
    {
        std::printf ("REVERB-REF UNPINNED\n");
        return;
    }
    for (const int sr : { 44100, 48000 })
    {
        const fxopt::Program in = fxopt::makeProgram (static_cast<size_t> (3 * sr), static_cast<double> (sr), 7);
        for (const char set : { 'D', 'S' })
            for (const auto& tc : fxopt::reverbCases())
            {
                const auto it = kGolden.find (keyOf (tc.first, tc.second, sr, set));
                CHECK (it != kGolden.end());
                if (it == kGolden.end())
                    continue;
                const fxopt::Program ref = fxopt::renderReverb<RefReverb> (fxopt::reverbParams<RefReverb::Params> (set, tc.first, tc.second), sr, in, 32);
                CHECK_EQ (fxopt::hashProgram (ref), it->second);
            }
    }
}
