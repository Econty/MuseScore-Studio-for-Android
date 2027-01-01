// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>

namespace muse::android {
// One centered, round radio indicator. No group translation, no row backing.
// The input is the already eased shared ButtonMotion scalar (0..1).
struct RadioIndicatorArtwork {
    double ringOpacity;
    double dotDiameterFactor;
    double dotOpacity;
};
inline RadioIndicatorArtwork radioIndicatorArtwork(double progress)
{
    const double p=std::clamp(progress,0.,1.);
    return {p,.5*p,p};
}
}
