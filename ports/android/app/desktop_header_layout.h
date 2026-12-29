// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include "panel_placement.h"
namespace muse::android {
struct DesktopHeaderLayout {
    bool full = false;
    double groupLeft = 0.;
    double playbackLeft = 0.;
    int compactCount = 0;
};
inline constexpr double desktopMenuFontSize = 14.;
inline constexpr double desktopMenuSettingsReserve = 48.;
inline double desktopMenuScale(double width, double nominalWidth)
{
    return nominalWidth > 0. ? std::clamp((width - desktopMenuSettingsReserve) / nominalWidth, 0., 1.) : 0.;
}
inline constexpr double desktopPlaybackWidth = 456. - 14.;
inline constexpr double desktopOverviewWidth = 32.;
inline double desktopNavigationTabLimit(double width, int count)
{
    return std::max(0., width - desktopOverviewWidth - 14.) / count;
}
// An inward finger swipe uses the same threshold as other docked grips.
inline bool startsHeaderPlaybackDrag(double dx, double dy, bool touch)
{
    return touch ? dy >= 14. && dy >= std::abs(dx) * 1.2 : std::hypot(dx, dy) >= 5.;
}
inline constexpr double desktopHeaderButtonWidth = 32.;
inline constexpr int desktopCompactButtonCount = 6;
// The desktop toolbar is right-aligned, with its Parts/Mixer group directly before it.
// At narrower logical widths only the highest-priority complete icon slots are shown.
inline DesktopHeaderLayout desktopHeaderLayout(double width, double navigationEnd, double partsMixerWidth)
{
    const double right = std::max(navigationEnd, width - 6.);
    const double room = std::max(0., right - navigationEnd);
    if (room >= desktopOverviewWidth + partsMixerWidth + desktopPlaybackWidth + 8.) {
        const double playback = right - desktopPlaybackWidth;
        return { true, playback - partsMixerWidth - desktopOverviewWidth - 8., playback, 0 };
    }
    const int count = std::clamp(static_cast<int>(std::floor(room / desktopHeaderButtonWidth)), 0, desktopCompactButtonCount);
    return { false, right - count * desktopHeaderButtonWidth, right, count };
}
}
