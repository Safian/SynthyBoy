// SynthyBoy - engine: the laws of the effects for their pictures (see synthyboy/fx_picture.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/fx_picture.h"

#include <algorithm>
#include <cmath>

#include "fx_effects.h"

namespace synthyboy::fxpicture
{
namespace
{
template <int T>
float shaped (synth::DistortionDrive d, float z, const float* const* curves) noexcept { return synth::distortionCurve<T> (z, d.g, d.h, curves); }
} // namespace

Mix rackMix (float mix) noexcept
{
    const synth::MixGains g (mix);
    return { g.dry, g.wet };
}

float distortion (int type, float drive, int stages, float x, const float* const* curves) noexcept
{
    using namespace synth;
    const DistortionDrive d = distortionDrive (type, drive, 48000.0f);
    const float z = x * (0.5f / kDistortionFullScale);
    float y = z;
    switch (type)
    {
#define SB_PICTURE(T) case T: y = shaped<T> (d, z, curves); break;
        SB_PICTURE (kDistSoftClip) SB_PICTURE (kDistHardClip) SB_PICTURE (kDistLinearFold) SB_PICTURE (kDistSineFold) SB_PICTURE (kDistBitCrush) SB_PICTURE (kDistTube)
        SB_PICTURE (kDistDiode1) SB_PICTURE (kDistDiode2) SB_PICTURE (kDistZeroSquare) SB_PICTURE (kDistAsym) SB_PICTURE (kDistRectify) SB_PICTURE (kDistXShaper)
        SB_PICTURE (kDistXShaperAsym) SB_PICTURE (kDistSoftSaturation) SB_PICTURE (kDistStompBox) SB_PICTURE (kDistSineShaper) SB_PICTURE (kDistTape)
#undef SB_PICTURE
        case kDistDownSample: y = z * d.g; break;
        case kDistOverdrive:
            y = z * kOverdriveIn;
            for (int k = std::clamp (stages, 1, 16); k > 0; --k)
            {
                const float level = std::fabs (y);
                if (level > d.h)
                    y *= std::pow (d.h / level, kOverdriveSlope);
                y = shaped<kDistOverdrive> (d, y, curves);
            }
            y *= kOverdriveOut;
            break;
        default: break;
    }
    return y * kDistortionFullScale;
}

} // namespace synthyboy::fxpicture
