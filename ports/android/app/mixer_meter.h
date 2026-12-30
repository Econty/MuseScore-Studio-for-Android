// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace muse::android {
// Original VolumePressureMeter.qml: -60..0 dBFS, gradient at 0/.55/.80,
// separate red overload light. Independent of the nonlinear volume fader.
struct MeterRgb {
    int r, g, b;
    constexpr bool operator==(const MeterRgb&) const = default;
};
struct MeterDisplay {
    double progress;
    bool clipped;
};
inline constexpr MeterRgb meterTrack {0x4d,0x4d,0x4d};
inline constexpr MeterRgb meterClipIdle {0x66,0x66,0x66};
inline constexpr MeterRgb meterClipActive {0xff,0x1c,0x1c};
inline constexpr MeterRgb meterGreen {0x26,0xe3,0x86};
inline constexpr MeterRgb meterYellow {0xcb,0xed,0x41};
inline constexpr MeterRgb meterOrange {0xfc,0x82,0x26};

inline MeterDisplay meterDisplay(double peak)
{
    if (!std::isfinite(peak) || peak <= 0.) return {0.,false};
    const double db = 20.*std::log10(peak);
    return {std::clamp((db+60.)/60.,0.,1.),peak>=1.};
}

inline MeterRgb meterGradient(double fraction)
{
    fraction = std::clamp(fraction,0.,1.);
    const auto mix=[](MeterRgb a,MeterRgb b,double f) {
        const auto channel=[&](int x,int y){return int(std::lround(x+(y-x)*f));};
        return MeterRgb{channel(a.r,b.r),channel(a.g,b.g),channel(a.b,b.b)};
    };
    if (fraction<=.55) return mix(meterGreen,meterYellow,fraction/.55);
    if (fraction<=.80) return mix(meterYellow,meterOrange,(fraction-.55)/.25);
    return meterOrange;
}
}
