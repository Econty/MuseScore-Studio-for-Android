// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include "panel_placement.h"
#include "docked_playback_layout.h"
namespace muse::android {
struct DesktopHeaderLayout {
    bool full = false;
    double groupLeft = 0.;
    double playbackLeft = 0.;
    int compactCount = 0;
    bool playbackInline = false;
};
inline constexpr double desktopMenuFontSize = 14.;
inline constexpr double desktopMenuSettingsReserve = 48.;
inline double desktopMenuScale(double width, double nominalWidth)
{
    return nominalWidth > 0. ? std::clamp((width - desktopMenuSettingsReserve) / nominalWidth, 0., 1.) : 0.;
}
inline constexpr double desktopPlaybackWidth = dockedPlaybackNaturalWidth()+68.;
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
inline constexpr int desktopCompactButtonCount = 5;
// Window overview, Parts and Mixer are a separate rightmost group.
// At narrower logical widths only the highest-priority complete icon slots are shown.
inline DesktopHeaderLayout desktopHeaderLayout(double width, double navigationEnd, double partsMixerWidth, bool playbackToolbar = true)
{
    const double right = std::max(navigationEnd, width - 6.);
    const double room = std::max(0., right - navigationEnd);
    const double nonTransport = desktopOverviewWidth+partsMixerWidth+8.;
    const bool inlinePlayback = playbackToolbar && room >= nonTransport + desktopPlaybackWidth;
    const double transportWidth = inlinePlayback ? desktopPlaybackWidth : 68.;
    if (room >= nonTransport + transportWidth) {
        const double group = right - desktopOverviewWidth - partsMixerWidth;
        const double playback = group - 8. - transportWidth;
        return { true, group, playback, 0, inlinePlayback };
    }
    const int count = std::clamp(static_cast<int>(std::floor(room / desktopHeaderButtonWidth)),0,desktopCompactButtonCount);
    return { false,right-count*desktopHeaderButtonWidth,right,count,false };
}
// The original transport may only dock back to the fixed upper-right toolbar.
struct PlaybackHeaderDockTarget {
    double left = 0., top = 0., right = 0., bottom = 0.;
    constexpr bool valid() const { return right > left && bottom > top; }
    // A generous inward magnetic band makes the target usable by touch while
    // avoiding a forced snap when the user merely drags off a screen edge.
    constexpr bool accepts(double x, double y) const
    {
        return valid() && x >= left - 12. && x <= right + 12.
               && y >= top - 8. && y <= bottom + 24.;
    }
};
inline PlaybackHeaderDockTarget playbackHeaderDockTarget(const DesktopHeaderLayout& layout,
                                                          double width, double top, double bottom)
{
    if (width <= 0. || bottom <= top) return {};
    const double right = layout.full && layout.playbackInline
        ? std::min(width,layout.playbackLeft+dockedPlaybackNaturalWidth())
        : std::max(0., width - 6.);
    const double left = layout.full ? layout.playbackLeft
        : layout.compactCount > 0 ? layout.groupLeft : std::max(0., right - 44.);
    return { std::clamp(left, 0., right), top, right, bottom };
}
// The drop zone is always the actual visible fixed transport: in the top
// row when inline, or its complete wrapped row(s) below it.
inline PlaybackHeaderDockTarget dockedPlaybackHeaderTarget(const DesktopHeaderLayout& layout,
    double width,double menuTop,double headerBottom,double extraHeight)
{
    if(layout.playbackInline) return playbackHeaderDockTarget(layout,width,menuTop,headerBottom);
    if(width<=0.||extraHeight<=0.) return {};
    return {0.,headerBottom,width,headerBottom+extraHeight};
}
// When detached, no transport row reserves space. Its drag target remains
// in the upper header itself, even at widths that need a wrapped docked row.
inline PlaybackHeaderDockTarget detachedPlaybackHeaderTarget(const DesktopHeaderLayout& prospective,
    double width,double menuTop,double headerBottom)
{
    if(prospective.playbackInline) return playbackHeaderDockTarget(prospective,width,menuTop,headerBottom);
    return {0.,menuTop,std::max(0.,width),headerBottom};
}

}
