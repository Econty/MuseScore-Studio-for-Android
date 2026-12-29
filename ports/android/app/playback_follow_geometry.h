// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include "draw/types/geometry.h"

namespace muse::android {
// The persistent preference gates camera motion, never playback or seeking.
// Reader navigation may temporarily suspend automatic following further.
inline constexpr bool followPlaybackCamera(bool enabled, bool hasPosition,
                                           bool readerFollow, bool inputBlocked)
{
    return enabled && hasPosition && readerFollow && !inputBlocked;
}

struct PlaybackToolbarLayout {
    RectF play, stop, follow, repeats, tempo, metronome, countIn, loop,
          rewind, back, forward, mixer, status, track;
    bool details = false;
};

inline PlaybackToolbarLayout layoutPlaybackToolbar(const RectF& panel)
{
    PlaybackToolbarLayout layout;
    if (!panel.isValid() || panel.width() < 64. || panel.height() < 16.) return layout;
    const bool compact = panel.width() < 280.;
    // At minimum floating width, use a second row rather than hiding the
    // transport seek track or overlapping the three primary controls.
    const double height = std::min(29., compact ? (panel.height()-4.)*.55 : panel.height());
    const double y = compact ? panel.top()+1. : panel.center().y()-height/2.;
    double x = panel.left()+5.;
    const double primary = compact ? std::min(38., (panel.width()-18.)/3.) : 38.;
    const auto take = [&](double width, double gap = 4.) {
        const RectF r(x,y,width,height);
        x += width+gap;
        return r;
    };
    layout.play = take(primary);
    layout.stop = take(primary);
    layout.follow = take(primary);
    if (!compact) {
        if (panel.width() >= 345.) layout.repeats = take(38.);
        if (panel.width() >= 420.) layout.tempo = take(62.);
        if (panel.width() >= 495.) {
            layout.metronome = take(38.);
            layout.countIn = take(38.);
        }
        if (panel.width() >= 548.) layout.loop = take(52.);
        if (panel.width() >= 748.) {
            layout.rewind = take(35.,1.);
            layout.back = take(35.,1.);
            layout.forward = take(35.,1.);
            layout.mixer = take(35.,5.);
        }
        layout.details = panel.width() >= 683.;
        const double sw=layout.details ? 141. : 102.;
        layout.status = RectF(panel.right()-sw,panel.top(),sw-4.,panel.height());
        layout.track = RectF(x+3.,panel.top()+4.,layout.status.left()-x-12.,panel.height()-8.);
    } else {
        const double sw=std::min(102.,panel.width()*.46);
        const double top=y+height+2.;
        layout.status = RectF(panel.right()-sw,top,sw-4.,panel.bottom()-top-1.);
        layout.track = RectF(panel.left()+5.,top,layout.status.left()-panel.left()-13.,panel.bottom()-top-1.);
    }
    return layout;
}
}
